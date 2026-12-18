/**
 * @file    bsp_nrf.c
 * @brief   nRF24L01+ 发送驱动（SPI2 + 软件 CSN/CE）
 *
 * 寄存器：CONFIG 0x00 / EN_AA 0x01 / EN_RXADDR 0x02 / SETUP_AW 0x03
 *         SETUP_RETR 0x04 / RF_CH 0x05 / RF_SETUP 0x06 / STATUS 0x07
 *         TX_ADDR 0x10 / RX_ADDR_P0 0x0A / RX_PW_P0 0x11
 * 命令：R_REGISTER 0x00|reg / W_REGISTER 0x20|reg / R_RX_PAYLOAD 0x61
 *       W_TX_PAYLOAD 0xA0 / FLUSH_TX 0xE1 / FLUSH_RX 0xE2 / NOP 0xFF
 */
#include "bsp.h"

#define NRF_CMD_R_REG   0x00u
#define NRF_CMD_W_REG   0x20u
#define NRF_CMD_W_TX    0xA0u
#define NRF_CMD_FLUSH_TX 0xE1u
#define NRF_CMD_FLUSH_RX 0xE2u
#define NRF_CMD_NOP     0xFFu

#define NRF_REG_CONFIG   0x00u
#define NRF_REG_EN_AA    0x01u
#define NRF_REG_EN_RXADDR 0x02u
#define NRF_REG_SETUP_AW 0x03u
#define NRF_REG_SETUP_RETR 0x04u
#define NRF_REG_RF_CH    0x05u
#define NRF_REG_RF_SETUP 0x06u
#define NRF_REG_STATUS   0x07u
#define NRF_REG_RX_ADDR_P0 0x0Au
#define NRF_REG_TX_ADDR  0x10u
#define NRF_REG_RX_PW_P0 0x11u

#define NRF_STATUS_TX_DS 0x20u
#define NRF_STATUS_MAX_RT 0x10u

static const uint8_t s_addr[5] = { 'L', 'V', 'E', 'D', 'U' };
volatile uint8_t g_rd[8];
volatile uint32_t g_tx_ds, g_tx_rt, g_tx_to;  /* TX_DS / MAX_RT / 超时 */   /* CONFIG, EN_AA, RF_CH, RF_SETUP, RX_PW, STATUS, TX_ADDR0, nrf_ok */
static uint8_t s_ready;

