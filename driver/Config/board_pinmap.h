/**
  ******************************************************************************
  * @file    board_pinmap.h
  * @brief   全场硬件引脚映射表（唯一真源）
  *          来源：ProPrj_机甲杯华南大猫队电控硬件_2026-11-09.epro
  *          校核：SHEET/2.小车主控 网络表逐脚比对（2026-11-09 版）
  *          改硬件时只改这里，其它代码一律引用 BOARD_xxx 宏
  ******************************************************************************
  * 2026-11-09 版变更（相对 11-04 版）：
  *   EN_C/EN_D   PC0/PC3 → PD3/PD5（PC0/PC3 不再并联，互灌电流问题消失）
  *   PWMC_L      PD2 → PA7(TIM3_CH2)      PWMB_R  PA7 → PB0(TIM3_CH3)
  *   PWMC_R      PB0 → PD14（软 PWM）      PWMB_L  PE14 → PE12 / PWMA_L PE12 → PE14
  *   EA_A/EA_B   对调   CUR_A/CUR_B 对调
  *   LED1        PD13 → PD12              LINK_LED PC8 → PD13
  *   OLED(I2C3)  取消 → PA8/PC9 空出
  ******************************************************************************
  */
#ifndef __BOARD_PINMAP_H
#define __BOARD_PINMAP_H

#include "stm32f4xx_hal.h"

/*---------------------------------------------------------------------------
 * 主控 STM32F407VET6  LQFP100
 * 引脚总数 100，本工程使用 51 个；PD3/PD5 已是唯一 EN 引脚，必须配置。
 *-------------------------------------------------------------------------*/

/* 电机 A/B/C/D 使能（高有效，单脚驱动，无并联） */
#define BOARD_EN_A_PORT        GPIOE
#define BOARD_EN_A_PIN         GPIO_PIN_6
#define BOARD_EN_B_PORT        GPIOE
#define BOARD_EN_B_PIN         GPIO_PIN_7
#define BOARD_EN_C_PORT        GPIOD
#define BOARD_EN_C_PIN         GPIO_PIN_3
#define BOARD_EN_D_PORT        GPIOD
#define BOARD_EN_D_PIN         GPIO_PIN_5

/* 12-06 版：四台电机的 R/L 全部对调（原理图上换的，不是接线错）
   A：右半桥 PE14(TIM1_CH4) / 左半桥 PA6(TIM3_CH1) */
#define BOARD_MOT_A_R_PORT     GPIOE
#define BOARD_MOT_A_R_PIN      GPIO_PIN_14
#define BOARD_MOT_A_L_PORT     GPIOA
#define BOARD_MOT_A_L_PIN      GPIO_PIN_6

/* 电机 B：右半桥 PE12(TIM1_CH3N) / 左半桥 PB0(TIM3_CH3) */
#define BOARD_MOT_B_R_PORT     GPIOE
#define BOARD_MOT_B_R_PIN      GPIO_PIN_12
#define BOARD_MOT_B_L_PORT     GPIOB
#define BOARD_MOT_B_L_PIN      GPIO_PIN_0

/* 电机 C：右半桥 PA7(TIM3_CH2) / 左半桥 PD14（无定时器通道 → 软件 PWM） */
#define BOARD_MOT_C_R_PORT     GPIOA
#define BOARD_MOT_C_R_PIN      GPIO_PIN_7
#define BOARD_MOT_C_L_PORT     GPIOD
#define BOARD_MOT_C_L_PIN      GPIO_PIN_14

/* 电机 D：右半桥 PD15（无定时器通道 → 软件 PWM） / 左半桥 PB1(TIM3_CH4) */
#define BOARD_MOT_D_R_PORT     GPIOD
#define BOARD_MOT_D_R_PIN      GPIO_PIN_15
#define BOARD_MOT_D_L_PORT     GPIOB
#define BOARD_MOT_D_L_PIN      GPIO_PIN_1

/* 编码器 A：PA0/PA1 → TIM2 CH1/CH2（硬件正交）
   12-06 版：A/B 四组全部对调（EA_A=PA0） */
#define BOARD_ENC_A_A_PORT     GPIOA
#define BOARD_ENC_A_A_PIN      GPIO_PIN_0
#define BOARD_ENC_A_B_PORT     GPIOA
#define BOARD_ENC_A_B_PIN      GPIO_PIN_1

/* 编码器 B：PC7/PC6 → TIM8 CH1/CH2（避开 TIM3 的 PWM 占用） */
#define BOARD_ENC_B_A_PORT     GPIOC
#define BOARD_ENC_B_A_PIN      GPIO_PIN_7
#define BOARD_ENC_B_B_PORT     GPIOC
#define BOARD_ENC_B_B_PIN      GPIO_PIN_6

/* 编码器 C：PB7/PB6 → TIM4 CH1/CH2（硬件正交） */
#define BOARD_ENC_C_A_PORT     GPIOB
#define BOARD_ENC_C_A_PIN      GPIO_PIN_7
#define BOARD_ENC_C_B_PORT     GPIOB
#define BOARD_ENC_C_B_PIN      GPIO_PIN_6

