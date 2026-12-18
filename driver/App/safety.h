#ifndef SAFETY_H
#define SAFETY_H
#include "app.h"

void    safety_init(void);
void    safety_tick(void);          /* 100Hz */
uint8_t safety_fault(void);
uint8_t safety_is_armed(void);
void    safety_estop(void);
void    safety_arm(void);
void    safety_clear(void);

#endif
