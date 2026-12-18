#ifndef ARM_H
#define ARM_H
#include "app.h"

#define ARM_JOINT_YAW      0
#define ARM_JOINT_SHOULDER 1
#define ARM_JOINT_ELBOW    2
#define ARM_JOINT_WRIST    3

void  arm_init(void);
void  arm_center(void);
int   arm_set_joint(uint8_t idx, float deg);
float arm_get_joint(uint8_t idx);
/* 笛卡尔目标：x 前 y 左 z 上（mm），wrist 为腕俯仰舵机角（0..180） */
int   arm_ik_mm(float x, float y, float z, float wrist_deg, float out_joint[3]);
int   arm_set_cartesian(float x, float y, float z, float wrist_deg);
/* 只给末端位置，腕俯仰自动保持爪子竖直朝下（顶部抓取姿态） */
int   arm_set_cartesian_auto(float x, float y, float z);
float arm_wrist_vertical(float servo_shoulder, float servo_elbow);
void  arm_set_grip(uint8_t closed);
void  arm_update(void);
void  arm_get_cmd(arm_cmd_t *out);

#endif
