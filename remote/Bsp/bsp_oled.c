/**
  ******************************************************************************
  * @file    bsp_oled.c
  * @brief   Remote board SSD1306 128x64 OLED, bit-banged I2C (SDA=PB10, SCL=PB11)
  *
  * Why software I2C: on the remote board the OLED nets are wired
  * SDA=PB10 / SCL=PB11, while the STM32F1 I2C2 peripheral has SCL=PB10 /
  * SDA=PB11 with no swap option.  Bit-banging is the cheapest correct fix.
  *
  * Timing: each half-clock is ~2 us  ->  I2C ~250 kHz, which is inside the
  * SSD1306 spec (400 kHz max) with plenty of margin on a 10 cm trace.
  ******************************************************************************
  */

#include "bsp.h"
#include "oled_font8x16.h"

#define OLED_CTRL_CMD   0x00u
#define OLED_CTRL_DATA  0x40u

static const uint8_t s_init_seq[] = {
    0xAEu,              /* display off */
    0xD5u, 0x80u,       /* clock divide */
    0xA8u, 0x3Fu,       /* multiplex 1/64 */
    0xD3u, 0x00u,       /* display offset 0 */
    0x40u,              /* start line 0 */
    0x8Du, 0x14u,       /* charge pump on */
    0x20u, 0x00u,       /* horizontal addressing */
    0xA1u,              /* segment remap */
    0xC8u,              /* COM scan direction */
    0xDAu, 0x12u,       /* COM pins */
    0x81u, 0xCFu,       /* contrast */
    0xD9u, 0xF1u,       /* pre-charge */
    0xDBu, 0x40u,       /* VCOMH */
    0xA4u,              /* display follows RAM */
    0xA6u,              /* normal (not inverted) */
    0x2Eu,              /* scrolling off */
    0xAFu               /* display on */
};

static uint8_t s_fb[8][128];
static uint8_t s_addr;
static uint8_t s_ok;

/*------------------------- software I2C -------------------------*/
static void sw_delay(void)
{
    volatile uint32_t i;
    for (i = 0; i < 12u; i++) { __NOP(); }
}

static void scl_hi(void) { HAL_GPIO_WritePin(OLED_SCL_PORT, OLED_SCL_PIN, GPIO_PIN_SET); }
static void scl_lo(void) { HAL_GPIO_WritePin(OLED_SCL_PORT, OLED_SCL_PIN, GPIO_PIN_RESET); }
static void sda_hi(void) { HAL_GPIO_WritePin(OLED_SDA_PORT, OLED_SDA_PIN, GPIO_PIN_SET); }
static void sda_lo(void) { HAL_GPIO_WritePin(OLED_SDA_PORT, OLED_SDA_PIN, GPIO_PIN_RESET); }
static uint8_t sda_rd(void) { return (uint8_t)HAL_GPIO_ReadPin(OLED_SDA_PORT, OLED_SDA_PIN); }

static void i2c_start(void)
{
    sda_hi(); sw_delay();
    scl_hi(); sw_delay();
    sda_lo(); sw_delay();
    scl_lo(); sw_delay();
}

static void i2c_stop(void)
{
    sda_lo(); sw_delay();
    scl_hi(); sw_delay();
    sda_hi(); sw_delay();
}

/* returns 0 when the slave acknowledged */
static uint8_t i2c_write_byte(uint8_t b)
{
    uint8_t i, nack;

    for (i = 0; i < 8u; i++) {
        if (b & 0x80u) sda_hi(); else sda_lo();
        b = (uint8_t)(b << 1);
        sw_delay();
        scl_hi(); sw_delay();
        scl_lo(); sw_delay();
    }

    sda_hi(); sw_delay();           /* release SDA for ACK */
    scl_hi(); sw_delay();
    nack = sda_rd();                /* 0 = ACK, 1 = NACK */
    scl_lo(); sw_delay();

    return nack;
}

/*------------------------- panel transfer -------------------------*/
static uint8_t panel_write(uint8_t ctrl, const uint8_t *data, uint16_t n)
{
    uint16_t i;

    i2c_start();
    if (i2c_write_byte((uint8_t)(s_addr << 1))) { i2c_stop(); return 1u; }
    if (i2c_write_byte(ctrl))                   { i2c_stop(); return 1u; }
    for (i = 0; i < n; i++) {
        if (i2c_write_byte(data[i])) { i2c_stop(); return 1u; }
    }
    i2c_stop();
    return 0u;
}

static uint8_t cmd1(uint8_t c)
{
    return panel_write(OLED_CTRL_CMD, &c, 1u);
}

/*------------------------- framebuffer -------------------------*/
static void px_set(uint8_t x, uint8_t y, uint8_t on)
{
    uint8_t page, mask;

    if (x >= 128u || y >= 64u) return;
    page = (uint8_t)(y >> 3);
    mask = (uint8_t)(1u << (y & 7u));
    if (on) s_fb[page][x] |= mask;
    else    s_fb[page][x] &= (uint8_t)~mask;
}

