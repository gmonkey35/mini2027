#include "servo.h"
#include "tim.h"

static int32_t  s_angle_x10 = 900L;      /* 90.0 deg */
static uint16_t s_pulse_us  = 1500u;

static uint8_t  s_sweep_on  = 0u;
static int32_t  s_sw_min    = 0L;
static int32_t  s_sw_max    = 1800L;
static int32_t  s_sw_speed  = 600L;      /* 60.0 deg/s, tenths per second */
static int8_t   s_sw_dir    = 1;
static int32_t  s_sw_acc    = 0;         /* fractional accumulator (1/1000 tenth) */
static uint32_t s_sw_last_ms = 0u;

static void apply_angle_x10(int32_t deg_x10)
{
    uint32_t us;

    if (deg_x10 < SERVO_ANGLE_MIN_X10) deg_x10 = SERVO_ANGLE_MIN_X10;
    if (deg_x10 > SERVO_ANGLE_MAX_X10) deg_x10 = SERVO_ANGLE_MAX_X10;

    /* 0..180 deg -> 500..2500 us, rounded to nearest microsecond */
    us = (uint32_t)(500L + ((deg_x10 * 2000L) + 900L) / 1800L);
    s_angle_x10 = deg_x10;
    s_pulse_us  = (uint16_t)us;
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, us);
}

void servo_init(void)
{
    s_sweep_on = 0u;
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, SERVO_PULSE_CENTER_US);
    (void)HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3);
    s_angle_x10 = 900L;
    s_pulse_us  = SERVO_PULSE_CENTER_US;
}

int servo_set_angle_x10(int32_t deg_x10)
{
    if ((deg_x10 < SERVO_ANGLE_MIN_X10) || (deg_x10 > SERVO_ANGLE_MAX_X10))
    {
        return -1;
    }
    s_sweep_on = 0u;
    apply_angle_x10(deg_x10);
    return 0;
}

int servo_set_pulse_us(uint16_t pulse_us)
{
    if ((pulse_us < SERVO_PULSE_MIN_US) || (pulse_us > SERVO_PULSE_MAX_US))
    {
        return -1;
    }
    s_sweep_on = 0u;
    s_pulse_us = pulse_us;
    s_angle_x10 = ((int32_t)pulse_us - 500L) * 1800L / 2000L;
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, (uint32_t)pulse_us);
    return 0;
}

void servo_center(void)
{
    (void)servo_set_angle_x10(900L);
}

int32_t servo_get_angle_x10(void)
{
    return s_angle_x10;
}

uint16_t servo_get_pulse_us(void)
{
    return s_pulse_us;
}

uint32_t servo_get_ccr(void)
{
    return (uint32_t)__HAL_TIM_GET_COMPARE(&htim4, TIM_CHANNEL_3);
}

uint32_t servo_get_psc(void)
{
    return htim4.Instance->PSC;
}

uint32_t servo_get_arr(void)
{
    return htim4.Instance->ARR;
}

uint32_t servo_get_pwm_freq_x100(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();
    uint32_t tim_clk = pclk1;
    uint32_t denom;

    /* APB1 timer clock is doubled when the APB1 prescaler is not 1 */
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0u)
    {
        tim_clk *= 2u;
    }
    denom = (htim4.Instance->PSC + 1u) * (htim4.Instance->ARR + 1u);
    if (denom == 0u)
    {
        return 0u;
    }
    return (uint32_t)(((uint64_t)tim_clk * 100u) / denom);
}

int32_t servo_get_encoder(void)
{
    return (int32_t)(int16_t)__HAL_TIM_GET_COUNTER(&htim1);
}

void servo_sweep_start(int32_t min_x10, int32_t max_x10, int32_t speed_x10_per_s)
{
    if ((min_x10 < SERVO_ANGLE_MIN_X10) || (max_x10 > SERVO_ANGLE_MAX_X10))
    {
        return;
    }
    if ((min_x10 >= max_x10) || (speed_x10_per_s <= 0))
    {
        return;
    }
    s_sw_min   = min_x10;
    s_sw_max   = max_x10;
    s_sw_speed = speed_x10_per_s;
    s_sw_dir   = 1;
    s_sw_acc   = 0;
    s_sw_last_ms = HAL_GetTick();
    s_sweep_on = 1u;
    apply_angle_x10(min_x10);
}

void servo_sweep_stop(void)
{
    s_sweep_on = 0u;
}

uint8_t servo_sweep_active(void)
{
    return s_sweep_on;
}

int32_t servo_sweep_min(void)
{
    return s_sw_min;
}

int32_t servo_sweep_max(void)
{
    return s_sw_max;
}

int32_t servo_sweep_speed(void)
{
    return s_sw_speed;
}

void servo_tick(void)
{
    uint32_t now;
    uint32_t dt;
    int32_t delta;
    int32_t ang;

    if (s_sweep_on == 0u)
    {
        return;
    }
    now = HAL_GetTick();
    dt = now - s_sw_last_ms;
    if (dt == 0u)
    {
        return;
    }
    s_sw_last_ms = now;
    if (dt > 100u)
    {
        dt = 100u;   /* avoid a big jump after a long stall/breakpoint */
    }
    s_sw_acc += s_sw_speed * (int32_t)dt;
    delta = s_sw_acc / 1000L;
    s_sw_acc %= 1000L;

    ang = s_angle_x10 + (int32_t)s_sw_dir * delta;
    if (ang >= s_sw_max)
    {
        ang = s_sw_max;
        s_sw_dir = -1;
    }
    else if (ang <= s_sw_min)
    {
        ang = s_sw_min;
        s_sw_dir = 1;
    }
    apply_angle_x10(ang);
}
