/**
 ******************************************************************************
 * @file    app_ui.h
 * @brief   Remote board OLED status pages
 ******************************************************************************
 */
#ifndef __APP_UI_H
#define __APP_UI_H

#include <stdint.h>

void ui_init(void);      /* call once after app_remote_init() */
void ui_tick(void);      /* call from the main loop, self-throttled to 5 Hz */

#endif /* __APP_UI_H */
