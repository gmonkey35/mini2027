/* 4 路 BTS7960 双半桥驱动（2026-11-09 版引脚）
 *
 *  电机   右半桥(前进)              左半桥(后退)
 *  A      PA6  TIM3_CH1             PE14 TIM1_CH4
 *  B      PB0  TIM3_CH3             PE12 TIM1_CH3N  ← 只有反相输出
 *  C      PD14 软件 PWM             PA7  TIM3_CH2
 *  D      PB1  TIM3_CH4             PD15 软件 PWM
 *
 * 关键点：
 *  1) B 的左半桥只有 CH3N（PE12）。CH3N 默认是 CH3 的反相 —— duty=0 时引脚反而是高电平，
 *     要让 duty=0 时引脚低 → 停，必须 CCR3=0 且 CC3NP=0（实测 PE12 高电平比例 = CCR/ARR）。
 *  2) PA10 是 USART1_RX，不能给 TIM1_CH3 用，所以 CH3 只使能反相输出 CC3NE，不使能 CC3E。
 *  3) 软 PWM 由 TIM7 中断产生（10kHz，100 级），同一中断里顺带驱动蜂鸣器。
 */
#include "bsp.h"

static int16_t  g_duty[MOT_MAX];
static uint8_t  g_brake[MOT_MAX];
static uint16_t g_pwm_cnt;

/* 该电机物理上是否存在（CFG_MOTOR_MASK 位=1）。不存在的电机：
 * EN 一直关、PWM 不输出、软 PWM 脚保持低 —— 相当于这条驱动通道被旁路。 */
static uint8_t mot_on(uint8_t i) { return (uint8_t)((CFG_MOTOR_MASK >> i) & 0x1u); }

typedef struct {
    TIM_HandleTypeDef *tim_fwd;  uint32_t ch_fwd;   /* 右半桥，duty>0 时工作 */
    TIM_HandleTypeDef *tim_rev;  uint32_t ch_rev;   /* 左半桥，duty<0 时工作 */
    uint8_t fwd_is_soft;                            /* 1=PD14/PD15 软件 PWM */
    uint8_t rev_is_soft;
    uint8_t rev_is_n;   /* 1 = CHxN 互补输出, 占空比取反 */
} motor_pwm_t;

static const motor_pwm_t s_pwm[MOT_MAX] = {
    /* MOT_A */ { &htim1, TIM_CHANNEL_4, &htim3, TIM_CHANNEL_1, 0, 0, 0 },
    /* MOT_B */ { &htim1, TIM_CHANNEL_3, &htim3, TIM_CHANNEL_3, 0, 0, 0 },
    /* MOT_C */ { &htim3, TIM_CHANNEL_2, NULL,   0,             0, 1, 0 },
    /* MOT_D */ { NULL,   0,             &htim3, TIM_CHANNEL_4, 1, 0, 0 },
};

