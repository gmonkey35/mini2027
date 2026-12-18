/**
  ******************************************************************************
  * @file    bsp_oled.h
  * @brief   SSD1306 128x64 OLED 驱动（I2C，走 bsp_i2c 的硬件/软件双后端）
  ******************************************************************************
  */

#ifndef __BSP_OLED_H
#define __BSP_OLED_H

#include <stdint.h>

#define CFG_OLED_W   128u
#define CFG_OLED_H    64u
#define CFG_OLED_LINE_H   16u          /* 8x16 字库，一屏 4 行 */
#define CFG_OLED_LINES     4u
#define CFG_OLED_COLS     16u          /* 每行 16 个字符 */

/* 初始化：自动探测 0x3C / 0x3D 两个常见地址。
 * 返回 1 = 找到屏并初始化完成，0 = 没找到（不阻塞程序，只是不显示） */
uint8_t bsp_oled_init(void);

/* 屏是否可用（初始化成功且后续传输没连续失败） */
uint8_t bsp_oled_present(void);
uint8_t bsp_oled_addr(void);

/* 清屏（只清显存，要 bsp_oled_flush 才真正显示） */
void bsp_oled_clear(void);
void bsp_oled_clear_line(uint8_t line);

/* 在第 line 行（0..3）、第 col 列（0..15）写字符串，超出部分截断 */
void bsp_oled_text(uint8_t line, uint8_t col, const char *s);

/* 在第 line 行右侧画一个进度条（0..100），用于显示电流/电量占比 */
void bsp_oled_bar(uint8_t line, uint8_t pct);

/* 把显存推给屏（一帧 8 页 × 128 字节，分 4 次 32 字节传输） */
void bsp_oled_flush(void);

/* 上电开机画面（会自己 flush） */
void bsp_oled_splash(const char *line1, const char *line2, const char *line3);

#endif /* __BSP_OLED_H */
