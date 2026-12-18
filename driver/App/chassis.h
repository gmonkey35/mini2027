#ifndef CHASSIS_H
#define CHASSIS_H
#include "app.h"

void  chassis_init(void);
void  chassis_set_cmd(float vx, float w);
void  chassis_update(void);          /* 500Hz 调用 */
void  chassis_brake(void);
void  chassis_get_imu(imu_state_t *out);
void  chassis_set_imu(const imu_state_t *imu);   /* MPU6050 读数由 arm/ui 任务填进来 */
void  chassis_test_raw(int16_t a, int16_t b, int16_t c, int16_t d);  /* 开环台架测试 */
uint8_t chassis_is_test(void);
int16_t chassis_get_rpm(uint8_t idx);      /* 0..3 */
int16_t chassis_get_current_ma(uint8_t idx);
float chassis_get_vx(void);
float chassis_get_w(void);

#endif