static void en_write(motor_id_t m, bool on)
{
    GPIO_TypeDef *p;
    uint16_t pin;
    switch (m) {
    case MOT_A: p = BOARD_EN_A_PORT; pin = BOARD_EN_A_PIN; break;
    case MOT_B: p = BOARD_EN_B_PORT; pin = BOARD_EN_B_PIN; break;
    case MOT_C: p = BOARD_EN_C_PORT; pin = BOARD_EN_C_PIN; break;
    default:    p = BOARD_EN_D_PORT; pin = BOARD_EN_D_PIN; break;
    }
    HAL_GPIO_WritePin(p, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* 软 PWM 脚：C=PD14(右) D=PD15(左) */
static GPIO_TypeDef *soft_port(motor_id_t m, uint8_t rev)
{
    if (m == MOT_C) return rev ? BOARD_MOT_C_L_PORT : BOARD_MOT_C_R_PORT;
    return rev ? BOARD_MOT_D_L_PORT : BOARD_MOT_D_R_PORT;
}
static uint16_t soft_pin(motor_id_t m, uint8_t rev)
{
    if (m == MOT_C) return rev ? BOARD_MOT_C_L_PIN : BOARD_MOT_C_R_PIN;
    return rev ? BOARD_MOT_D_L_PIN : BOARD_MOT_D_R_PIN;
}

static uint32_t cmp_of(int16_t duty, uint32_t arr)
{
    uint32_t d = (duty < 0) ? (uint32_t)(-duty) : (uint32_t)duty;
    if (d > CFG_PWM_PERMILLE) d = CFG_PWM_PERMILLE;
    return (arr + 1u) * d / CFG_PWM_PERMILLE;
}

static TIM_HandleTypeDef s_tim7 = {0};

static void tim7_init(void)
{
    __HAL_RCC_TIM7_CLK_ENABLE();
    s_tim7.Instance               = TIM7;
    s_tim7.Init.Prescaler         = 83u;      /* 84MHz / 84 = 1MHz */
    s_tim7.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_tim7.Init.Period            = CFG_SOFTPWM_STEPS - 1u;  /* 1MHz / 100 = 10kHz */
    s_tim7.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_tim7.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&s_tim7);

    HAL_NVIC_SetPriority(TIM7_IRQn, 1, 0);    /* 仅次于 HardFault，高于所有 FreeRTOS 中断 */
    HAL_NVIC_EnableIRQ(TIM7_IRQn);
    HAL_TIM_Base_Start_IT(&s_tim7);
}

void bsp_motor_init(void)
{
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        g_duty[i] = 0;
        g_brake[i] = 0;
        en_write((motor_id_t)i, false);       /* 先关使能，避免上电乱动 */
    }

    /* 清比较值 */
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_4, 0);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, 0u);   /* 实测: PE12 高电平比例 = CCR/ARR */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, 0);

    /* PB0 在生成代码里是 GPIO 输出，必须改成 TIM3_CH3 复用，否则 B 的正向没有 PWM */
    {
        GPIO_InitTypeDef gi;
        gi.Pin       = GPIO_PIN_0;
        gi.Mode      = GPIO_MODE_AF_PP;
        gi.Pull      = GPIO_NOPULL;
        gi.Speed     = GPIO_SPEED_FREQ_HIGH;
        gi.Alternate = GPIO_AF2_TIM3;
        HAL_GPIO_Init(GPIOB, &gi);
    }

    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);                    /* A 左：普通 CH4 */
    HAL_TIMEx_PWMN_Start(&htim1, TIM_CHANNEL_3);                 /* B 左：只有 CH3N */

    /* CH3N 极性：CC3NP=1 表示"低有效"，CCR3=0 时 OC3N 反而输出高电平，
       会让 B 电机上电后没有指令也一直转。必须清零（高有效），duty=0 才是真低电平。 */
    htim1.Instance->CCER &= (uint32_t)~TIM_CCER_CC3NP;

    /* 软 PWM 脚先拉低（C=PD14 在左半桥侧、D=PD15 在右半桥侧，见 s_pwm 表） */
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        const motor_pwm_t *p = &s_pwm[i];
        if (p->fwd_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 0), soft_pin((motor_id_t)i, 0), GPIO_PIN_RESET);
        if (p->rev_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 1), soft_pin((motor_id_t)i, 1), GPIO_PIN_RESET);
    }
    g_pwm_cnt = 0;

    tim7_init();   /* 10kHz：软 PWM + 蜂鸣器时基（CubeMX 不管理，代码自建） */

    /* 只给存在的电机开 EN；C/D 未装则一直关，避免浮空 PWM 导致误动 */
    for (uint8_t i = 0; i < MOT_MAX; i++) en_write((motor_id_t)i, mot_on(i) != 0u);
}

void bsp_motor_set(motor_id_t m, int16_t duty)
{
    if (m >= MOT_MAX) return;
    if (!mot_on(m)) { g_duty[m] = 0; g_brake[m] = 0; return; }
    if (duty >  1000) duty =  1000;
    if (duty < -1000) duty = -1000;
    g_brake[m] = 0;
    g_duty[m] = duty;

    const motor_pwm_t *p = &s_pwm[m];

    /* duty>0：右半桥 PWM、左半桥 0；duty<0：反之；duty=0：两边都 0（自由停车） */
    uint32_t c_fwd = (duty > 0) ? cmp_of(duty,  p->tim_fwd ? __HAL_TIM_GET_AUTORELOAD(p->tim_fwd) : 0u) : 0u;
    uint32_t arr_rev = p->tim_rev ? __HAL_TIM_GET_AUTORELOAD(p->tim_rev) : 0u;
    uint32_t c_rev = (duty < 0) ? cmp_of(duty, arr_rev) : 0u;
    if (p->rev_is_n) { c_rev = (c_rev >= arr_rev) ? 0u : (arr_rev - c_rev); }

    if (p->tim_fwd && !p->fwd_is_soft) __HAL_TIM_SET_COMPARE(p->tim_fwd, p->ch_fwd, c_fwd);
    if (p->tim_rev && !p->rev_is_soft) __HAL_TIM_SET_COMPARE(p->tim_rev, p->ch_rev, c_rev);

    if (p->fwd_is_soft) {
        GPIO_TypeDef *gp = soft_port(m, 0);
        if (duty <= 0) HAL_GPIO_WritePin(gp, soft_pin(m, 0), GPIO_PIN_RESET);
    }
    if (p->rev_is_soft) {
        GPIO_TypeDef *gp = soft_port(m, 1);
        if (duty >= 0) HAL_GPIO_WritePin(gp, soft_pin(m, 1), GPIO_PIN_RESET);
    }
}

