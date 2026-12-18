/**
  ******************************************************************************
  * @file    app_ui.c
  * @brief   OLED 两页显示（车况页 / 诊断页），5Hz 刷新，3 秒自动换页
  *
  * 屏幕 128x64，8x16 字库 → 4 行 × 16 列。
  *
  *   车况页                          诊断页
  *   MAIJIA RUN   OK                MAIJIA  DIAG
  *   BAT 24.6V I 3.2A               I2C:HW  NRF:OK
  *   L 120  R 121 rpm               FLT:00  HEAP 12K
  *   VX+0.42 W+0.15                 CUR 12 12 12 12   (单位 0.1A，A/B/C/D)
  *
  * 说明：
  *  - 不用 printf 的 %f（newlib-nano 默认不带浮点格式化，会拉进来十几 KB），
  *    所有小数都用整数拆位自己拼。
  *  - 所有字符串在 snprintf 后强制截断到 16 列，避免越界写。
  ******************************************************************************
  */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "app_ui.h"
#include "bsp.h"
#include "chassis.h"
#include "comm.h"
#include "safety.h"

#define UI_REFRESH_MS   200u      /* 5Hz 刷屏，人眼够用且不占 CPU */
#define UI_PAGE_MS      3000u
#define UI_PAGE_LINK_MS 5000u     /* link page stays longer: it is the diagnostic one */     /* 每 3 秒换一页 */

static uint8_t  s_ok;             /* OLED 是否可用 */
static uint8_t  s_page;           /* 0 = 车况，1 = 诊断 */
static uint32_t s_t_refresh;      /* 上次刷屏时刻 */
static uint32_t s_t_page;         /* 上次换页时刻 */

/*-------------------- 小工具：把字符串塞进 16 列 --------------------*/
static void put_line(uint8_t line, const char *fmt, ...)
{
    char buf[40];
    va_list ap;

    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    buf[16] = '\0';               /* 硬截断，最多 16 个字符 */
    bsp_oled_clear_line(line);
    bsp_oled_text(line, 0, buf);
}

/* 有符号定点：v 单位 0.01，输出 "+0.42" / "-1.05"（不带前导 0 的整数也补位） */
static void fmt_fixed2(char *dst, uint32_t n, float v)
{
    int32_t v100 = (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f));
    char sign = (v100 < 0) ? '-' : '+';
    uint32_t a = (uint32_t)((v100 < 0) ? -v100 : v100);
    (void)snprintf(dst, n, "%c%u.%02u", sign,
                   (unsigned)(a / 100u), (unsigned)(a % 100u));
}

/* 电流：mA → 0.1A 的整数（12 表示 1.2A），负数取绝对值 */
static unsigned deci_a(int16_t ma)
{
    int32_t v = (int32_t)ma;
    if (v < 0) v = -v;
    return (unsigned)((v + 50) / 100);
}

/*-------------------- 车况页 --------------------*/
static void draw_page_run(void)
{

    /* 第 0 行：状态 */
    if (!safety_is_armed()) {
        put_line(0, "MAIJIA  STOP  --");
    } else if (safety_fault() != 0u) {
        put_line(0, "MAIJIA RUN FLT%02X", (unsigned)safety_fault());
    } else {
        put_line(0, "MAIJIA RUN   OK");
    }

    /* 第 1 行：电池 + 总电流（A + B 两路粗估，单位 0.1A） */
    {
        int16_t mv = bsp_adc_battery_mv();
        unsigned da = deci_a((int16_t)(chassis_get_current_ma(0) + chassis_get_current_ma(1)));
        put_line(1, "BAT %u.%01uV I%u.%01uA",
                 (unsigned)(mv / 1000), (unsigned)((mv % 1000) / 100),
                 da / 10u, da % 10u);
    }

    /* 第 2 行：左右轮转速 */
    put_line(2, "L%4d R%4d rpm",
             (int)chassis_get_rpm(0), (int)chassis_get_rpm(2));

    /* 第 3 行：线速度 / 角速度 */
    {
        char a[10], b[10];
        fmt_fixed2(a, sizeof(a), chassis_get_vx());
        fmt_fixed2(b, sizeof(b), chassis_get_w());
        put_line(3, "VX%s W%s", a, b);
    }
}

/*-------------------- 诊断页 --------------------*/
static void draw_page_diag(void)
{
    /* 第 0 行：标题（右侧画电池电量条，3S 满电按 12.6V 折算） */
    put_line(0, "MAIJIA  DIAG");
    {
        int16_t mv = bsp_adc_battery_mv();
        uint32_t pct = 0;
        if (mv > CFG_BAT_LOW_MV) {
            pct = (uint32_t)((mv - CFG_BAT_LOW_MV) / 6u);   /* (mv-10.5V)/0.06V ≈ % */
            if (pct > 100u) pct = 100u;
        }
        bsp_oled_bar(0, (uint8_t)pct);
    }

    /* 第 1 行：I2C 后端 + 无线 */
    put_line(1, "I2C:%s  NRF:%s",
             (bsp_i2c_backend() == 0u) ? "HW" : "SW",
             bsp_nrf_ready() ? "OK" : "--");

    /* 第 2 行：故障码 + 剩余堆 */
    put_line(2, "FLT:%02X  HEAP %uK",
             (unsigned)safety_fault(),
             (unsigned)(xPortGetFreeHeapSize() / 1024u));

    /* 第 3 行：四路电流（0.1A） */
    put_line(3, "CUR %u %u %u %u",
             deci_a(chassis_get_current_ma(0)),
             deci_a(chassis_get_current_ma(1)),
             deci_a(chassis_get_current_ma(2)),
             deci_a(chassis_get_current_ma(3)));
}

