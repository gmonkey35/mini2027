/* ADC1 五通道扫描 + DMA 循环，顺序与 .ioc 的 Rank 一一对应：
   Rank1 CH3=电池  Rank2 CH4=电流A  Rank3 CH5=电流B  Rank4 CH11=电流C  Rank5 CH12=电流D */
#include "bsp.h"

#define BSP_BAT_DIV     6.0f     /* 电池分压比，实测标定后填（例如 100k/20k = 6） */
#define BSP_SHUNT_MOHM  2.0f     /* 采样电阻 2mΩ */
#define BSP_INA_GAIN    50.0f    /* INA180A2 = 50 V/V */

static uint16_t g_dma_buf[AIN_MAX];
static uint16_t g_mv[AIN_MAX];

void bsp_adc_init(void)
{
    for (uint8_t i = 0; i < AIN_MAX; i++) { g_dma_buf[i] = 0; g_mv[i] = 0; }

    /* STM32F4 的 ADC 没有校准寄存器（那是 F3/L4/H7），不需要 Calibration_Start */
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)g_dma_buf, AIN_MAX) != HAL_OK) { }

    /* 关掉传输完成/半传输中断：5 通道连续转换时 TC 中断频率可达十几 kHz，
       而且回调什么都不做，纯属白烧 CPU（曾把主循环饿死，表现为 OLED 不亮）。
       循环缓冲由 DMA 自己刷新，控制环读内存即可，TE 中断保留用于异常。 */
    if (hadc1.DMA_Handle != NULL) {
        __HAL_DMA_DISABLE_IT(hadc1.DMA_Handle, DMA_IT_TC);
        __HAL_DMA_DISABLE_IT(hadc1.DMA_Handle, DMA_IT_HT);
    }
}

void bsp_adc_update(void)
{
    /* DMA 一直在跑，这里只做换算，避免控制环里读寄存器 */
    for (uint8_t i = 0; i < AIN_MAX; i++) {
        g_mv[i] = (uint16_t)(((uint32_t)g_dma_buf[i] * 3300u) / 4095u);
    }
}

uint16_t bsp_adc_mv(ain_id_t ch) { return (ch < AIN_MAX) ? g_mv[ch] : 0; }

int16_t bsp_adc_current_ma(uint8_t idx)
{
    if (idx > 3) return 0;
    float mv = (float)g_mv[AIN_CUR_A + idx];
    /* V = I * Rshunt * Gain  ->  I(mA) = mV / (Rshunt*Gain) */
    float ma = mv / (BSP_SHUNT_MOHM * 0.001f * BSP_INA_GAIN);
    return (int16_t)ma;
}

int16_t bsp_adc_battery_mv(void)
{
    float v = (float)g_mv[AIN_BAT] * BSP_BAT_DIV;
    if (v > 32000.0f) v = 32000.0f;
    return (int16_t)v;
}
