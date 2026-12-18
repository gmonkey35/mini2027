#ifndef APP_MAIN_H
#define APP_MAIN_H

/* main() 的 USER CODE 2 里调用：初始化 BSP 与各模块
 * 4 个 FreeRTOS 任务由 CubeMX 在面板里创建（freertos.c），
 * 任务体转发到下面 4 个函数。 */
void app_start(void);

void app_task_ctrl(void const *arg);   /* 500Hz 底盘闭环 */
void app_task_comm(void const *arg);   /* 100Hz 通信 + 安全 */
void app_task_ui(void const *arg);     /* 50Hz 按键/灯/蜂鸣器 */
void app_task_arm(void const *arg);    /* 50Hz 舵机刷新 */

#endif
