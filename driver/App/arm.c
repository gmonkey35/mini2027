/* 机械臂：底座回转 + 肩 + 肘 + 腕俯仰（RRRR），PCA9685 驱动 6 路舵机 */
#include <math.h>
#include "arm.h"
#include "bsp.h"

#ifndef M_PI
#define M_PI 3.14159265358979f
#endif
#define D2R (M_PI / 180.0f)
#define R2D (180.0f / M_PI)

static float g_joint[4];          /* 度 */
static uint8_t g_grip;
static int g_ik_warn;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* 脉宽 500..2500us -> 0..180 度 */
static void servo_write(uint8_t ch, float deg)
{
    deg = clampf(deg, 0.0f, 180.0f);
    uint16_t us = (uint16_t)(500.0f + deg * (2000.0f / 180.0f));
    bsp_servo_us(ch, us);
}

void arm_init(void)
{
    g_joint[ARM_JOINT_YAW]      = 90.0f;
    g_joint[ARM_JOINT_SHOULDER] = 90.0f;
    g_joint[ARM_JOINT_ELBOW]    = 90.0f;
    g_joint[ARM_JOINT_WRIST]    = 90.0f;
    g_grip = 0;
    g_ik_warn = 0;
    arm_update();
}

void arm_center(void)
{
    g_joint[0] = 90.0f; g_joint[1] = 90.0f; g_joint[2] = 90.0f; g_joint[3] = 90.0f;
    g_grip = 0;
    arm_update();
}

int arm_set_joint(uint8_t idx, float deg)
{
    if (idx > ARM_JOINT_WRIST) return -1;
    g_joint[idx] = clampf(deg, 0.0f, 180.0f);
    return 0;
}

float arm_get_joint(uint8_t idx) { return (idx <= ARM_JOINT_WRIST) ? g_joint[idx] : 0.0f; }

/* 逆解：柱坐标。x/y -> 半径 r 与底座角 yaw；r/z -> 两连杆 shoulder/elbow */
int arm_ik_mm(float x, float y, float z, float wrist_deg, float out_joint[3])
{
    float r_xy = sqrtf(x * x + y * y);
    float yaw_deg;

    if (r_xy < CFG_ARM_D * 0.5f)
        yaw_deg = g_joint[ARM_JOINT_YAW];         /* 太靠近轴心，底座角保持不动 */
    else
        yaw_deg = atan2f(y, x) * R2D;

    float r  = r_xy - CFG_ARM_D;
    float L1 = CFG_ARM_L1;
    float L2e = CFG_ARM_L2 + CFG_ARM_LTIP;

    float d2 = r * r + z * z;
    float c3 = (d2 - L1 * L1 - L2e * L2e) / (2.0f * L1 * L2e);
    if (c3 > 1.0f)  { c3 = 1.0f;  g_ik_warn = 1; }   /* 超出可达范围 */
    if (c3 < -1.0f) { c3 = -1.0f; g_ik_warn = 1; }

    float th3 = -acosf(c3);                          /* 固定肘下解 */
    float th2 = atan2f(z, r) - atan2f(L2e * sinf(th3), L1 + L2e * cosf(th3));

    /* 关节角 -> 舵机角：肩 0 度为水平，舵机 90 度对应水平附近 */
    out_joint[0] = clampf(90.0f + yaw_deg, 0.0f, 180.0f);
    out_joint[1] = clampf(90.0f - th2 * R2D, 0.0f, 180.0f);
    out_joint[2] = clampf(90.0f - th3 * R2D, 0.0f, 180.0f);
    (void)wrist_deg;
    return g_ik_warn ? -2 : 0;
}

int arm_set_cartesian(float x, float y, float z, float wrist_deg)
{
    float j[3];
    int rc = arm_ik_mm(x, y, z, wrist_deg, j);
    g_joint[ARM_JOINT_YAW]      = j[0];
    g_joint[ARM_JOINT_SHOULDER] = j[1];
    g_joint[ARM_JOINT_ELBOW]    = j[2];
    g_joint[ARM_JOINT_WRIST]    = clampf(wrist_deg, 0.0f, 180.0f);
    return rc;
}

/* 腕俯仰自动补偿：末端连杆绝对角 = θ2+θ3+θ4 = -90°（爪子竖直朝下）
 * 由 servo = 90 - θ 反解：servo_wrist = 360 - servo_shoulder - servo_elbow + OFF */
float arm_wrist_vertical(float servo_shoulder, float servo_elbow)
{
    float v = 360.0f - servo_shoulder - servo_elbow + CFG_ARM_WRIST_OFF;
    return clampf(v, 0.0f, 180.0f);
}

/* 比赛常用：只给末端位置，腕自动保持竖直（顶部抓取姿态） */
int arm_set_cartesian_auto(float x, float y, float z)
{
    float j[3];
    int rc = arm_ik_mm(x, y, z, 0.0f, j);
    g_joint[ARM_JOINT_YAW]      = j[0];
    g_joint[ARM_JOINT_SHOULDER] = j[1];
    g_joint[ARM_JOINT_ELBOW]    = j[2];
    g_joint[ARM_JOINT_WRIST]    = arm_wrist_vertical(j[1], j[2]);
    return rc;
}

void arm_set_grip(uint8_t closed) { g_grip = closed ? 1 : 0; arm_update(); }

void arm_update(void)
{
    servo_write(CFG_SERVO_CH_YAW,      g_joint[ARM_JOINT_YAW]);
    servo_write(CFG_SERVO_CH_SHOULDER, g_joint[ARM_JOINT_SHOULDER]);
    servo_write(CFG_SERVO_CH_ELBOW,    g_joint[ARM_JOINT_ELBOW]);
    servo_write(CFG_SERVO_CH_WRIST,    g_joint[ARM_JOINT_WRIST]);
    /* 夹爪两个舵机对开，一开一合 */
    servo_write(CFG_SERVO_CH_GRIP_L, g_grip ? 120.0f : 60.0f);
    servo_write(CFG_SERVO_CH_GRIP_R, g_grip ? 60.0f : 120.0f);
}

void arm_get_cmd(arm_cmd_t *out)
{
    out->yaw      = (int16_t)(g_joint[0] * 100.0f);
    out->shoulder = (int16_t)(g_joint[1] * 100.0f);
    out->elbow    = (int16_t)(g_joint[2] * 100.0f);
    out->wrist    = (int16_t)(g_joint[3] * 100.0f);
    out->grip     = g_grip;
}
