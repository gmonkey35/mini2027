#ifndef APP_H
#define APP_H
#include <stdint.h>
#include "app_cfg.h"

/* 底盘速度指令：vx 前进 m/s，w 逆时针 rad/s */
typedef struct { float vx; float w; } cmd_vel_t;

typedef struct {
    float yaw_deg;      /* 航向角 -180..180 */
    float yaw_rate_dps; /* 陀螺 Z 轴角速度 */
    uint8_t ok;         /* 1 = 数据有效 */
} imu_state_t;

/* 机械臂指令（关节角，单位 0.01 度，便于无线传输） */
typedef struct {
    int16_t yaw;       /* 底座回转 */
    int16_t shoulder;  /* 大臂 */
    int16_t elbow;     /* 小臂 */
    int16_t wrist;     /* 腕俯仰 0..18000 (0.01°) */
    uint8_t grip;      /* 0=开 1=合 */
} arm_cmd_t;

/* 遥测（回传上位机 / 遥控器显示） */
typedef struct {
    int16_t cur_ma[4];      /* 4 路电流 mA */
    int16_t wheel_rpm[4];
    int16_t bat_mv;
    int16_t yaw_cdeg;
    uint8_t fault;
    uint8_t link;
} telemetry_t;

/* 故障位 */
#define FLT_OVERCURRENT   0x01
#define FLT_LINK_LOSS     0x02
#define FLT_BAT_LOW       0x04
#define FLT_IMU           0x08
#define FLT_ESTOP         0x10

#endif
