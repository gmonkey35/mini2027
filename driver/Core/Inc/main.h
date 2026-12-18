/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define EN_A_Pin GPIO_PIN_6
#define EN_A_GPIO_Port GPIOE
#define ADC_CUR_C_Pin GPIO_PIN_1
#define ADC_CUR_C_GPIO_Port GPIOC
#define ADC_CUR_D_Pin GPIO_PIN_2
#define ADC_CUR_D_GPIO_Port GPIOC
#define ENC_A_CHA_Pin GPIO_PIN_0
#define ENC_A_CHA_GPIO_Port GPIOA
#define ENC_A_CHB_Pin GPIO_PIN_1
#define ENC_A_CHB_GPIO_Port GPIOA
#define ADC_BAT_Pin GPIO_PIN_3
#define ADC_BAT_GPIO_Port GPIOA
#define ADC_CUR_B_Pin GPIO_PIN_4
#define ADC_CUR_B_GPIO_Port GPIOA
#define ADC_CUR_A_Pin GPIO_PIN_5
#define ADC_CUR_A_GPIO_Port GPIOA
#define MOT_A_R_Pin GPIO_PIN_6
#define MOT_A_R_GPIO_Port GPIOA
#define MOT_C_L_Pin GPIO_PIN_7
#define MOT_C_L_GPIO_Port GPIOA
#define BUZZER_Pin GPIO_PIN_4
#define BUZZER_GPIO_Port GPIOC
#define IMU_INT_Pin GPIO_PIN_5
#define IMU_INT_GPIO_Port GPIOC
#define IMU_INT_EXTI_IRQn EXTI9_5_IRQn
#define MOT_B_R_Pin GPIO_PIN_0
#define MOT_B_R_GPIO_Port GPIOB
#define MOT_D_R_Pin GPIO_PIN_1
#define MOT_D_R_GPIO_Port GPIOB
#define EN_B_Pin GPIO_PIN_7
#define EN_B_GPIO_Port GPIOE
#define NRF_CE_Pin GPIO_PIN_8
#define NRF_CE_GPIO_Port GPIOE
#define ENC_D_A_Pin GPIO_PIN_9
#define ENC_D_A_GPIO_Port GPIOE
#define ENC_D_A_EXTI_IRQn EXTI9_5_IRQn
#define NRF_IRQ_Pin GPIO_PIN_10
#define NRF_IRQ_GPIO_Port GPIOE
#define NRF_IRQ_EXTI_IRQn EXTI15_10_IRQn
#define ENC_D_B_Pin GPIO_PIN_11
#define ENC_D_B_GPIO_Port GPIOE
#define ENC_D_B_EXTI_IRQn EXTI15_10_IRQn
#define MOT_B_L_Pin GPIO_PIN_12
#define MOT_B_L_GPIO_Port GPIOE
#define MOT_A_L_Pin GPIO_PIN_14
#define MOT_A_L_GPIO_Port GPIOE
#define I2C2_SCL_Pin GPIO_PIN_10
#define I2C2_SCL_GPIO_Port GPIOB
#define I2C2_SDA_Pin GPIO_PIN_11
#define I2C2_SDA_GPIO_Port GPIOB
#define NRF_CSN_Pin GPIO_PIN_12
#define NRF_CSN_GPIO_Port GPIOB
#define SPI2_SCK_Pin GPIO_PIN_13
#define SPI2_SCK_GPIO_Port GPIOB
#define SPI2_MISO_Pin GPIO_PIN_14
#define SPI2_MISO_GPIO_Port GPIOB
#define SPI2_MOSI_Pin GPIO_PIN_15
#define SPI2_MOSI_GPIO_Port GPIOB
#define LED1_Pin GPIO_PIN_12
#define LED1_GPIO_Port GPIOD
#define LED_LINK_Pin GPIO_PIN_13
#define LED_LINK_GPIO_Port GPIOD
#define ENC_B_CHA_Pin GPIO_PIN_6
#define ENC_B_CHA_GPIO_Port GPIOC
#define ENC_B_CHB_Pin GPIO_PIN_7
#define ENC_B_CHB_GPIO_Port GPIOC
#define I2C3_SDA_Pin GPIO_PIN_9
#define I2C3_SDA_GPIO_Port GPIOC
#define I2C3_SCL_Pin GPIO_PIN_8
#define I2C3_SCL_GPIO_Port GPIOA
#define USART1_TX_Pin GPIO_PIN_9
#define USART1_TX_GPIO_Port GPIOA
#define USART1_RX_Pin GPIO_PIN_10
#define USART1_RX_GPIO_Port GPIOA
#define UART4_TX_Pin GPIO_PIN_10
#define UART4_TX_GPIO_Port GPIOC
#define UART4_RX_Pin GPIO_PIN_11
#define UART4_RX_GPIO_Port GPIOC
#define MOT_C_R_Pin GPIO_PIN_14
#define MOT_C_R_GPIO_Port GPIOD
#define EN_C_Pin GPIO_PIN_3
#define EN_C_GPIO_Port GPIOD
#define MOT_D_L_Pin GPIO_PIN_15
#define MOT_D_L_GPIO_Port GPIOD
#define EN_D_Pin GPIO_PIN_5
#define EN_D_GPIO_Port GPIOD
#define WDI_Pin GPIO_PIN_6
#define WDI_GPIO_Port GPIOD
#define KEY3_Pin GPIO_PIN_7
#define KEY3_GPIO_Port GPIOD
#define ENC_C_CHA_Pin GPIO_PIN_6
#define ENC_C_CHA_GPIO_Port GPIOB
#define ENC_C_CHB_Pin GPIO_PIN_7
#define ENC_C_CHB_GPIO_Port GPIOB
#define KEY1_Pin GPIO_PIN_8
#define KEY1_GPIO_Port GPIOB
#define KEY2_Pin GPIO_PIN_9
#define KEY2_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
