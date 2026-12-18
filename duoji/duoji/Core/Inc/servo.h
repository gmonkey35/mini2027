#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PB8 = TIM4_CH3, 50 Hz PWM, pulse 500..2500 us (1 us = 1 timer tick) */
#define SERVO_ANGLE_MIN_X10     0L
#define SERVO_ANGLE_MAX_X10     1800L       /* 180.0 deg */
#define SERVO_PULSE_MIN_US      500u
#define SERVO_PULSE_MAX_US      2500u
#define SERVO_PULSE_CENTER_US   1500u

void     servo_init(void);
int      servo_set_angle_x10(int32_t deg_x10);
int      servo_set_pulse_us(uint16_t pulse_us);
void     servo_center(void);

int32_t  servo_get_angle_x10(void);
uint16_t servo_get_pulse_us(void);
uint32_t servo_get_ccr(void);
uint32_t servo_get_psc(void);
uint32_t servo_get_arr(void);
uint32_t servo_get_pwm_freq_x100(void);
int32_t  servo_get_encoder(void);

void     servo_sweep_start(int32_t min_x10, int32_t max_x10, int32_t speed_x10_per_s);
void     servo_sweep_stop(void);
uint8_t  servo_sweep_active(void);
int32_t  servo_sweep_min(void);
int32_t  servo_sweep_max(void);
int32_t  servo_sweep_speed(void);
void     servo_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */
