/**
 * @file    bsp_periph.c
 * @brief   ADC1（6 通道扫描 + DMA 循环）
 *
 * 为什么 ADC 不交给 CubeMX：
 *   F1 的 ADC 在我们的 .ioc 往返里会被 CubeMX 丢掉（IPNb 里没有 ADC1），
 *   所以 ADC1 的句柄、时钟、引脚、DMA 全部在这里自建，不依赖生成代码。
 *   SPI2 / USART1 由 CubeMX 生成的 Src/main.c 里 MX_SPI2_Init / MX_USART1_UART_Init 负责。
 */
#include "bsp.h"

ADC_HandleTypeDef hadc1;
static DMA_HandleTypeDef hdma_adc1;

void bsp_adc_init(void)
{
    ADC_ChannelConfTypeDef s = {0};
    GPIO_InitTypeDef g = {0};
    uint32_t i;

    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* ADC 时钟 = PCLK2/6 = 12MHz（F1 上限 14MHz） */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_ADCPRE) | RCC_CFGR_ADCPRE_DIV6;

    /* PA0..PA5 模拟输入 */
    g.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5;
    g.Mode = GPIO_MODE_ANALOG;
    g.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &g);

    /* DMA1_Channel1：ADC1 -> 内存，循环，半字，内存递增 */
    hdma_adc1.Instance = DMA1_Channel1;
    hdma_adc1.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_adc1.Init.MemInc = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode = DMA_CIRCULAR;
    hdma_adc1.Init.Priority = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) { Error_Handler(); }

    __HAL_LINKDMA(&hadc1, DMA_Handle, hdma_adc1);
    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);

    /* ADC1：6 通道、扫描、连续 */
    hadc1.Instance = ADC1;
    hadc1.Init.ScanConvMode = ADC_SCAN_ENABLE;
    hadc1.Init.ContinuousConvMode = ENABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 6;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) { Error_Handler(); }

    for (i = 0; i < 6u; i++) {
        s.Channel = (uint32_t)(ADC_CHANNEL_0 + i);
        s.Rank = (uint8_t)(ADC_REGULAR_RANK_1 + i);
        s.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
        if (HAL_ADC_ConfigChannel(&hadc1, &s) != HAL_OK) { Error_Handler(); }
    }
}

/* DMA1_Channel1 transfer-complete forwarding.
 * The HAL_ADC_Start_DMA path enables the DMA IRQ, so a real vector is
 * mandatory: without it the CPU falls into the weak Infinite_Loop handler
 * the moment the first transfer completes and the firmware appears dead. */
void bsp_adc_dma_irq_handler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1);
}