void bsp_oled_clear(void)
{
    uint8_t p, x;
    for (p = 0; p < 8u; p++)
        for (x = 0; x < 128u; x++) s_fb[p][x] = 0u;
}

void bsp_oled_clear_line(uint8_t line)
{
    uint8_t y, x, y0;

    if (line >= CFG_OLED_LINES) return;
    y0 = (uint8_t)(line * CFG_OLED_LINE_H);
    for (y = y0; y < (uint8_t)(y0 + CFG_OLED_LINE_H); y++)
        for (x = 0; x < 128u; x++) px_set(x, y, 0u);
}

void bsp_oled_text(uint8_t line, uint8_t col, const char *s)
{
    uint8_t x0, y0, i, c, row, b;
    const uint8_t *g;

    if (line >= CFG_OLED_LINES || s == 0) return;
    x0 = (uint8_t)(col * 8u);
    y0 = (uint8_t)(line * CFG_OLED_LINE_H);

    for (i = 0; s[i] != '\0' && (uint8_t)(col + i) < CFG_OLED_COLS; i++) {
        c = (uint8_t)s[i];
        if (c < 0x20u || c > 0x7Eu) c = (uint8_t)'?';
        g = OLED_FONT8x16[c - 0x20u];
        for (row = 0; row < 16u; row++) {
            if (g[row] == 0u) continue;
            for (b = 0; b < 8u; b++) {
                if (g[row] & (uint8_t)(0x80u >> b))
                    px_set((uint8_t)(x0 + i * 8u + b), (uint8_t)(y0 + row), 1u);
            }
        }
    }
}

void bsp_oled_bar(uint8_t line, uint8_t pct)
{
    uint8_t x0, y0, x, y, fill;

    if (line >= CFG_OLED_LINES) return;
    if (pct > 100u) pct = 100u;

    x0 = (uint8_t)(128u - 26u);
    y0 = (uint8_t)(line * CFG_OLED_LINE_H + 5u);

    for (x = 0; x < 24u; x++) { px_set((uint8_t)(x0 + x), y0, 1u); px_set((uint8_t)(x0 + x), (uint8_t)(y0 + 5u), 1u); }
    for (y = 0; y < 6u; y++)  { px_set(x0, (uint8_t)(y0 + y), 1u); px_set((uint8_t)(x0 + 23u), (uint8_t)(y0 + y), 1u); }

    fill = (uint8_t)((20u * pct) / 100u);
    for (x = 0; x < fill; x++)
        for (y = 1; y < 5u; y++) px_set((uint8_t)(x0 + 2u + x), (uint8_t)(y0 + y), 1u);
}

void bsp_oled_flush(void)
{
    uint8_t page, cmd[3];

    if (!s_ok) return;

    for (page = 0; page < 8u; page++) {
        cmd[0] = (uint8_t)(0xB0u | page);
        cmd[1] = 0x00u;
        cmd[2] = 0x10u;
        if (panel_write(OLED_CTRL_CMD, cmd, 3u)) { s_ok = 0u; return; }
        if (panel_write(OLED_CTRL_DATA, s_fb[page], 128u)) { s_ok = 0u; return; }
    }
}

/*------------------------- init -------------------------*/
static void sw_i2c_gpio_init(void)
{
    GPIO_InitTypeDef g;

    __HAL_RCC_GPIOB_CLK_ENABLE();

    HAL_GPIO_WritePin(OLED_SCL_PORT, OLED_SCL_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(OLED_SDA_PORT, OLED_SDA_PIN, GPIO_PIN_SET);

    g.Pin   = OLED_SCL_PIN | OLED_SDA_PIN;
    g.Mode  = GPIO_MODE_OUTPUT_OD;
    g.Pull  = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &g);
}

uint8_t bsp_oled_init(void)
{
    uint8_t i, addr[2];

    s_ok   = 0u;
    s_addr = 0u;

    sw_i2c_gpio_init();

    addr[0] = CFG_OLED_ADDR;
    addr[1] = CFG_OLED_ADDR_ALT;

    for (i = 0; i < 2u; i++) {
        uint16_t k;
        s_addr = addr[i];

        /* probe: start + address, expect ACK */
        i2c_start();
        if (i2c_write_byte((uint8_t)(s_addr << 1))) { i2c_stop(); continue; }
        i2c_stop();

        if (panel_write(OLED_CTRL_CMD, s_init_seq, (uint16_t)sizeof(s_init_seq))) continue;

        for (k = 0; k < 2000u; k++) { __NOP(); }   /* ~100us charge pump settle */

        s_ok = 1u;
        bsp_oled_clear();
        bsp_oled_flush();
        return 1u;
    }
    return 0u;
}

uint8_t bsp_oled_present(void) { return s_ok; }
uint8_t bsp_oled_addr(void)    { return s_addr; }
