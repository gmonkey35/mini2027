/**
 * @file    bsp_low.c
 * @brief   时基 / 引脚 / 按键 / 调试串口
 */
#include "bsp.h"
#include <stdarg.h>
#include <stdio.h>

void bsp_low_init(void)
{
    GPIO_InitTypeDef g = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PA8 = LED_LINK 推挽输出 */
    HAL_GPIO_WritePin(CFG_LED_PORT, CFG_LED_PIN, GPIO_PIN_RESET);
    g.Pin = CFG_LED_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(CFG_LED_PORT, &g);

    /* PB0 = NRF_CE，默认低（待机） */
    HAL_GPIO_WritePin(CFG_NRF_CE_PORT, CFG_NRF_CE_PIN, GPIO_PIN_RESET);
    g.Pin = CFG_NRF_CE_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(CFG_NRF_CE_PORT, &g);

    /* PB12 = NRF_CSN，默认高（未选中） */
    HAL_GPIO_WritePin(CFG_NRF_CSN_PORT, CFG_NRF_CSN_PIN, GPIO_PIN_SET);
    g.Pin = CFG_NRF_CSN_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(CFG_NRF_CSN_PORT, &g);

    /* PA11/PA12/PA9 上拉输入（按键低有效） */
    g.Pin = CFG_KEY_GRIP1_PIN | CFG_KEY_GRIP2_PIN;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &g);
}

uint32_t bsp_ms(void) { return HAL_GetTick(); }

int bsp_elapsed(uint32_t *t, uint32_t ms)
{
    uint32_t now = HAL_GetTick();
    if ((uint32_t)(now - *t) >= ms) { *t = now; return 1; }
    return 0;
}

void bsp_delay_ms(uint32_t ms) { HAL_Delay(ms); }

void bsp_dbg_printf(const char *fmt, ...)
{
    char b[160];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    if (n > 0) {
        if (n > (int)sizeof(b) - 1) n = (int)sizeof(b) - 1;
        HAL_UART_Transmit(&huart1, (uint8_t *)b, (uint16_t)n, 50);
    }
}

uint8_t bsp_key_grip1(void)
{
    return (HAL_GPIO_ReadPin(CFG_KEY_GRIP1_PORT, CFG_KEY_GRIP1_PIN) == GPIO_PIN_RESET) ? 1u : 0u;
}

uint8_t bsp_key_grip2(void)
{
    return (HAL_GPIO_ReadPin(CFG_KEY_GRIP2_PORT, CFG_KEY_GRIP2_PIN) == GPIO_PIN_RESET) ? 1u : 0u;
}
