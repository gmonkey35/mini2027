/**
  ******************************************************************************
  * @file    app_ui.h
  * @brief   人机界面：OLED 显示 + 按键提示（App 层，只调 bsp_xxx 模块 API，不碰 HAL）
  ******************************************************************************
  */

#ifndef __APP_UI_H
#define __APP_UI_H

#include <stdint.h>

/* 上电调用一次：点亮 OLED、扫一遍 I2C 总线并打印、显示开机画面 */
void ui_init(void);

/* 由 ui 任务循环调用（内部自己按 5Hz 节流），两页自动轮换 */
void ui_task_200ms(void);

/* 1 = OLED 在位可用 */
uint8_t ui_oled_ok(void);

#endif /* __APP_UI_H */
