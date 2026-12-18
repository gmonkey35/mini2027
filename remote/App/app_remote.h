/**
 * @file    app_remote.h
 * @brief   遥控器应用层：摇杆 -> 速度帧 -> nRF
 */
#ifndef APP_REMOTE_H
#define APP_REMOTE_H

#include <stdint.h>

void app_remote_init(void);
void app_remote_poll(void);

float   app_remote_vx(void);
float   app_remote_w(void);
uint8_t app_remote_nrf_ok(void);
uint32_t app_remote_tx_ok(void);
uint32_t app_remote_tx_ng(void);

#endif
