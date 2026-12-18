/**
  ******************************************************************************
  * @file    bsp_oled.c
  * @brief   SSD1306 128x64 OLED 驱动
  *
  * 硬件：主控板 I2C2（PB10=SCL / PB11=SDA），板上 4.7k 上拉，地址 0x3C（部分模块 0x3D）
  *       OLED 与 MPU6050(0x68)、PCA9685(0x40) 共用一条总线，靠地址区分。
  * 传输：统一走 bsp_i2c_*（默认硬件 I2C2，失败自动退软件 bit-bang），
  *       所以本驱动不关心底层是硬件还是软件。
  * 显存：1024 字节，页寻址格式（8 页 × 128 列），和 SSD1306 的 GDDRAM 一模一样，
  *       刷屏时直接整页推下去，不需要重排。
  ******************************************************************************
  */

#include "bsp.h"
#include "oled_font8x16.h"

/* SSD1306 控制字节 */
#define OLED_CTRL_CMD   0x00u
#define OLED_CTRL_DATA  0x40u

/* 初始化命令序列（128x64，内部电荷泵，水平寻址） */
static const uint8_t s_init_seq[] = {
    0xAEu,              /* 关显示 */
    0xD5u, 0x80u,       /* 时钟分频 */
    0xA8u, 0x3Fu,       /* 复用率 1/64 */
    0xD3u, 0x00u,       /* 显示偏移 0 */
    0x40u,              /* 起始行 0 */
    0x8Du, 0x14u,       /* 电荷泵开 */
    0x20u, 0x00u,       /* 水平寻址模式 */
    0xA1u,              /* 段重映射（左右不反） */
    0xC8u,              /* COM 扫描方向（上下不反） */
    0xDAu, 0x12u,       /* COM 引脚配置 */
    0x81u, 0xCFu,       /* 对比度 */
    0xD9u, 0xF1u,       /* 预充电周期 */
    0xDBu, 0x40u,       /* VCOMH */
    0xA4u,              /* 显示跟随显存 */
    0xA6u,              /* 正常显示（非反白） */
    0x2Eu,              /* 关滚动 */
    0xAFu               /* 开显示 */
};

static uint8_t s_fb[8][128];       /* 显存：页 → 128 列，每位一个像素 */
static uint8_t s_addr = 0u;        /* 实际使用的 7 位地址 */
static uint8_t s_ok   = 0u;        /* 1 = 屏在位且工作正常 */
static uint8_t s_fail = 0u;        /* 连续失败计数 */

/*--------------------------- 底层传输 -----------------------------*/
static int oled_cmd(const uint8_t *cmd, uint16_t n)
{
    uint8_t buf[64];                    /* 初始化序列 26 字节，原来这里只有 16，
                                           导致 oled_cmd 直接返回 -1，屏永远不初始化 */
    if (n > (uint16_t)(sizeof(buf) - 1u)) return -1;
    buf[0] = OLED_CTRL_CMD;
    for (uint16_t i = 0; i < n; i++) buf[1u + i] = cmd[i];
    return bsp_i2c_write(s_addr, buf, (uint16_t)(n + 1u));
}

static int oled_data(const uint8_t *data, uint16_t n)
{
    uint8_t buf[33];
    while (n > 0u) {
        uint16_t chunk = (n > 32u) ? 32u : n;
        buf[0] = OLED_CTRL_DATA;
        for (uint16_t i = 0; i < chunk; i++) buf[1u + i] = data[i];
        int r = bsp_i2c_write(s_addr, buf, (uint16_t)(chunk + 1u));
        if (r != 0) return r;
        data += chunk;
        n    -= chunk;
    }
    return 0;
}

/* 失败计数：连续 3 帧刷屏失败就认为屏掉了，停止刷新（避免拖慢 ui 任务） */
static void oled_note(int r)
{
    if (r == 0) { s_fail = 0u; return; }
    if (s_fail < 0xFFu) s_fail++;
    if (s_fail >= 10u) s_ok = 0u;
}

/*--------------------------- 画点 / 字符 -----------------------------*/
static void px_set(uint8_t x, uint8_t y, uint8_t on)
{
    if (x >= CFG_OLED_W || y >= CFG_OLED_H) return;
    uint8_t page = (uint8_t)(y >> 3);
    uint8_t mask = (uint8_t)(1u << (y & 7u));
    if (on) s_fb[page][x] |= mask;
    else    s_fb[page][x] &= (uint8_t)~mask;
}

void bsp_oled_clear(void)
{
    for (uint8_t p = 0; p < 8u; p++)
        for (uint8_t x = 0; x < 128u; x++) s_fb[p][x] = 0u;
}

