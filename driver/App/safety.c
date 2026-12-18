/* 安全：过流 / 失联 / 低压 / 急停 / 喂狗 */
#include "safety.h"
#include "chassis.h"
#include "arm.h"
#include "comm.h"
#include "bsp.h"

static uint8_t  g_fault;
static uint8_t  g_armed;
static uint32_t g_trip_ms[4];
static uint32_t g_last_wdi;

void safety_init(void)
{
    g_fault = 0;
    g_armed = 0;
    for (uint8_t i = 0; i < 4; i++) g_trip_ms[i] = 0;
    g_last_wdi = bsp_time_ms();
}

uint8_t safety_fault(void) { return g_fault; }
uint8_t safety_is_armed(void) { return g_armed; }

void safety_estop(void)
{
    g_armed = 0;
    g_fault |= FLT_ESTOP;
    chassis_brake();
}

void safety_clear(void)
{
    g_fault &= (uint8_t)~FLT_ESTOP;
    for (uint8_t i = 0; i < 4; i++) g_trip_ms[i] = 0;
}

void safety_tick(void)
{
    uint32_t now = bsp_time_ms();

    /* 过流：持续超过阈值才判堵转，避免启动冲击误报 */
    for (uint8_t i = 0; i < 4; i++) {
        int16_t ma = chassis_get_current_ma(i);
        if ((float)ma * 0.001f > CFG_CUR_NOMINAL_A) {
            if (g_trip_ms[i] == 0) g_trip_ms[i] = now;
            else if (now - g_trip_ms[i] > CFG_CUR_TRIP_MS) g_fault |= FLT_OVERCURRENT;
        } else {
            g_trip_ms[i] = 0;
        }
    }

    /* 失联：只在使能后判定 */
    /* auto-clear latched link-loss once frames are flowing again */
    { uint32_t rx0 = comm_last_rx_ms();
      if (rx0 != 0u && (now - rx0) <= CFG_LINK_TIMEOUT_MS) g_fault &= (uint8_t)~FLT_LINK_LOSS; }
    if (g_armed) {
        uint32_t rx = comm_last_rx_ms();
        if (rx != 0 && (now - rx) > CFG_LINK_TIMEOUT_MS) g_fault |= FLT_LINK_LOSS;
        else if (rx != 0) g_fault &= (uint8_t)~FLT_LINK_LOSS;
    }

    /* 低压：先看 PA3 有没有真实分压信号（没接电池时下限电阻把 PA3 拉到 0V） */
    if (CFG_BAT_CHECK_EN && bsp_adc_mv(AIN_BAT) >= CFG_BAT_SENSE_MIN_RAW_MV) {
        if (bsp_adc_battery_mv() < CFG_BAT_LOW_MV) g_fault |= FLT_BAT_LOW;
        else g_fault &= (uint8_t)~FLT_BAT_LOW;
    } else {
        g_fault &= (uint8_t)~FLT_BAT_LOW;   /* 台架调试（无电池）：不判低压 */
    }

    /* 任何故障都锁死输出 */
    if (g_fault) {
        g_armed = 0;
        chassis_brake();
    }

    /* 喂狗：TPS3823 1.6s 窗口，这里 200ms 一次 */
    if (now - g_last_wdi >= CFG_WDI_PERIOD_MS) {
        g_last_wdi = now;
        bsp_wdi_feed();
    }

    /* 状态灯：故障快闪，运行常亮，待机呼吸由 UI 任务处理 */
    if (g_fault) bsp_led_toggle(LED_STAT);
    else bsp_led_set(LED_STAT, g_armed);
}

void safety_arm(void) { if (!g_fault) g_armed = 1; }