static void csn(uint8_t sel)
{
    HAL_GPIO_WritePin(CFG_NRF_CSN_PORT, CFG_NRF_CSN_PIN, sel ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static uint8_t spi_xfer(uint8_t b)
{
    uint8_t r = 0xFF;
    HAL_SPI_TransmitReceive(&hspi2, &b, &r, 1, 10);
    return r;
}

static void w_reg(uint8_t reg, const uint8_t *v, uint8_t n)
{
    uint8_t i;
    csn(1);
    spi_xfer((uint8_t)(NRF_CMD_W_REG | reg));
    for (i = 0; i < n; i++) spi_xfer(v[i]);
    csn(0);
}

static void w_reg1(uint8_t reg, uint8_t v) { w_reg(reg, &v, 1); }

static uint8_t r_reg(uint8_t reg)
{
    uint8_t v;
    csn(1);
    spi_xfer((uint8_t)(NRF_CMD_R_REG | reg));
    v = spi_xfer(NRF_CMD_NOP);
    csn(0);
    return v;
}

static void ce(uint8_t on)
{
    HAL_GPIO_WritePin(CFG_NRF_CE_PORT, CFG_NRF_CE_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

uint8_t bsp_nrf_ready(void) { return s_ready; }

uint8_t bsp_nrf_init(void)
{
    uint8_t cfg = 0x08u | 0x04u | 0x02u;   /* EN_CRC | CRCO(2字节) | PWR_UP，PRIM_TX=0 */
    uint8_t rf  = 0x06u;                              /* 250kbps, 0dBm */
    uint8_t aw  = 0x03u;                   /* 5 字节地址 */
    uint8_t en  = 0x01u;   /* pipe0 auto-ack: TX_DS now means peer really received */
    uint8_t rx  = 0x01u;   /* pipe0 使能：PTX 才能收到 ACK（TX_DS 才是真收下） */
    uint8_t ch  = (uint8_t)CFG_NRF_CHANNEL;
    uint8_t pw  = (uint8_t)CFG_NRF_PAYLOAD;
    uint8_t r;

    s_ready = 0;

    ce(0);
    csn(0);
    bsp_delay_ms(10);

    w_reg1(NRF_REG_CONFIG, 0x00);          /* 先掉电配置 */
    w_reg1(NRF_REG_EN_AA, en);
    w_reg1(NRF_REG_EN_RXADDR, rx);
    w_reg(NRF_REG_SETUP_AW, &aw, 1);
    w_reg1(NRF_REG_SETUP_RETR, 0x15);   /* ARD=500us, ARC=5 次重发：显式锁丢包 */
    w_reg1(NRF_REG_RF_CH, ch);
    w_reg1(NRF_REG_RF_SETUP, rf);
    w_reg(NRF_REG_TX_ADDR, s_addr, 5);
    w_reg(NRF_REG_RX_ADDR_P0, s_addr, 5);
    w_reg1(NRF_REG_RX_PW_P0, pw);

    csn(1);
    spi_xfer(NRF_CMD_FLUSH_TX);
    csn(0);
    csn(1);
    spi_xfer(NRF_CMD_FLUSH_RX);
    csn(0);

    w_reg1(NRF_REG_CONFIG, cfg);           /* 上电，发送模式 */
    bsp_delay_ms(5);

    /* 回读校验：没插模块时 RX_PW_P0 读回 0x00 */
    r = r_reg(NRF_REG_RX_PW_P0);
    s_ready = (r == pw) ? 1u : 0u;
    g_rd[0] = r_reg(NRF_REG_CONFIG);
    g_rd[1] = r_reg(NRF_REG_EN_AA);
    g_rd[2] = r_reg(NRF_REG_RF_CH);
    g_rd[3] = r_reg(NRF_REG_RF_SETUP);
    g_rd[4] = r;
    g_rd[5] = r_reg(0x07u);
    g_rd[6] = r_reg(NRF_REG_TX_ADDR);
    g_rd[7] = s_ready;

    /* 清 STATUS 挂起位 */
    w_reg1(NRF_REG_STATUS, NRF_STATUS_TX_DS | NRF_STATUS_MAX_RT);
    return s_ready;
}

uint8_t bsp_nrf_send(const uint8_t *buf, uint8_t len)
{
    uint8_t i;
    uint32_t t0;
    uint8_t st = 0;

    if (!s_ready) return 0u;
    if (len > CFG_NRF_PAYLOAD) len = (uint8_t)CFG_NRF_PAYLOAD;

    ce(0);
    csn(1);
    spi_xfer(NRF_CMD_FLUSH_TX);
    csn(0);

    csn(1);
    spi_xfer(NRF_CMD_W_TX);
    /* 固定长度发送：不足部分补 0 到 CFG_NRF_PAYLOAD，
       否则收方 RX_PW_P0=32 时 CRC 对不上，整帧被丢弃 */
    for (i = 0; i < len; i++) spi_xfer(buf[i]);
    for (i = len; i < CFG_NRF_PAYLOAD; i++) spi_xfer(0x00u);
    csn(0);

    /* CE 必须保持 >=10us 才真正发射；12 个 NOP 在 72MHz 只有 ~0.17us，芯片根本不动。
       改为保持 CE 高约 30us，并在整个等待期间不回拉 CE（标准做法）。 */
    ce(1);
    for (volatile uint32_t d = 0u; d < 900u; d++) { __NOP(); }

    t0 = HAL_GetTick();
    while ((uint32_t)(HAL_GetTick() - t0) < 5u) {
        st = r_reg(NRF_REG_STATUS);
        if (st & (NRF_STATUS_TX_DS | NRF_STATUS_MAX_RT)) break;
    }
    ce(0);

    csn(1);
    spi_xfer(NRF_CMD_FLUSH_TX);
    csn(0);

    if (st & NRF_STATUS_TX_DS)      { g_tx_ds++; }
    else if (st & NRF_STATUS_MAX_RT){ g_tx_rt++; }
    else                            { g_tx_to++; }

    w_reg1(NRF_REG_STATUS, NRF_STATUS_TX_DS | NRF_STATUS_MAX_RT);
    return (st & NRF_STATUS_TX_DS) ? 1u : 0u;
}
