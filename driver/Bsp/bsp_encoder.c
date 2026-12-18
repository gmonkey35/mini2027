/* 编码器：A(TIM2)/B(TIM8)/C(TIM4) 硬件正交，D(PE9/PE11) 双沿中断软件解码
 *
 * 11-09 版接线把 A/B 两相对调（EA_A/EA_B 互换），正转方向会与旧版相反，
 * 用 CFG_ENC_POL_x 统一修正，不要改接线。
 */
#include "bsp.h"

static int32_t  g_total[MOT_MAX];
static int16_t  g_delta[MOT_MAX];
static uint16_t g_last_cnt[MOT_MAX];

static const int8_t s_pol[MOT_MAX] = {
    CFG_ENC_POL_A, CFG_ENC_POL_B, CFG_ENC_POL_C, CFG_ENC_POL_D
};

static volatile int32_t g_encd_cnt;
static volatile uint8_t g_encd_state;

static TIM_HandleTypeDef *enc_tim(motor_id_t m)
{
    switch (m) {
    case MOT_A: return &htim2;
    case MOT_B: return &htim8;
    case MOT_C: return &htim4;
    default:    return NULL;
    }
}

void bsp_encoder_init(void)
{
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        g_total[i] = 0; g_delta[i] = 0; g_last_cnt[i] = 0;
    }
    g_encd_cnt = 0;
    g_encd_state = 0;

    HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL);
    HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
    HAL_TIM_Encoder_Start(&htim8, TIM_CHANNEL_ALL);

    g_last_cnt[MOT_A] = (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);
    g_last_cnt[MOT_B] = (uint16_t)__HAL_TIM_GET_COUNTER(&htim8);
    g_last_cnt[MOT_C] = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);

    /* D 通道当前电平，作为软件解码初态 */
    uint8_t s = 0;
    if (HAL_GPIO_ReadPin(BOARD_ENC_D_A_PORT, BOARD_ENC_D_A_PIN) == GPIO_PIN_SET) s |= 0x01u;
    if (HAL_GPIO_ReadPin(BOARD_ENC_D_B_PORT, BOARD_ENC_D_B_PIN) == GPIO_PIN_SET) s |= 0x02u;
    g_encd_state = s;
}

void bsp_encoder_update(void)
{
    const motor_id_t order[3] = { MOT_A, MOT_B, MOT_C };
    for (uint8_t i = 0; i < 3; i++) {
        motor_id_t m = order[i];
        uint16_t now = (uint16_t)__HAL_TIM_GET_COUNTER(enc_tim(m));
        int16_t  d   = (int16_t)(now - g_last_cnt[m]);
        g_last_cnt[m] = now;
        d = (int16_t)(d * s_pol[m]);
        g_delta[m] = d;
        g_total[m] += d;
    }

    /* D：软件解码计数在中断里累加，这里取增量 */
    int32_t now_d = g_encd_cnt;
    int32_t d_d   = (now_d - g_total[MOT_D]) * s_pol[MOT_D];
    g_delta[MOT_D] = (int16_t)d_d;
    g_total[MOT_D] = now_d;
}

float bsp_encoder_rps(motor_id_t m)
{
    if (m >= MOT_MAX) return 0.0f;
    return (float)g_delta[m] * (float)CFG_CTRL_HZ / (CFG_ENC_CPR * CFG_GEAR_RATIO);
}

int32_t bsp_encoder_total(motor_id_t m) { return (m < MOT_MAX) ? g_total[m] : 0; }

/* 正交解码表：idx = (上一状态<<2) | 当前状态，状态 = (B<<1)|A */
void bsp_encoder_encd_isr(void)
{
    static const int8_t tbl[16] = {
         0, -1,  1,  0,
         1,  0,  0, -1,
        -1,  0,  0,  1,
         0,  1, -1,  0
    };
    uint8_t s = 0;
    if (HAL_GPIO_ReadPin(BOARD_ENC_D_A_PORT, BOARD_ENC_D_A_PIN) == GPIO_PIN_SET) s |= 0x01u;
    if (HAL_GPIO_ReadPin(BOARD_ENC_D_B_PORT, BOARD_ENC_D_B_PIN) == GPIO_PIN_SET) s |= 0x02u;
    uint8_t idx = (uint8_t)(((g_encd_state << 2) | s) & 0x0Fu);
    g_encd_cnt += tbl[idx];
    g_encd_state = s;
}
