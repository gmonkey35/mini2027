/**
 * @file    bsp_adc.c
 * @brief   6 路摇杆 ADC：DMA 循环搬运 + 归一化（带死区）
 */
#include "bsp.h"
#include <math.h>

#define ADC_N   6u

static uint16_t s_buf[ADC_N];

void bsp_adc_start(void)
{
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)s_buf, ADC_N) != HAL_OK) {
        Error_Handler();
    }
}

uint16_t bsp_adc_raw(uint8_t i)
{
    return (i < ADC_N) ? s_buf[i] : (uint16_t)CFG_JOY_CENTER;
}

/* 返回 -1.0 .. +1.0，死区内为 0，死区外重新映射到满量程 */
float bsp_adc_norm(uint8_t i)
{
    int32_t v = (int32_t)bsp_adc_raw(i) - (int32_t)CFG_JOY_CENTER;
    int32_t dz = (int32_t)CFG_JOY_DEADZONE;
    float r;

    if (v > dz)       { r = (float)(v - dz) / (float)(2047 - dz); }
    else if (v < -dz) { r = (float)(v + dz) / (float)(2048 - dz); }
    else              { r = 0.0f; }

    if (r > 1.0f)  r = 1.0f;
    if (r < -1.0f) r = -1.0f;
    return r;
}
