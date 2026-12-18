/**
 * @file    bsp.h
 * @brief   遥控器 Bsp 层：这一层说"写寄存器/读引脚"，上层只用这里。
 */
#ifndef BSP_H
#define BSP_H

#include <stdint.h>
#include "bsp_oled.h"
#include "main.h"
#include "stm32f1xx_hal.h"
#include "remote_cfg.h"

extern ADC_HandleTypeDef hadc1;
extern SPI_HandleTypeDef hspi2;
extern UART_HandleTypeDef huart1;

void     bsp_low_init(void);
uint32_t bsp_ms(void);
int      bsp_elapsed(uint32_t *t, uint32_t ms);
void     bsp_delay_ms(uint32_t ms);
void     bsp_dbg_printf(const char *fmt, ...);

uint8_t  bsp_key_grip1(void);
uint8_t  bsp_key_grip2(void);

void     bsp_adc_init(void);

void     bsp_adc_start(void);
void     bsp_adc_dma_irq_handler(void);   /* call from DMA1_Channel1_IRQHandler */
uint16_t bsp_adc_raw(uint8_t i);
float    bsp_adc_norm(uint8_t i);

uint8_t  bsp_nrf_init(void);
uint8_t  bsp_nrf_ready(void);
uint8_t  bsp_nrf_send(const uint8_t *buf, uint8_t len);

#endif