/* 编码器 D：PE11/PE9 → EXTI 双沿软件解码（TIM1 已让给电机 A/B 半桥） */
#define BOARD_ENC_D_A_PORT     GPIOE
#define BOARD_ENC_D_A_PIN      GPIO_PIN_11
#define BOARD_ENC_D_B_PORT     GPIOE
#define BOARD_ENC_D_B_PIN      GPIO_PIN_9

/* 电流采样 ADC1（注意 A/B 相对旧版对调：CUR_A 在 PA5） */
#define BOARD_ADC_BAT_PORT     GPIOA
#define BOARD_ADC_BAT_PIN      GPIO_PIN_3
#define BOARD_ADC_BAT_CH       ADC_CHANNEL_3   /* PA3  电池分压 */
#define BOARD_ADC_CUR_A_CH     ADC_CHANNEL_5   /* PA5  电机 A（11-09 版） */
#define BOARD_ADC_CUR_B_CH     ADC_CHANNEL_4   /* PA4  电机 B（11-09 版） */
#define BOARD_ADC_CUR_C_CH     ADC_CHANNEL_11  /* PC1  电机 C */
#define BOARD_ADC_CUR_D_CH     ADC_CHANNEL_12  /* PC2  电机 D */

/* 采集 / 控制 IO */
#define BOARD_BUZZER_PORT      GPIOC
#define BOARD_BUZZER_PIN       GPIO_PIN_4     /* YS-SBZ1230 无源蜂鸣器 */
#define BOARD_LED1_PORT        GPIOD
#define BOARD_LED1_PIN         GPIO_PIN_12    /* 11-09 版：PD13 → PD12 */
#define BOARD_LED_LINK_PORT    GPIOD
#define BOARD_LED_LINK_PIN     GPIO_PIN_13    /* 11-09 版：PC8 → PD13 */
#define BOARD_WDI_PORT         GPIOD
#define BOARD_WDI_PIN          GPIO_PIN_6     /* TPS3823 喂狗，周期必须 < 1.6s */

/* 按键（上拉输入，按下为低） */
#define BOARD_KEY1_PORT        GPIOB
#define BOARD_KEY1_PIN         GPIO_PIN_8
#define BOARD_KEY2_PORT        GPIOB
#define BOARD_KEY2_PIN         GPIO_PIN_9
#define BOARD_KEY3_PORT        GPIOD
#define BOARD_KEY3_PIN         GPIO_PIN_7

/* nRF24L01（SPI2），插座移到 U10（2×4 排针） */
#define BOARD_NRF_SPI          SPI2
#define BOARD_NRF_SPI_CLK_EN   __HAL_RCC_SPI2_CLK_ENABLE
#define BOARD_NRF_CSN_PORT     GPIOB
#define BOARD_NRF_CSN_PIN      GPIO_PIN_12
#define BOARD_NRF_CE_PORT      GPIOE
#define BOARD_NRF_CE_PIN       GPIO_PIN_8
#define BOARD_NRF_IRQ_PORT     GPIOE
#define BOARD_NRF_IRQ_PIN      GPIO_PIN_10

/* 传感器中断 */
#define BOARD_IMU_INT_PORT     GPIOC
#define BOARD_IMU_INT_PIN      GPIO_PIN_5

/* I2C2 = PB10/PB11  → MPU6050(0x68) / PCA9685(0x40) / U4 模块座 / U9 GH1.25
   11-09 版取消 OLED，I2C3(PA8/PC9) 不再使用 */
#define BOARD_I2C2_SCL_PORT    GPIOB
#define BOARD_I2C2_SCL_PIN     GPIO_PIN_10
#define BOARD_I2C2_SDA_PORT    GPIOB
#define BOARD_I2C2_SDA_PIN     GPIO_PIN_11

/* 串口：USART1 = PA9/PA10 → CN1(XH4P)，UART4 = PC10/PC11 → H9(PZ254V) */
#define BOARD_UART_DBG_PORT    GPIOA
#define BOARD_UART_DBG_TX_PIN  GPIO_PIN_9
#define BOARD_UART_DBG_RX_PIN  GPIO_PIN_10
#define BOARD_UART_DOWN_PORT   GPIOC
#define BOARD_UART_DOWN_TX_PIN GPIO_PIN_10
#define BOARD_UART_DOWN_RX_PIN GPIO_PIN_11

/* I2C 从机地址 */
#define ADDR_MPU6050           0x68
#define ADDR_PCA9685           0x40
/* INA226 位于「1.小车电源」板，不在主控 I2C 总线上，无地址冲突 */

/*---------------------------------------------------------------------------
 * 预留 / 空出的引脚（11-09 版新增，可用于后续扩展）
 *   PC0  PC3   —— 原 EN_C/EN_D 并联脚，现已空出
 *   PA8  PC9   —— 原 OLED(I2C3)，已取消
 *   PC8        —— 原 LINK_LED
 *   PD0  PD1   —— 未使用
 *   PD8 ~ PD11 / PE13 / PE15 —— 引到 H12 排针
 *-------------------------------------------------------------------------*/
#define BOARD_RESERVED_PINS  "PC0,PC3,PA8,PC8,PC9,PD0,PD1"

#endif /* __BOARD_PINMAP_H */