/*-------------------- 对外接口 --------------------*/
/* debug: keep the power-on I2C scan result in RAM so the debugger can read it */

/*-------------------- link page: RX alive? joystick moved? motor commanded? --------------------*/
static void draw_page_link(void)
{
    comm_dbg_t d;
    uint32_t   age;
    char a[10], b[10];
    int16_t dl, dr, rl, rr;

    comm_debug_get(&d);
    age = bsp_elapsed(comm_last_rx_ms());
    if (age > 9999u) age = 9999u;

    /* line0: ms since last valid frame + frame counter -> RX chain alive? */
    put_line(0, "RX%4lums N%4u", (unsigned long)age,
             (unsigned)(d.rx_cnt % 10000u));

    /* line1: what the joystick asked for -> shows whether stick data arrives */
    fmt_fixed2(a, sizeof(a), d.vx);
    fmt_fixed2(b, sizeof(b), d.w);
    put_line(1, "VX%s W%s", a, b);

    /* line2: average duty per side (permille) -> software output alive? */
    dl = (int16_t)((bsp_motor_get_duty(MOT_A) + bsp_motor_get_duty(MOT_B)) / 2);
    dr = (int16_t)((bsp_motor_get_duty(MOT_C) + bsp_motor_get_duty(MOT_D)) / 2);
    put_line(2, "D L%4d R%4d", (int)dl, (int)dr);

    /* line3: measured wheel rpm -> does the motor actually turn? */
    rl = (int16_t)((chassis_get_rpm(0) + chassis_get_rpm(1)) / 2);
    rr = (int16_t)((chassis_get_rpm(2) + chassis_get_rpm(3)) / 2);
    put_line(3, "R L%4d R%4d", (int)rl, (int)rr);
}

static void draw_page(void)
{
    switch (s_page) {
    case 0u: draw_page_link(); break;
    case 1u: draw_page_run();  break;
    default: draw_page_diag(); break;
    }
}

volatile uint8_t g_scan_n = 0u;
volatile uint8_t g_scan[16] = {0};

void ui_init(void)
{
    uint8_t addr[8];
    uint8_t n;

    s_page      = 0u;
    s_t_refresh = 0u;
    s_t_page    = 0u;

    /* 上电扫一遍总线：能立刻看出 MPU6050(0x68)/PCA9685(0x40)/OLED(0x3C) 在不在 */
    n = bsp_i2c_scan(addr, (uint8_t)sizeof(addr));

    g_scan_n = n;
    for (uint8_t k = 0; k < n && k < 16u; k++) g_scan[k] = addr[k];
    if (n == 0u) {
        bsp_dbg_printf("[i2c] scan: no device (check PB10/PB11 + pull-up)\r\n");
    } else {
        bsp_dbg_printf("[i2c] scan: %u dev ->", (unsigned)n);
        for (uint8_t i = 0; i < n; i++) bsp_dbg_printf(" 0x%02X", (unsigned)addr[i]);
        bsp_dbg_printf("\r\n");
    }

    s_ok = bsp_oled_init();
    if (!s_ok) {
        bsp_dbg_printf("[oled] not found (0x3C/0x3D), display disabled\r\n");
        return;
    }

    bsp_dbg_printf("[oled] ok at 0x%02X, %ux%u\r\n",
                   (unsigned)bsp_oled_addr(), (unsigned)CFG_OLED_W, (unsigned)CFG_OLED_H);

    /* 开机画面：停 800ms 让眼睛看清，然后进正常页面 */
    bsp_oled_splash("MAIJIA F407", "OLED READY", "BOOT OK");
    bsp_delay_ms(800);

    s_t_refresh = bsp_time_ms();
    s_t_page    = s_t_refresh;
    ui_task_200ms();
}

void ui_task_200ms(void)
{
    if (!s_ok) return;

    /* 换页 */
    if (bsp_elapsed(s_t_page) >= (s_page == 0u ? UI_PAGE_LINK_MS : UI_PAGE_MS)) {
        s_t_page = bsp_time_ms();
        s_page = (uint8_t)((s_page + 1u) % 3u);
        draw_page();
        bsp_oled_flush();
        s_t_refresh = s_t_page;
        return;
    }

    /* 刷屏 */
    if (bsp_elapsed(s_t_refresh) < UI_REFRESH_MS) return;
    s_t_refresh = bsp_time_ms();

    draw_page();
    bsp_oled_flush();
}

uint8_t ui_oled_ok(void)
{
    return s_ok;
}
