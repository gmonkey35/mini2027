/**
 * @file    app_remote.c
 * @brief   遥控器应用层
 *
 * 数据流：ADC(6路) -> 摇杆1 X/Y -> 线速度/角速度 -> A5 5A 帧 -> nRF24L01+
 *         GRIP1 按住 -> 发急停帧
 *
 * 帧格式（与主控 App/comm.c 一致）：
 *   A5 5A | len | type | payload[len] | crc8(len,type,payload)
 *   VEL   payload = float vx, float w      (little endian)
 *   ESTOP payload = uint8 原因
 */
#include "app_remote.h"
#include <string.h>
#include "bsp.h"

static uint8_t  s_nrf_ok;
static float    s_vx;
static float    s_w;
static uint32_t s_tx_ok;
static uint32_t s_tx_ng;
static uint32_t s_t_send;
static uint32_t s_t_led;
static uint32_t s_t_estop;

static uint8_t crc8(const uint8_t *p, uint16_t n)
{
    uint8_t c = 0x00u;
    uint16_t i;
    uint8_t k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8u; k++) {
            c = (c & 0x80u) ? (uint8_t)((c << 1) ^ 0x07u) : (uint8_t)(c << 1);
        }
    }
    return c;
}

static uint8_t build_frame(uint8_t *f, uint8_t type, const uint8_t *pl, uint8_t len)
{
    uint8_t i;
    f[0] = CFG_SOF1;
    f[1] = CFG_SOF2;
    f[2] = len;
    f[3] = type;
    for (i = 0; i < len; i++) f[4 + i] = pl[i];
    f[4 + len] = crc8(&f[2], (uint16_t)(2u + len));   /* 覆盖 len+type+payload，与主控/上位机一致 */
    return (uint8_t)(len + 5u);
}

static uint8_t s_seq;

static void send_vel(float vx, float w)
{
    uint8_t pl[9];
    uint8_t f[16];
    uint8_t n;
    uint8_t i;

    {
        uint32_t ux, uw;
        memcpy(&ux, &vx, 4);
        memcpy(&uw, &w, 4);
        for (i = 0; i < 4u; i++) {
            pl[1 + i] = (uint8_t)((ux >> (8u * i)) & 0xFFu);
            pl[5 + i] = (uint8_t)((uw >> (8u * i)) & 0xFFu);
        }
    }
    pl[0] = s_seq++;          /* seq: dedupe + loss stats */
    n = build_frame(f, CFG_TYPE_VEL, pl, 9);
    s_vx = vx;
    s_w  = w;
    if (bsp_nrf_send(f, n) != 0) { s_tx_ok++; } else { s_tx_ng++; }
}

static void send_estop(uint8_t reason)
{
    uint8_t f[16];
    uint8_t n;
    n = build_frame(f, CFG_TYPE_ESTOP, &reason, 1);
    (void)bsp_nrf_send(f, n);
}

void app_remote_init(void)
{
    bsp_low_init();
    bsp_adc_init();
    bsp_adc_start();

    s_nrf_ok = bsp_nrf_init();

    bsp_dbg_printf("\r\nMAIJIA_REMOTE ready\r\n");
    if (s_nrf_ok) {
        bsp_dbg_printf("[nrf] OK  ch=%u  250kbps\r\n", (unsigned)CFG_NRF_CHANNEL);
    } else {
        bsp_dbg_printf("[nrf] NOT FOUND (RX_PW_P0 mismatch)\r\n");
    }

    s_t_send = HAL_GetTick();
    s_t_led  = HAL_GetTick();
    s_t_estop = HAL_GetTick();
}

void app_remote_poll(void)
{
    uint32_t period = 1000u / CFG_SEND_HZ;

    /* 心跳灯：nRF 在位慢闪，不在位快闪 */
    if (bsp_elapsed(&s_t_led, s_nrf_ok ? CFG_LED_HB_OK_MS : CFG_LED_HB_ERR_MS)) {
        HAL_GPIO_TogglePin(CFG_LED_PORT, CFG_LED_PIN);
    }

    /* 夹爪键按住 => 急停帧（最高优先级，20ms 一次） */
    if (bsp_key_grip1() || bsp_key_grip2()) {
        if (bsp_elapsed(&s_t_estop, 20u)) {
            send_estop(bsp_key_grip1() ? 1u : 2u);
        }
        return;
    }

    if (!bsp_elapsed(&s_t_send, period)) return;

    {
        float ax = bsp_adc_norm(0);   /* PA0 MOVE_X */
        float ay = bsp_adc_norm(1);   /* PA1 MOVE_Y */
#if CFG_JOY_X_IS_W
        float w  =  ax * CFG_W_MAX;   /* X -> 转向 */
        float vx = -ay * CFG_VX_MAX;  /* Y -> 前后（推前为负，实测反了取反） */
#else
        float vx = -ax * CFG_VX_MAX;  /* X -> 前后 */
        float w  =  ay * CFG_W_MAX;   /* Y -> 转向 */
#endif
        send_vel(vx, w);
    }
}

float   app_remote_vx(void)     { return s_vx; }
float   app_remote_w(void)      { return s_w; }
uint8_t app_remote_nrf_ok(void) { return s_nrf_ok; }
uint32_t app_remote_tx_ok(void) { return s_tx_ok; }
uint32_t app_remote_tx_ng(void) { return s_tx_ng; }
