/* 总线：USART1 调试 / UART4 上位机 / I2C2 传感器舵机 / I2C3 OLED / SPI2 nRF24L01 */
#include <string.h>
#include "bsp.h"

static uint8_t  g_rx_byte[2];
static bsp_rx_cb_t g_rx_cb;

/*------------------------- UART -------------------------*/
void bsp_bus_write(bsp_bus_t port, const uint8_t *buf, uint16_t len)
{
    if (!buf || !len) return;
    if (port == BSP_BUS_DBG) HAL_UART_Transmit(&huart1, (uint8_t *)buf, len, 20);
    else                     HAL_UART_Transmit(&huart4, (uint8_t *)buf, len, 20);
}

void bsp_bus_set_rx_cb(bsp_rx_cb_t cb) { g_rx_cb = cb; }

void bsp_bus_irq_rx(bsp_bus_t port, uint8_t byte)
{
    /* 谁关心谁注册：Bsp 只负责把字节转发出去 */
    if (g_rx_cb) g_rx_cb(byte, (uint8_t)port);

    /* 继续收下一个字节 */
    if (port == BSP_BUS_DBG) HAL_UART_Receive_IT(&huart1, &g_rx_byte[0], 1);
    else                     HAL_UART_Receive_IT(&huart4, &g_rx_byte[1], 1);
}

/* 所有接收完成都走这里 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)      bsp_bus_irq_rx(BSP_BUS_DBG, g_rx_byte[0]);
    else if (huart->Instance == UART4)  bsp_bus_irq_rx(BSP_BUS_PC,  g_rx_byte[1]);
}

/*------------------------- I2C --------------------------*/
/* I2C 全部走软件模拟（bsp_softi2c.c），不再使用 HAL 硬件 I2C2/I2C3 */

/*------------------------- nRF24L01 ---------------------*/
void bsp_nrf_csn(bool level)
{
    HAL_GPIO_WritePin(BOARD_NRF_CSN_PORT, BOARD_NRF_CSN_PIN,
                      level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void bsp_nrf_ce(bool level)
{
    HAL_GPIO_WritePin(BOARD_NRF_CE_PORT, BOARD_NRF_CE_PIN,
                      level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool bsp_nrf_irq(void)
{
    return HAL_GPIO_ReadPin(BOARD_NRF_IRQ_PORT, BOARD_NRF_IRQ_PIN) == GPIO_PIN_RESET;
}

SPI_HandleTypeDef *bsp_nrf_spi(void) { return &hspi2; }

void bsp_nrf_irq_isr(void) { bsp_led_toggle(LED_LINK); }

/* 外部中断分发（CubeMX 生成的 EXTI 处理函数最终都会进这里） */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == BOARD_ENC_D_A_PIN || pin == BOARD_ENC_D_B_PIN) bsp_encoder_encd_isr();
    else if (pin == BOARD_NRF_IRQ_PIN) bsp_nrf_irq_isr();
}

/*------------------------- PCA9685 舵机 ------------------*/
#define PCA9685_MODE1     0x00u
#define PCA9685_PRESCALE  0xFEu
#define PCA9685_LED0_ON_L 0x06u

static void pca_write(uint8_t reg, uint8_t val)
{
    (void)bsp_i2c_write_reg8(CFG_ADDR_PCA9685, reg, &val, 1u);
}

void bsp_servo_init(void)
{
    for (uint8_t i = 0; i < CFG_SERVO_COUNT; i++) bsp_servo_us(i, 1500);

    pca_write(PCA9685_MODE1, 0x10u);                       /* SLEEP，才能写预分频 */
    /* 50Hz：prescale = round(25MHz / (4096 * 50)) - 1 = 121 */
    pca_write(PCA9685_PRESCALE, 121u);
    pca_write(PCA9685_MODE1, 0x20u);                       /* 自动递增，唤醒 */
    HAL_Delay(1);
}

/* us: 500..2500，20ms 周期对应 4096 计数 */
void bsp_servo_us(uint8_t ch, uint16_t us)
{
    if (ch >= CFG_SERVO_COUNT) return;
    if (us < CFG_SERVO_MIN_US) us = CFG_SERVO_MIN_US;
    if (us > CFG_SERVO_MAX_US) us = CFG_SERVO_MAX_US;

    uint16_t off = (uint16_t)(((uint32_t)us * 4096u) / 20000u);
    uint8_t b[4];
    b[0] = 0x00u;                              /* ON_L  */
    b[1] = 0x00u;                              /* ON_H  */
    b[2] = (uint8_t)(off & 0xFFu);             /* OFF_L */
    b[3] = (uint8_t)(off >> 8);                /* OFF_H */
    (void)bsp_i2c_write_reg8(CFG_ADDR_PCA9685, (uint8_t)(PCA9685_LED0_ON_L + 4u * ch), b, 4u);
}

void bsp_bus_init(void)
{
    memset(g_rx_byte, 0, sizeof(g_rx_byte));
    bsp_i2c_init();          /* 软件 I2C 必须先起，PCA9685/OLED 都挂在上面 */

    HAL_UART_Receive_IT(&huart1, &g_rx_byte[0], 1);
    HAL_UART_Receive_IT(&huart4, &g_rx_byte[1], 1);

    bsp_nrf_csn(true);
    bsp_nrf_ce(false);
    bsp_servo_init();
}

/*==================== 调试打印（USART1） ====================*/
#include <stdio.h>
#include <stdarg.h>

void bsp_dbg_printf(const char *fmt, ...)
{
    char buf[192];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (n > 0) {
        if (n > (int)sizeof(buf) - 1) n = (int)sizeof(buf) - 1;
        HAL_UART_Transmit(&huart1, (uint8_t *)buf, (uint16_t)n, 50);
    }
}
