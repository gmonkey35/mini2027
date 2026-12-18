#include "bsp.h"

void bsp_time_init(void) { }
uint32_t bsp_time_ms(void) { return HAL_GetTick(); }
uint32_t bsp_elapsed(uint32_t since) { return HAL_GetTick() - since; }
void bsp_delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