void bsp_motor_set_all(int16_t lf, int16_t lr, int16_t rf, int16_t rr)
{
    bsp_motor_set(MOT_A, lf);
    bsp_motor_set(MOT_B, lr);
    bsp_motor_set(MOT_C, rf);
    bsp_motor_set(MOT_D, rr);
}

void bsp_motor_all_off(void)
{
    for (uint8_t i = 0; i < MOT_MAX; i++) bsp_motor_set((motor_id_t)i, 0);
}

/* 主动刹车：两个半桥同时 100% 导通，绕组短路产生制动转矩。
 * 只在需要快速停住时用，长时间大电流刹车会发热。 */
void bsp_motor_brake(motor_id_t m)
{
    if (m >= MOT_MAX) return;
    if (!mot_on(m)) { g_duty[m] = 0; g_brake[m] = 0; return; }
    const motor_pwm_t *p = &s_pwm[m];
    g_duty[m]  = 0;
    g_brake[m] = 1;

    if (p->tim_fwd && !p->fwd_is_soft) {
        __HAL_TIM_SET_COMPARE(p->tim_fwd, p->ch_fwd, __HAL_TIM_GET_AUTORELOAD(p->tim_fwd) + 1u);
    }
    if (p->tim_rev && !p->rev_is_soft) {
        __HAL_TIM_SET_COMPARE(p->tim_rev, p->ch_rev, __HAL_TIM_GET_AUTORELOAD(p->tim_rev) + 1u);
    }
    /* 软 PWM 侧由 TIM7 中断统一置高 */
}

void bsp_motor_coast(motor_id_t m)
{
    g_brake[m] = 0;
    bsp_motor_set(m, 0);
}

/* 10kHz 中断：100 级软 PWM + 蜂鸣器分频 */
void bsp_motor_softpwm_isr(void)
{
    if (++g_pwm_cnt >= CFG_SOFTPWM_STEPS) g_pwm_cnt = 0;
    uint32_t c = (uint32_t)g_pwm_cnt * CFG_PWM_PERMILLE / CFG_SOFTPWM_STEPS;

    /* 软 PWM 半桥：按 s_pwm 表里标记的 fwd_is_soft / rev_is_soft 决定哪一侧 */
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        const motor_pwm_t *p = &s_pwm[i];
        int16_t d = g_duty[i];

        if (!mot_on(i)) {                      /* 未装的电机：软 PWM 脚保持低 */
            if (p->fwd_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 0), soft_pin((motor_id_t)i, 0), GPIO_PIN_RESET);
            if (p->rev_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 1), soft_pin((motor_id_t)i, 1), GPIO_PIN_RESET);
            continue;
        }

        if (g_brake[i]) {                      /* 刹车：软 PWM 侧也拉高 */
            if (p->fwd_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 0), soft_pin((motor_id_t)i, 0), GPIO_PIN_SET);
            if (p->rev_is_soft) HAL_GPIO_WritePin(soft_port((motor_id_t)i, 1), soft_pin((motor_id_t)i, 1), GPIO_PIN_SET);
            continue;
        }

        if (p->fwd_is_soft) {
            GPIO_TypeDef *gp = soft_port((motor_id_t)i, 0);
            uint16_t     gpin = soft_pin((motor_id_t)i, 0);
            if (d > 0) HAL_GPIO_WritePin(gp, gpin, (c < (uint32_t)d) ? GPIO_PIN_SET : GPIO_PIN_RESET);
            else       HAL_GPIO_WritePin(gp, gpin, GPIO_PIN_RESET);
        }
        if (p->rev_is_soft) {
            GPIO_TypeDef *gp = soft_port((motor_id_t)i, 1);
            uint16_t     gpin = soft_pin((motor_id_t)i, 1);
            if (d < 0) HAL_GPIO_WritePin(gp, gpin, (c < (uint32_t)(-d)) ? GPIO_PIN_SET : GPIO_PIN_RESET);
            else       HAL_GPIO_WritePin(gp, gpin, GPIO_PIN_RESET);
        }
    }

    bsp_buzz_tick();
}

void TIM7_IRQHandler(void)
{
    if (__HAL_TIM_GET_FLAG(&s_tim7, TIM_FLAG_UPDATE) != RESET) {
        __HAL_TIM_CLEAR_FLAG(&s_tim7, TIM_FLAG_UPDATE);
        bsp_motor_softpwm_isr();
    }
}


int16_t bsp_motor_get_duty(motor_id_t m)
{
    if ((uint32_t)m >= (uint32_t)MOT_MAX) return 0;
    return g_duty[m];
}
