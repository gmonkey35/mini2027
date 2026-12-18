/**
  ******************************************************************************
  * @file    bsp_oled.h
  * @brief   Remote board SSD1306 128x64 OLED (software I2C on PB10/PB11)
  *
  *  NOTE about the remote board hardware:
  *    net OLED_SDA = PB10, net OLED_SCL = PB11
  *  This is the OPPOSITE of the main board (PB10=SCL).  The STM32F1 I2C2
  *  peripheral cannot swap SDA/SCL, so this board must use bit-banged I2C.
  *  That is why the remote firmware carries its own tiny software-I2C driver
  *  instead of reusing bsp_i2c from the main board.
  ******************************************************************************
  */

#ifndef __BSP_OLED_H
#define __BSP_OLED_H

#include <stdint.h>

#define CFG_OLED_W        128u
#define CFG_OLED_H         64u
#define CFG_OLED_LINE_H    16u
#define CFG_OLED_LINES      4u
#define CFG_OLED_COLS      16u

/* SW I2C pins: SDA = PB10, SCL = PB11 (open drain, external 4.7k pull-up) */
#define OLED_SCL_PORT   GPIOB
#define OLED_SCL_PIN    GPIO_PIN_11
#define OLED_SDA_PORT   GPIOB
#define OLED_SDA_PIN    GPIO_PIN_10

uint8_t bsp_oled_init(void);          /* 1 = panel found and initialised */
uint8_t bsp_oled_present(void);
uint8_t bsp_oled_addr(void);

void bsp_oled_clear(void);
void bsp_oled_clear_line(uint8_t line);

/* write text at line 0..3, column 0..15 (8x16 font), truncated to 16 chars */
void bsp_oled_text(uint8_t line, uint8_t col, const char *s);

/* progress bar at the right end of the given line, 0..100 */
void bsp_oled_bar(uint8_t line, uint8_t pct);

/* push the framebuffer to the panel */
void bsp_oled_flush(void);

#endif /* __BSP_OLED_H */
