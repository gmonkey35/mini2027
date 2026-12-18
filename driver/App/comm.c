/* 通信：与遥控器(nRF24L01) 和上位机(UART4) 共用一套帧，链路可切换 */
#include <string.h>
#include "comm.h"
#include "bsp.h"
#include "arm.h"
#include "safety.h"
#include "chassis.h"

typedef struct {
    uint8_t  buf[COMM_MAX_PAYLOAD + 6];
    uint8_t  idx;
    uint8_t  want;
    uint8_t  got_len;
} parser_t;

static parser_t g_par[2];
static cmd_vel_t g_vel;
static arm_cmd_t g_arm;
static volatile uint8_t g_new_cmd;
static volatile uint32_t g_dbg_rx_cnt;
volatile uint32_t g_dbg_rx_ok;
volatile uint32_t g_dbg_lost;
static uint8_t   g_seq_last;
static uint8_t   g_seq_seen;
volatile uint32_t g_dbg_raw_total;
volatile uint8_t  g_dbg_raw_last;
static volatile uint8_t  g_dbg_last_type;
static volatile uint32_t g_last_rx[2];
static link_src_t g_active;

static uint8_t crc8(const uint8_t *p, uint8_t n)
{
    uint8_t c = 0x00u;
    while (n--) {
        c ^= *p++;
        for (uint8_t i = 0; i < 8; i++)
            c = (c & 0x80u) ? (uint8_t)((c << 1) ^ 0x07u) : (uint8_t)(c << 1);
    }
    return c;
}

/* Bsp 收到串口字节后回调这里（端口 1=USART1 上位机，0=UART4 遥控中继） */
static void comm_bus_rx(uint8_t byte, uint8_t port)
{
    g_dbg_raw_total++;
    g_dbg_raw_last = byte;
    comm_feed_byte(byte, (port == (uint8_t)BSP_BUS_DBG) ? SRC_PC : SRC_RADIO);
}

void comm_init(void)
{
    bsp_bus_set_rx_cb(comm_bus_rx);       /* 串口：UART4=遥控中继, USART1=PC */
    bsp_nrf_set_rx_cb(comm_bus_rx);       /* 无线：nRF24L01+ 字节流走同一套解析器 */
    memset(g_par, 0, sizeof(g_par));
    memset(&g_vel, 0, sizeof(g_vel));
    arm_get_cmd(&g_arm);
    g_new_cmd = 0;
    g_active = SRC_NONE;
}

void comm_feed_byte(uint8_t b, link_src_t src)
{
    uint8_t s = (uint8_t)src;
    parser_t *p = &g_par[s & 1u];

    switch (p->idx) {
    case 0: p->idx = (b == COMM_SOF1) ? 1u : 0u; return;
    case 1: p->idx = (b == COMM_SOF2) ? 2u : 0u; return;
    case 2: p->want = (b > COMM_MAX_PAYLOAD) ? 0u : b; p->buf[2] = b;
            p->idx = p->want ? 3u : 0u; return;
    default:
        p->buf[p->idx++] = b;
        if (p->idx >= (uint8_t)(5u + p->want)) {
            uint8_t type = p->buf[3];
            const uint8_t *pl = &p->buf[4];
            uint8_t len = p->want;
            /* 兼容两种历史的 CRC 覆盖方式：标准 len+type+payload，以及早期 1+len 版本 */
            if ((crc8(&p->buf[2], (uint8_t)(2u + len)) == p->buf[4u + len]) ||
                (crc8(&p->buf[2], (uint8_t)(1u + len)) == p->buf[4u + len])) {
                g_last_rx[s & 1u] = bsp_time_ms();
                g_active = (link_src_t)s;   /* 记录当前链路：1=遥控 2=PC，遥测里回传 */
                g_dbg_rx_cnt++;
                g_dbg_last_type = type;
                switch (type) {
                case COMM_TYPE_VEL:
                    if (len >= 9) {                 /* seq + vx + w */
                        uint8_t sq = pl[0];
                        memcpy(&g_vel.vx, pl + 1, 4);
                        memcpy(&g_vel.w,  pl + 5, 4);
                        if (g_seq_seen) { g_dbg_lost += (uint8_t)(sq - g_seq_last - 1u); }
                        g_seq_last = sq;
                        g_seq_seen = 1u;
                        g_dbg_rx_ok++;
                        g_new_cmd = 1;
                    } else if (len >= 8) {          /* legacy: vx + w */
                        memcpy(&g_vel.vx, pl, 4); memcpy(&g_vel.w, pl + 4, 4);
                        g_dbg_rx_ok++;
                        g_new_cmd = 1;
                    }
                    break;
                case COMM_TYPE_JOINT:
                    if (len >= 9) {
                        memcpy(&g_arm.yaw, pl, 2);      memcpy(&g_arm.shoulder, pl + 2, 2);
                        memcpy(&g_arm.elbow, pl + 4, 2); memcpy(&g_arm.wrist, pl + 6, 2);
                        g_arm.grip = pl[8];
                        g_new_cmd = 1;
                    }
                    break;
                case COMM_TYPE_ESTOP:
                    safety_estop();            /* 上位机急停：立即断输出并锁存故障 */
                    break;
                case COMM_TYPE_MOTOR:
                    if (len >= 8) {
                        int16_t d[4];
                        memcpy(&d[0], pl, 2);     memcpy(&d[1], pl + 2, 2);
                        memcpy(&d[2], pl + 4, 2); memcpy(&d[3], pl + 6, 2);
                        chassis_test_raw(d[0], d[1], d[2], d[3]);
                    }
                    break;
                case COMM_TYPE_IK:
                    if (len >= 12) {
                        float x, y, z;
                        memcpy(&x, pl, 4); memcpy(&y, pl + 4, 4); memcpy(&z, pl + 8, 4);
                        arm_set_cartesian_auto(x, y, z);   /* 腕自动保竖直 */
                        g_new_cmd = 1;
                    }
                    break;
                default: break;
                }
            }
            p->idx = 0u;
        }
        if (p->idx >= sizeof(p->buf)) p->idx = 0u;
    }
}

int comm_poll(cmd_vel_t *vel, arm_cmd_t *arm)
{
    if (!g_new_cmd) return 0;
    g_new_cmd = 0;
    if (vel) *vel = g_vel;
    if (arm) *arm = g_arm;
    return 1;
}

void comm_tx_telemetry(const telemetry_t *t)
{
    uint8_t f[COMM_MAX_PAYLOAD + 5];
    uint8_t n = sizeof(telemetry_t);
    if (n > COMM_MAX_PAYLOAD) n = COMM_MAX_PAYLOAD;

    f[0] = COMM_SOF1; f[1] = COMM_SOF2; f[2] = n; f[3] = COMM_TYPE_TELEM;
    memcpy(&f[4], t, n);
    f[4 + n] = crc8(&f[2], (uint8_t)(n + 2u));
    bsp_bus_write(BSP_BUS_PC, f, (uint16_t)(n + 5u));
}

link_src_t comm_active_link(void) { return g_active; }
uint32_t   comm_last_rx_ms(void) { return g_last_rx[0] > g_last_rx[1] ? g_last_rx[0] : g_last_rx[1]; }


void comm_debug_get(comm_dbg_t *out)
{
    if (!out) return;
    out->rx_cnt    = g_dbg_rx_cnt;
    out->last_type = g_dbg_last_type;
    out->vx        = g_vel.vx;
    out->w         = g_vel.w;
}
