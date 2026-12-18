/* 状态灯 / 按键 / 蜂鸣器 / 看门狗 */
#include "bsp.h"

static uint8_t  g_key_stable;
static uint8_t  g_key_edge;
static uint32_t g_key_ms[KEY_MAX];

static volatile uint16_t g_buzz_hz;
static volatile uint16_t g_beep_ms;
static volatile uint32_t g_beep_start;
static volatile uint32_t g_buzz_acc;
static volatile uint8_t  g_buzz_level;

static void led_write(led_id_t id, bool on)
{
    GPIO_TypeDef *p = (id == LED_STAT) ? BOARD_LED1_PORT : BOARD_LED_LINK_PORT;
    uint16_t pin    = (id == LED_STAT) ? BOARD_LED1_PIN  : BOARD_LED_LINK_PIN;
    HAL_GPIO_WritePin(p, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void bsp_io_init(void)
{
    g_key_stable = 0; g_key_edge = 0;
    for (uint8_t i = 0; i < KEY_MAX; i++) g_key_ms[i] = 0;
    g_buzz_hz = 0; g_beep_ms = 0; g_buzz_acc = 0; g_buzz_level = 0;
    led_write(LED_STAT, false);
    led_write(LED_LINK, false);
    HAL_GPIO_WritePin(BOARD_WDI_PORT, BOARD_WDI_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BOARD_BUZZER_PORT, BOARD_BUZZER_PIN, GPIO_PIN_RESET);
}

void bsp_led_set(led_id_t id, bool on) { if (id < LED_MAX) led_write(id, on); }

void bsp_led_toggle(led_id_t id)
{
    if (id >= LED_MAX) return;
    GPIO_TypeDef *p = (id == LED_STAT) ? BOARD_LED1_PORT : BOARD_LED_LINK_PORT;
    uint16_t pin    = (id == LED_STAT) ? BOARD_LED1_PIN  : BOARD_LED_LINK_PIN;
    HAL_GPIO_TogglePin(p, pin);
}

static uint8_t key_raw(void)
{
    uint8_t v = 0;
    if (HAL_GPIO_ReadPin(BOARD_KEY1_PORT, BOARD_KEY1_PIN) == GPIO_PIN_RESET) v |= 0x01u;
    if (HAL_GPIO_ReadPin(BOARD_KEY2_PORT, BOARD_KEY2_PIN) == GPIO_PIN_RESET) v |= 0x02u;
    if (HAL_GPIO_ReadPin(BOARD_KEY3_PORT, BOARD_KEY3_PIN) == GPIO_PIN_RESET) v |= 0x04u;
    return v;
}

void bsp_key_scan(void)
{
    uint32_t now = bsp_time_ms();
    uint8_t raw = key_raw();
    for (uint8_t i = 0; i < KEY_MAX; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        uint8_t r = (raw & bit) ? 1u : 0u;
        uint8_t s = (g_key_stable & bit) ? 1u : 0u;
        if (r != s) {
            if (g_key_ms[i] == 0) g_key_ms[i] = now;
            else if (now - g_key_ms[i] >= 10u) {
                g_key_ms[i] = 0;
                if (r) g_key_stable |= bit;
                else   g_key_stable &= (uint8_t)~bit;
                if (r) g_key_edge |= bit;
            }
        } else {
            g_key_ms[i] = 0;
        }
    }
}

bool bsp_key_down(key_id_t k) { return (k < KEY_MAX) && ((g_key_stable >> k) & 1u); }

bool bsp_key_pressed(key_id_t k)
{
    if (k >= KEY_MAX) return false;
    uint8_t bit = (uint8_t)(1u << k);
    if (g_key_edge & bit) { g_key_edge &= (uint8_t)~bit; return true; }
    return false;
}

/* 蜂鸣器：PC4 由 TIM7 中断按频率翻转，只能在 ISR 里改 g_buzz_hz */
void bsp_buzzer_tone(uint16_t hz) { g_buzz_hz = (hz > 10000u) ? 10000u : hz; }

void bsp_buzzer_stop(void)
{
    g_buzz_hz = 0;
    g_buzz_level = 0;
    HAL_GPIO_WritePin(BOARD_BUZZER_PORT, BOARD_BUZZER_PIN, GPIO_PIN_RESET);
}

void bsp_buzzer_beep(uint16_t hz, uint16_t ms)
{
    g_beep_start = bsp_time_ms();
    g_beep_ms = ms;
    bsp_buzzer_tone(hz);
}

void bsp_wdi_feed(void)
{
    HAL_GPIO_WritePin(BOARD_WDI_PORT, BOARD_WDI_PIN, GPIO_PIN_SET);
    for (volatile uint32_t i = 0; i < 200u; i++) { __NOP(); }
    HAL_GPIO_WritePin(BOARD_WDI_PORT, BOARD_WDI_PIN, GPIO_PIN_RESET);
}

/* TIM7 (CFG_SOFTPWM_HZ) 调用：蜂鸣器相位累加 + 到点自动停 */
void bsp_buzz_tick(void)
{
    if (g_beep_ms && (bsp_time_ms() - g_beep_start) > g_beep_ms) {
        g_beep_ms = 0;
        bsp_buzzer_stop();
    }
    if (g_buzz_hz == 0) return;
    /* 相位累加：每 tick 加 2*f，溢出一次翻转一次 -> 实际翻转频率 2f，
       输出方波频率正好等于 f，且 f 与 tick 不成整数比时也不跑调 */
    g_buzz_acc += (uint32_t)g_buzz_hz * 2u;
    if (g_buzz_acc >= CFG_SOFTPWM_HZ) {
        g_buzz_acc -= CFG_SOFTPWM_HZ;
        g_buzz_level ^= 1u;
        HAL_GPIO_WritePin(BOARD_BUZZER_PORT, BOARD_BUZZER_PIN,
                          g_buzz_level ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
}
