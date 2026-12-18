/**
  * @file    bsp.h
  * @brief   板级支持包统一接口。上层 App 只准通过本文件访问硬件。
  */
#ifndef __BSP_H
#define __BSP_H

#include <stdint.h>
#include <stdbool.h>
#include "stm32f4xx_hal.h"
#include "board_pinmap.h"
#include "app_cfg.h"
#include "bsp_oled.h"

/* CubeMX 生成的句柄，定义在 Core/Src 下的各个 .c 里 */
extern ADC_HandleTypeDef   hadc1;
extern TIM_HandleTypeDef   htim1;
extern TIM_HandleTypeDef   htim2;
extern TIM_HandleTypeDef   htim3;
extern TIM_HandleTypeDef   htim4;
extern TIM_HandleTypeDef   htim8;
extern I2C_HandleTypeDef   hi2c2;
extern I2C_HandleTypeDef   hi2c3;
extern SPI_HandleTypeDef   hspi2;
extern UART_HandleTypeDef  huart1;
extern UART_HandleTypeDef  huart4;
extern DMA_HandleTypeDef   hdma_adc1;

/*============================== 时间 ======================================*/
void     bsp_time_init(void);
uint32_t bsp_time_ms(void);
void     bsp_delay_ms(uint32_t ms);   /* blocking delay, HAL_Delay wrapper */
uint32_t bsp_elapsed(uint32_t since);

/*============================== 开关量 ====================================*/
typedef enum { LED_STAT = 0, LED_LINK, LED_MAX } led_id_t;
typedef enum { KEY_1 = 0, KEY_2, KEY_3, KEY_MAX } key_id_t;

void bsp_io_init(void);
void bsp_led_set(led_id_t id, bool on);
void bsp_led_toggle(led_id_t id);
void bsp_key_scan(void);                 /* 10ms 周期调用 */
bool bsp_key_down(key_id_t k);
bool bsp_key_pressed(key_id_t k);        /* 消费一次 */
void bsp_buzzer_tone(uint16_t hz);
void bsp_buzzer_stop(void);
void bsp_buzzer_beep(uint16_t hz, uint16_t ms);
void bsp_buzz_tick(void);                /* 由 TIM7 中断驱动（10kHz），不要外部调用 */
void bsp_wdi_feed(void);

/*============================== 电机 ======================================*/
typedef enum { MOT_A = 0, MOT_B, MOT_C, MOT_D, MOT_MAX } motor_id_t;

void bsp_motor_init(void);
void bsp_motor_set(motor_id_t m, int16_t duty);        /* -1000..+1000 */
void bsp_motor_set_all(int16_t lf, int16_t lr, int16_t rf, int16_t rr);
void bsp_motor_all_off(void);
int16_t bsp_motor_get_duty(motor_id_t m);
void bsp_motor_brake(motor_id_t m);    /* 主动刹车：两半桥同时导通（短路制动） */
void bsp_motor_coast(motor_id_t m);    /* 自由停车：两半桥都关 */
void bsp_motor_softpwm_isr(void);        /* TIM7 中断调用 */

/*============================== 编码器 ====================================*/
void     bsp_encoder_init(void);
void     bsp_encoder_update(void);       /* 每控制周期一次 */
float    bsp_encoder_rps(motor_id_t m);  /* 轮子转速 转/秒 */
int32_t  bsp_encoder_total(motor_id_t m);
void     bsp_encoder_encd_isr(void);     /* PE9/PE11 双沿中断 */

/*============================== 模拟量 ====================================*/
typedef enum { AIN_BAT = 0, AIN_CUR_A, AIN_CUR_B, AIN_CUR_C, AIN_CUR_D, AIN_MAX } ain_id_t;

void     bsp_adc_init(void);
void     bsp_adc_update(void);
uint16_t bsp_adc_mv(ain_id_t ch);
int16_t  bsp_adc_current_ma(uint8_t idx);  /* 0..3 -> A..D */
int16_t  bsp_adc_battery_mv(void);

/*============================== 总线 ======================================*/
typedef enum { BSP_BUS_PC = 0, BSP_BUS_DBG = 1, BSP_BUS_RADIO = 2, BSP_BUS_MAX } bsp_bus_t;

typedef void (*bsp_rx_cb_t)(uint8_t byte, uint8_t port);   /* port: 0=UART4 1=USART1 */
void bsp_bus_set_rx_cb(bsp_rx_cb_t cb);   /* App 注册自己的解析器，Bsp 不认识 App */
void bsp_bus_init(void);
void bsp_bus_write(bsp_bus_t port, const uint8_t *buf, uint16_t len);
void bsp_dbg_printf(const char *fmt, ...);   /* 调试串口 USART1 输出（阻塞发送，仅任务里用） */
void bsp_bus_irq_rx(bsp_bus_t port, uint8_t byte);
/* ---- I2C 统一接口（bsp_i2c.c）----
 * 主控板 I2C2 引脚顺序正确 → 默认走硬件 I2C2（HAL，省 CPU）；
 * 若连续 CFG_I2C_FAIL_SWITCH 次传输失败（遥控板那种 SDA/SCL 反接、
 * 或硬件外设卡死），自动永久切到软件 bit-bang 并打印一次告警。
 * 返回 0 成功；-1 从机 NACK/传输失败；-2 总线异常。只能在任务上下文调用。 */
void    bsp_i2c_init(void);
int     bsp_i2c_probe(uint8_t addr7);
int     bsp_i2c_write(uint8_t addr7, const uint8_t *buf, uint16_t len);
int     bsp_i2c_read(uint8_t addr7, uint8_t *buf, uint16_t len);
int     bsp_i2c_write_reg8(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len);
int     bsp_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len);
int     bsp_i2c_bus_recover(void);
uint8_t bsp_i2c_scan(uint8_t *out, uint8_t max);

/* 当前后端：0=硬件 I2C2  1=软件 bit-bang（bsp_i2c.c 内部状态，供打印用） */
uint8_t bsp_i2c_backend(void);

/* ---- 软件 I2C 引擎（bsp_softi2c.c，仅供 bsp_i2c.c 调用）---- */
void    bsp_sw_i2c_init(void);
int     bsp_sw_i2c_probe(uint8_t addr7);
int     bsp_sw_i2c_write(uint8_t addr7, const uint8_t *buf, uint16_t len);
int     bsp_sw_i2c_read(uint8_t addr7, uint8_t *buf, uint16_t len);
int     bsp_sw_i2c_write_reg8(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len);
int     bsp_sw_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len);
int     bsp_sw_i2c_bus_recover(void);
uint8_t bsp_sw_i2c_scan(uint8_t *out, uint8_t max);

/* nRF24L01 控制脚 */
void bsp_nrf_csn(bool level);
void bsp_nrf_ce(bool level);
bool bsp_nrf_irq(void);
SPI_HandleTypeDef *bsp_nrf_spi(void);
void bsp_nrf_irq_isr(void);
/* nRF24L01+ 初始化（返回 1=模块在位）；poll 每 10ms 调一次 */
uint8_t bsp_nrf_init(void);
void    bsp_nrf_poll(void);
uint8_t bsp_nrf_ready(void);
void    bsp_nrf_set_rx_cb(bsp_rx_cb_t cb);

/* PCA9685 舵机输出 */
void bsp_servo_init(void);
void bsp_servo_us(uint8_t ch, uint16_t us);

#endif /* __BSP_H */