void bsp_oled_clear_line(uint8_t line)
{
    if (line >= CFG_OLED_LINES) return;
    uint8_t y0 = (uint8_t)(line * CFG_OLED_LINE_H);
    for (uint8_t y = y0; y < (uint8_t)(y0 + CFG_OLED_LINE_H); y++)
        for (uint8_t x = 0; x < 128u; x++) px_set(x, y, 0u);
}

void bsp_oled_text(uint8_t line, uint8_t col, const char *s)
{
    if (line >= CFG_OLED_LINES || !s) return;
    uint8_t x0 = (uint8_t)(col * 8u);
    uint8_t y0 = (uint8_t)(line * CFG_OLED_LINE_H);

    for (uint8_t i = 0; s[i] && (uint8_t)(col + i) < CFG_OLED_COLS; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c < 0x20u || c > 0x7Eu) c = (uint8_t)'?';
        const uint8_t *g = OLED_FONT8x16[c - 0x20u];
        for (uint8_t row = 0; row < 16u; row++) {
            uint8_t bits = g[row];
            if (!bits) continue;
            for (uint8_t b = 0; b < 8u; b++) {
                if (bits & (uint8_t)(0x80u >> b))
                    px_set((uint8_t)(x0 + i * 8u + b), (uint8_t)(y0 + row), 1u);
            }
        }
    }
}

/* 行末尾画进度条：右侧 24 像素宽、6 像素高的小条 */
void bsp_oled_bar(uint8_t line, uint8_t pct)
{
    if (line >= CFG_OLED_LINES) return;
    if (pct > 100u) pct = 100u;

    const uint8_t x0 = 128u - 26u;
    const uint8_t y0 = (uint8_t)(line * CFG_OLED_LINE_H + 5u);
    const uint8_t w  = 24u;
    const uint8_t h  = 6u;

    /* 外框 */
    for (uint8_t x = 0; x < w; x++) { px_set((uint8_t)(x0 + x), y0, 1u); px_set((uint8_t)(x0 + x), (uint8_t)(y0 + h - 1u), 1u); }
    for (uint8_t y = 0; y < h; y++) { px_set(x0, (uint8_t)(y0 + y), 1u); px_set((uint8_t)(x0 + w - 1u), (uint8_t)(y0 + y), 1u); }

    /* 内填充 */
    uint8_t fill = (uint8_t)(((uint32_t)(w - 4u) * pct) / 100u);
    for (uint8_t x = 0; x < fill; x++)
        for (uint8_t y = 1; y < (uint8_t)(h - 1u); y++)
            px_set((uint8_t)(x0 + 2u + x), (uint8_t)(y0 + y), 1u);
}

/*--------------------------- 刷屏 -----------------------------*/
void bsp_oled_flush(void)
{
    if (!s_ok) return;

    for (uint8_t page = 0; page < 8u; page++) {
        uint8_t cmd[3];
        cmd[0] = (uint8_t)(0xB0u | page);   /* 页地址 */
        cmd[1] = 0x00u;                     /* 列低 4 位 */
        cmd[2] = 0x10u;                     /* 列高 4 位 */
        if (oled_cmd(cmd, 3) != 0) { oled_note(-1); return; }
        if (oled_data(s_fb[page], 128u) != 0) { oled_note(-1); return; }
    }
    oled_note(0);
}

/*--------------------------- 初始化 -----------------------------*/
uint8_t bsp_oled_init(void)
{
    const uint8_t try_addr[2] = { CFG_OLED_ADDR, CFG_OLED_ADDR_ALT };

    s_ok = 0u;
    s_fail = 0u;

    for (uint8_t i = 0; i < 2u; i++) {
        s_addr = try_addr[i];
        if (bsp_i2c_probe(s_addr) != 0) continue;

        /* 屏应答了，开始初始化；命令里 0xAE 先关屏，即使上电状态乱也能对齐 */
        if (oled_cmd(s_init_seq, (uint16_t)sizeof(s_init_seq)) != 0) continue;

        bsp_delay_ms(100);       /* 等电荷泵稳定 */
        s_ok = 1u;
        bsp_oled_clear();
        bsp_oled_flush();
        return 1u;
    }
    return 0u;
}

uint8_t bsp_oled_present(void) { return s_ok; }
uint8_t bsp_oled_addr(void)    { return s_addr; }

void bsp_oled_splash(const char *l1, const char *l2, const char *l3)
{
    if (!s_ok) return;
    bsp_oled_clear();
    bsp_oled_text(0, 0, l1);
    bsp_oled_text(1, 0, l2);
    bsp_oled_text(2, 0, l3);
    bsp_oled_flush();
}
