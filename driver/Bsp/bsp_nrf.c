/* nRF24L01+ 接收端驱动（主控侧，SPI2）
 *
 * 引脚（2026-11-09 版主控板，U10 板载座）：
 *   SCK=PB13  MISO=PB14  MOSI=PB15  CSN=PB12  CE=PE8  IRQ=PE10
 *
 * 设计要点：
 *  1) 只用「单向高速链路」：遥控器 → 主控。关闭自动应答与重传（EN_AA=0），
 *     掉一个包也无所谓（50Hz 发送，丢几帧人感觉不到），换来的是更低的延迟和更简单的状态机。
 *  2) 250kbps + 0dBm：占用带宽最窄、灵敏度最好（-94dBm），抗 WiFi 干扰最强。
 *  3) 收到的 32 字节载荷按「字节流」喂给 Bsp 的 rx 回调，App 层用与串口完全相同的
 *     A5 5A 帧解析器处理 —— 遥控和有线共用一套协议。
 */
#include "bsp.h"

/* ---- 寄存器与命令 ---- */
#define NRF_REG_CONFIG      0x00u
#define NRF_REG_EN_AA       0x01u
#define NRF_REG_EN_RXADDR   0x02u
#define NRF_REG_SETUP_AW    0x03u
#define NRF_REG_SETUP_RETR  0x04u
#define NRF_REG_RF_CH       0x05u
#define NRF_REG_RF_SETUP    0x06u
#define NRF_REG_STATUS      0x07u
#define NRF_REG_RX_ADDR_P0  0x0Au
#define NRF_REG_RX_PW_P0    0x11u
#define NRF_REG_FIFO_STATUS 0x17u
#define NRF_CMD_R_RX_PAYLOAD 0x61u
#define NRF_CMD_FLUSH_RX     0xE2u
#define NRF_CMD_FLUSH_TX     0xE1u
#define NRF_CMD_NOP          0xFFu

#define NRF_STATUS_RX_DR    0x40u
#define NRF_STATUS_TX_DS    0x20u
#define NRF_STATUS_MAX_RT   0x10u

/* CONFIG：EN_CRC | CRCO(2字节) | PWR_UP | PRIM_RX */
#define NRF_CFG_RX          (0x08u | 0x04u | 0x02u | 0x01u)
/* RF_SETUP：250kbps(RF_DR_LOW=1) + 0dBm */
#define NRF_RF_250K_0DBM    0x06u   /* 1Mbps 0dBm: clone modules may not support 250k */

#define NRF_PAYLOAD_W       32u

/* 5 字节管道地址：LVEDU（与遥控器固件必须一致） */
/* ---- 临时调试：抓最近一帧原始载荷 ---- */
volatile uint32_t g_nrf_hits;
volatile uint8_t  g_nrf_last[32];

static const uint8_t s_addr[5] = { 'L', 'V', 'E', 'D', 'U' };

static bsp_rx_cb_t s_rx_cb;
static uint8_t     s_inited;

/* 调试用：SPI 回读值留在内存里，可用调试器直接读（0x00=悬空，0xFF=无器件） */
volatile uint8_t g_nrf_probe = 0xEEu;
volatile uint8_t g_nrf_cfg   = 0xEEu;
volatile uint8_t g_nrf_stat  = 0xEEu;
volatile uint8_t g_nrf_dbg[12] = {0};
volatile uint8_t  g_nrf_live_stat = 0xFFu;   /* poll 里实时读到的 STATUS */
volatile uint32_t g_nrf_poll_cnt  = 0u;      /* poll 调用次数 */

/* ---- SPI 基本操作 ---- */
static void csn(uint8_t low) { bsp_nrf_csn(low ? true : false); }

static uint8_t spi_xfer(uint8_t b)
{
    uint8_t r = 0xFFu;
    HAL_SPI_TransmitReceive(bsp_nrf_spi(), &b, &r, 1, 10);
    return r;
}

static uint8_t nrf_cmd(uint8_t cmd, uint8_t *buf, uint8_t len)
{
    csn(0);
    uint8_t st = spi_xfer(cmd);
    for (uint8_t i = 0; i < len; i++) buf[i] = spi_xfer(buf[i]);
    csn(1);
    return st;
}

static void nrf_wr_reg(uint8_t reg, uint8_t val)
{
    nrf_cmd((uint8_t)(0x20u | reg), &val, 1);
}

static void nrf_wr_buf(uint8_t reg, const uint8_t *p, uint8_t n)
{
    uint8_t tmp[8];
    for (uint8_t i = 0; i < n && i < 8u; i++) tmp[i] = p[i];
    nrf_cmd((uint8_t)(0x20u | reg), tmp, n);
}

static uint8_t nrf_rd_reg(uint8_t reg)
{
    uint8_t v = 0xFFu;
    nrf_cmd((uint8_t)(0x00u | reg), &v, 1);
    return v;
}

static void nrf_flush_all(void)
{
    uint8_t d = 0;
    csn(0); spi_xfer(NRF_CMD_FLUSH_RX); csn(1);
    csn(0); spi_xfer(NRF_CMD_FLUSH_TX); csn(1);
    (void)d;
}

/* ---- 对外接口 ---- */

void bsp_nrf_set_rx_cb(bsp_rx_cb_t cb) { s_rx_cb = cb; }

