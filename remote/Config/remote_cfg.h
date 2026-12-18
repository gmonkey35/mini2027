/**
 * @file    remote_cfg.h
 * @brief   遥控器（STM32F103C8T6）参数与引脚
 *
 * 引脚（epro 网表核对）：PA0/PA1=摇杆1 X/Y，PA4/PA5=摇杆2 X/Y，PA2/PA3=摇杆3 X/Y
 *                      PA11/PA12=GRIP1/2，PA8=LED_LINK
 *                      PB12=CSN PB0=CE PB9=IRQ PB13/14/15=SPI2
 */
#ifndef REMOTE_CFG_H
#define REMOTE_CFG_H

#include "stm32f1xx_hal.h"

/* 无线 */
#define CFG_NRF_CHANNEL     88u
#define CFG_NRF_PAYLOAD     32u

#define CFG_NRF_CE_PORT     GPIOB
#define CFG_NRF_CE_PIN      GPIO_PIN_0
#define CFG_NRF_CSN_PORT    GPIOB
#define CFG_NRF_CSN_PIN     GPIO_PIN_12
#define CFG_NRF_IRQ_PORT    GPIOB
#define CFG_NRF_IRQ_PIN     GPIO_PIN_9

/* 人机 */
#define CFG_LED_PORT        GPIOA
#define CFG_LED_PIN         GPIO_PIN_8
#define CFG_LED_HB_OK_MS    500u
#define CFG_LED_HB_ERR_MS   100u

#define CFG_KEY_GRIP1_PORT  GPIOA
#define CFG_KEY_GRIP1_PIN   GPIO_PIN_11
#define CFG_KEY_GRIP2_PORT  GPIOA
#define CFG_KEY_GRIP2_PIN   GPIO_PIN_12

/* 摇杆 */
#define CFG_SEND_HZ         20u
#define CFG_JOY_CENTER      2048
#define CFG_JOY_DEADZONE    300
/* 摇杆1（SW1）轴分配：X=MOVE_X(PA0)、Y=MOVE_Y(PA1)
 * 1 = X 控转向(w)、Y 控前后(vx)   ← 默认
 * 0 = X 控前后(vx)、Y 控转向(w)   （如果你习惯"推 X 前进"）
 * 注：ARM_1(PA4)/ARM_2(PA5)/ARM_3(PA2)/ARM_4(PA3) 暂时不参与控制 */
#define CFG_JOY_X_IS_W      1

#define CFG_VX_MAX          1.20f
#define CFG_W_MAX           1.50f

/* 协议（与主控 App/comm.c 一致：A5 5A | len | type | payload | crc8） */
#define CFG_SOF1            0xA5u
#define CFG_SOF2            0x5Au
#define CFG_TYPE_VEL        0x10u
#define CFG_TYPE_ESTOP      0x13u


/* OLED (SSD1306 128x64, software I2C on PB10=SDA / PB11=SCL) */
#define CFG_OLED_ADDR        0x3Cu
#define CFG_OLED_ADDR_ALT    0x3Du

#endif
