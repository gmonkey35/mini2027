#ifndef COMM_H
#define COMM_H
#include "app.h"

typedef enum { SRC_NONE = 0, SRC_RADIO, SRC_PC } link_src_t;

/* 帧格式: A5 5A | len | type | payload[len] | crc8 */
#define COMM_SOF1        0xA5u
#define COMM_SOF2        0x5Au
#define COMM_MAX_PAYLOAD 32u

#define COMM_TYPE_VEL    0x10u   /* 2x float vx,w */
#define COMM_TYPE_JOINT  0x11u   /* 4x int16 关节 + 1 byte 夹爪 */
#define COMM_TYPE_IK     0x12u   /* x,y,z (mm) + wrist 俯仰角 */
#define COMM_TYPE_ESTOP  0x13u   /* 1 byte */
#define COMM_TYPE_MOTOR  0x14u   /* 4x int16 占空比 -1000..1000：台架开环测试 */
#define COMM_TYPE_TELEM  0x20u   /* 上行遥测 */

void  comm_init(void);
void  comm_feed_byte(uint8_t b, link_src_t src);   /* 中断里调用 */
int   comm_poll(cmd_vel_t *vel, arm_cmd_t *arm);   /* 任务里取最新指令，返回 1=有新指令 */
void  comm_tx_telemetry(const telemetry_t *t);
link_src_t comm_active_link(void);
uint32_t   comm_last_rx_ms(void);

/* Debug view for the OLED page: link liveness + last parsed command. */
typedef struct {
    uint32_t rx_cnt;      /* frames that passed CRC */
    uint8_t  last_type;   /* last frame type */
    float    vx, w;       /* last velocity command */
} comm_dbg_t;

void comm_debug_get(comm_dbg_t *out);

#endif
