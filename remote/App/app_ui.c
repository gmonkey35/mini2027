/**
 ******************************************************************************
 * @file    app_ui.c
 * @brief   Remote board OLED pages (5 Hz refresh, 3 s page turn)
 *
 *   PAGE 0 - live control           PAGE 1 - diagnostics
 *   REMOTE 3JOY 50HZ                REMOTE  DIAG
 *   VX+0.42 W+0.00                  TX OK 1234 NG 0
 *   NRF OK  TX 1234                 I2C SW 0x3C
 *   AX 50 50 50 50                  UP 123s
 *
 *  AX line = the four arm-axis pots in percent (PA4/PA5/PA2/PA3), so you can
 *  prove all six ADC channels are alive without a scope.
 ******************************************************************************
 */

#include <stdio.h>
#include <stdarg.h>

#include "bsp.h"
#include "app_ui.h"
#include "app_remote.h"

#define UI_REFRESH_MS   1000u
#define UI_PAGE_MS      3000u

static uint8_t  s_ok;
static uint8_t  s_page;
static uint32_t s_t_r;
static uint32_t s_t_p;
static uint32_t s_t_boot;

static void put_line(uint8_t line, const char *fmt, ...)
{
    char buf[32];
    va_list ap;

    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    buf[16] = '\0';
    bsp_oled_clear_line(line);
    bsp_oled_text(line, 0, buf);
}

/* signed fixed point with 2 decimals, e.g. "+0.42" */
static void fx2(char *dst, uint32_t n, float v)
{
    int32_t x = (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f));
    char sign = (x < 0) ? '-' : '+';
    uint32_t a = (uint32_t)((x < 0) ? -x : x);
    (void)snprintf(dst, n, "%c%u.%02u", sign, (unsigned)(a / 100u), (unsigned)(a % 100u));
}

static unsigned pct(float v)
{
    int32_t p = (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f));
    if (p < 0) p = -p;
    if (p > 100) p = 100;
    return (unsigned)p;
}

static void draw_run(void)
{
    char a[10], b[10];

    put_line(0, "REMOTE 3JOY 50HZ");

    fx2(a, sizeof(a), app_remote_vx());
    fx2(b, sizeof(b), app_remote_w());
    put_line(1, "VX%s W%s", a, b);

    put_line(2, "NRF %s  TX %u",
             app_remote_nrf_ok() ? "OK" : "--",
             app_remote_tx_ok());

    put_line(3, "AX %u %u %u %u",
             pct(bsp_adc_norm(3)), pct(bsp_adc_norm(4)),
             pct(bsp_adc_norm(2)), pct(bsp_adc_norm(5)));
}

static void draw_diag(void)
{
    put_line(0, "REMOTE  DIAG");
    put_line(1, "TX OK %u NG %u", app_remote_tx_ok(), app_remote_tx_ng());
    put_line(2, "I2C SW %s0x%02X",
             bsp_oled_present() ? "" : "NO ",
             (unsigned)bsp_oled_addr());
    put_line(3, "UP %us", (unsigned)((bsp_ms() - s_t_boot) / 1000u));
}

void ui_init(void)
{
    s_page   = 0u;
    s_t_boot = bsp_ms();
    s_t_r    = s_t_boot;
    s_t_p    = s_t_boot;

    s_ok = bsp_oled_init();
    if (s_ok) {
        bsp_dbg_printf("[oled] ok addr=0x%02X (SW I2C PB10=SDA PB11=SCL)\r\n",
                       (unsigned)bsp_oled_addr());
        bsp_oled_clear();
        bsp_oled_text(0, 0, "MAIJIA REMOTE");
        bsp_oled_text(1, 0, "OLED READY");
        bsp_oled_text(2, 0, "PB10/PB11 I2C");
        bsp_oled_flush();
        HAL_Delay(600);
    } else {
        bsp_dbg_printf("[oled] NOT FOUND (0x3C/0x3D) - check PB10/PB11 + 4.7k pull-up\r\n");
    }
}

void ui_tick(void)
{
    if (!s_ok) return;

    if (bsp_elapsed(&s_t_p, UI_PAGE_MS)) {
        s_page = (uint8_t)(s_page ? 0u : 1u);
        s_t_p  = bsp_ms();
        if (s_page == 0u) draw_run(); else draw_diag();
        bsp_oled_flush();
        s_t_r = s_t_p;
        return;
    }

    if (!bsp_elapsed(&s_t_r, UI_REFRESH_MS)) return;
    s_t_r = bsp_ms();

    if (s_page == 0u) draw_run(); else draw_diag();
    bsp_oled_flush();
}