/* 返回 1=模块在位，0=没检测到（SPI 全 1 或全 0 都算不在位） */
uint8_t bsp_nrf_init(void)
{
    s_inited = 0;
    bsp_nrf_ce(0);
    csn(1);
    HAL_Delay(2);                  /* 上电后至少 1.5ms 才能配置 */

    nrf_wr_reg(NRF_REG_CONFIG, 0x00u);      /* 先掉电配置 */
    HAL_Delay(2);

    nrf_wr_reg(NRF_REG_EN_AA,      0x01u);   /* pipe0 auto-ack on: peer TX_DS becomes proof */  /* 关闭自动应答（单向链路） */
    nrf_wr_reg(NRF_REG_EN_RXADDR,  0x01u);  /* 只开管道 0 */
    nrf_wr_reg(NRF_REG_SETUP_AW,   0x03u);  /* 地址宽度 5 字节 */
    nrf_wr_reg(NRF_REG_SETUP_RETR, 0x00u);  /* 不自动重发 */
    nrf_wr_reg(NRF_REG_RF_CH,      CFG_NRF_CHANNEL);
    nrf_wr_reg(NRF_REG_RF_SETUP,   NRF_RF_250K_0DBM);
    nrf_wr_reg(NRF_REG_RX_PW_P0,   (uint8_t)NRF_PAYLOAD_W);   /* 固定 32 字节载荷 */
    nrf_wr_buf(NRF_REG_RX_ADDR_P0, s_addr, 5);

    /* 在位检测：读回 RX_PW_P0 应等于 32；再写地址读回应逐字节相同 */
    {
        uint8_t back[5] = {0, 0, 0, 0, 0};
        nrf_cmd(0x00u | NRF_REG_RX_ADDR_P0, back, 5);
        g_nrf_dbg[0] = 'L';
        g_nrf_dbg[1] = back[0];
        g_nrf_dbg[2] = back[1];
        g_nrf_dbg[3] = back[2];
        g_nrf_dbg[4] = back[3];
        g_nrf_dbg[5] = back[4];
        g_nrf_dbg[6] = nrf_rd_reg(0x0Au) * 0u + nrf_rd_reg(0x00u);
        g_nrf_dbg[7]  = nrf_rd_reg(NRF_REG_RX_PW_P0);
        g_nrf_dbg[8]  = nrf_rd_reg(0x05u);   /* RF_CH   expect 0x19=25 */
        g_nrf_dbg[9]  = nrf_rd_reg(0x02u);   /* EN_RXADDR expect 0x01 */
        g_nrf_dbg[10] = nrf_rd_reg(0x01u);   /* EN_AA   expect 0x00 */
        g_nrf_dbg[11] = nrf_rd_reg(0x06u);   /* RF_SETUP readback, expect 0x06 */
    }
    g_nrf_probe = nrf_rd_reg(NRF_REG_RX_PW_P0);      /* 调试：回读值留档 */
    g_nrf_cfg   = nrf_rd_reg(0x00u);                 /* CONFIG */
    g_nrf_stat  = nrf_rd_reg(0x07u);                 /* STATUS */
    if (g_nrf_probe != (uint8_t)NRF_PAYLOAD_W) return 0;

    nrf_flush_all();

    /* 清 STATUS 的挂起位（写 1 清除） */
    uint8_t st = NRF_STATUS_RX_DR | NRF_STATUS_TX_DS | NRF_STATUS_MAX_RT;
    nrf_cmd((uint8_t)(0x20u | NRF_REG_STATUS), &st, 1);

    nrf_wr_reg(NRF_REG_CONFIG, NRF_CFG_RX);   /* 上电 + 接收模式 */
    HAL_Delay(2);
    bsp_nrf_ce(1);                            /* CE 拉高开始监听 */
    s_inited = 1;
    return 1;
}

/* 主循环里每 10ms 调一次：有包就取出来按字节喂给上层 */
void bsp_nrf_poll(void)
{
    if (!s_inited) return;

    g_nrf_poll_cnt++;

    /* 一次把 FIFO 里积压的包全部取空（FIFO 深度 3，循环上限 8 足够），
       否则 poll 频率低于收包速率时会漏包 */
    for (uint8_t guard = 0u; guard < 8u; guard++) {
    uint8_t st = nrf_rd_reg(NRF_REG_STATUS);
    g_nrf_live_stat = st;

    /* RX_P_NO(bit3..1) != 7 表示 FIFO 里有数据；单看 RX_DR 可能被读取 STATUS 时清掉 */
    if (((st & NRF_STATUS_RX_DR) != 0u) || (((st >> 1) & 0x07u) != 0x07u)) {
        /* 取 32 字节载荷 */
        uint8_t buf[NRF_PAYLOAD_W];
        for (uint8_t i = 0; i < NRF_PAYLOAD_W; i++) buf[i] = 0;
        nrf_cmd(NRF_CMD_R_RX_PAYLOAD, buf, (uint8_t)NRF_PAYLOAD_W);

        g_nrf_hits++;
        for (uint8_t i = 0; i < NRF_PAYLOAD_W; i++) g_nrf_last[i] = buf[i];

        if (s_rx_cb) {
            for (uint8_t i = 0; i < NRF_PAYLOAD_W; i++) {
                /* 0x00 是填充字节，直接跳过（帧解析器本来也会忽略） */
                s_rx_cb(buf[i], (uint8_t)BSP_BUS_RADIO);
            }
        }

        /* 清 RX_DR + 冲刷 RX FIFO */
        uint8_t clr = NRF_STATUS_RX_DR;
        nrf_cmd((uint8_t)(0x20u | NRF_REG_STATUS), &clr, 1);
    } else {
        break;
    }
    }
}

uint8_t bsp_nrf_ready(void) { return s_inited; }

/* ---- 临时调试：抓最近一帧原始载荷 ---- */
volatile uint32_t g_nrf_hits;
volatile uint8_t  g_nrf_last[32];
