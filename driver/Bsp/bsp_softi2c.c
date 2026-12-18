/**
  ******************************************************************************
  * @file    bsp_softi2c.c（软件 I2C 引擎，被 bsp_i2c.c 调用）
  * @brief   软件 I2C（bit-bang）—— 主控板 I2C2 总线：PB10 = SCL，PB11 = SDA
  *
  * 为什么用软件模拟而不是硬件 I2C2：
  *   1) 引脚顺序可任意指定（遥控板就是 SDA/SCL 反着接的，硬件 I2C 无法纠正）
  *   2) 不依赖 CubeMX 里的时钟/占空比/上升时间参数，生成代码改动不影响时序
  *   3) 出问题时可以直接用示波器对着两根脚抓波形，逐位可读
  *   4) 从机时钟拉伸（clock stretching）由我们自己等，不会被外设状态机卡死
  * 代价：占 CPU（每次读一个字节约 20us @400kHz），不能在中断里调用。
  *
  * 总线上的器件（都在 I2C2 上，靠地址区分）：
  *   0x68 MPU6050   / 0x40 PCA9685 / 0x40 INA226（地址冲突，见硬件文档）
  *   0x3C OLED      / 0x51 AT24Cxx（若装）
  *
  * 引脚是开漏输出 + 板上 4.7k 上拉，所以写 1 = 释放，写 0 = 拉低；
  * 读 SDA 直接读 IDR，不受输出寄存器影响。
  ******************************************************************************
  */

#include "bsp.h"

/*--------------------------- 引脚操作宏 -----------------------------*/
#define SCL_PORT   BOARD_I2C2_SCL_PORT
#define SCL_PIN    BOARD_I2C2_SCL_PIN
#define SDA_PORT   BOARD_I2C2_SDA_PORT
#define SDA_PIN    BOARD_I2C2_SDA_PIN

#define SCL_H()    HAL_GPIO_WritePin(SCL_PORT, SCL_PIN, GPIO_PIN_SET)
#define SCL_L()    HAL_GPIO_WritePin(SCL_PORT, SCL_PIN, GPIO_PIN_RESET)
#define SDA_H()    HAL_GPIO_WritePin(SDA_PORT, SDA_PIN, GPIO_PIN_SET)
#define SDA_L()    HAL_GPIO_WritePin(SDA_PORT, SDA_PIN, GPIO_PIN_RESET)
#define SDA_READ() (HAL_GPIO_ReadPin(SDA_PORT, SDA_PIN) == GPIO_PIN_SET)
#define SCL_READ() (HAL_GPIO_ReadPin(SCL_PORT, SCL_PIN) == GPIO_PIN_SET)

/*--------------------------- 返回码 -----------------------------*/
#define I2C_OK        0
#define I2C_ERR_NACK (-1)   /* 从机没应答（器件不在 / 地址错） */
#define I2C_ERR_BUS  (-2)   /* 总线卡住（SDA 一直被拉低 / SCL 不释放） */

/*--------------------------- 时序 -----------------------------*/
static void i2c_dly(void)
{
    for (volatile uint32_t i = 0; i < CFG_SWI2C_NOP; i++) {
        __NOP();
    }
}

/* 等 SCL 真正变高（从机可能正在拉伸时钟），超时返回非 0 */
static int scl_wait_high(void)
{
    uint32_t n = CFG_SWI2C_TIMEOUT;
    while (!SCL_READ()) {
        if (--n == 0u) return I2C_ERR_BUS;
        i2c_dly();
    }
    return I2C_OK;
}

/*--------------------------- 基本时序 -----------------------------*/
static int i2c_start(void)
{
    SDA_H();
    SCL_H();
    i2c_dly();
    if (scl_wait_high() != I2C_OK) return I2C_ERR_BUS;
    if (!SDA_READ()) return I2C_ERR_BUS;     /* SDA 被别的从机按住 → 总线忙 */
    SDA_L();
    i2c_dly();
    SCL_L();
    i2c_dly();
    return I2C_OK;
}

static void i2c_stop(void)
{
    SDA_L();
    i2c_dly();
    SCL_H();
    i2c_dly();
    SDA_H();
    i2c_dly();
}

/* 写一个字节，返回 I2C_OK 表示从机应答 */
static int i2c_write_byte(uint8_t b)
{
    for (uint8_t i = 0; i < 8u; i++) {
        if (b & 0x80u) SDA_H(); else SDA_L();
        b = (uint8_t)(b << 1);
        i2c_dly();
        SCL_H();
        i2c_dly();
        SCL_L();
        i2c_dly();
    }
    SDA_H();                 /* 释放 SDA，准备读应答 */
    i2c_dly();
    SCL_H();
    i2c_dly();
    int ack = SDA_READ() ? I2C_ERR_NACK : I2C_OK;
    SCL_L();
    i2c_dly();
    return ack;
}

/* 读一个字节，ack=1 表示回 ACK（还要继续读），ack=0 表示 NACK（最后一字节） */
static uint8_t i2c_read_byte(int ack)
{
    uint8_t b = 0;
    SDA_H();
    for (uint8_t i = 0; i < 8u; i++) {
        i2c_dly();
        SCL_H();
        i2c_dly();
        b = (uint8_t)((b << 1) | (SDA_READ() ? 1u : 0u));
        SCL_L();
        i2c_dly();
    }
    if (ack) SDA_L(); else SDA_H();
    i2c_dly();
    SCL_H();
    i2c_dly();
    SCL_L();
    i2c_dly();
    SDA_H();
    return b;
}

/*--------------------------- 初始化 / 总线恢复 -----------------------------*/
void bsp_sw_i2c_init(void)
{
    GPIO_InitTypeDef g = { 0 };
    g.Pin   = SCL_PIN | SDA_PIN;
    g.Mode  = GPIO_MODE_OUTPUT_OD;      /* 开漏，靠板上 4.7k 上拉 */
    g.Pull  = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(SCL_PORT, &g);
    if (SDA_PORT != SCL_PORT) HAL_GPIO_Init(SDA_PORT, &g);

    SCL_H();
    SDA_H();
    i2c_dly();
}

/* 总线卡死救援：从机在传输出错后可能一直拉低 SDA，
   此时给它补 9 个时钟，让它把数据位走完、释放总线 */
int bsp_sw_i2c_bus_recover(void)
{
    SDA_H();
    for (uint8_t i = 0; i < 9u; i++) {
        SCL_L();
        i2c_dly();
        SCL_H();
        i2c_dly();
        if (SDA_READ()) break;
    }
    i2c_stop();
    return SDA_READ() ? I2C_OK : I2C_ERR_BUS;
}

/*--------------------------- 对外接口 -----------------------------*/
/* 探测某地址是否有器件应答（0x00..0x7F） */
int bsp_sw_i2c_probe(uint8_t addr7)
{
    int r = i2c_start();
    if (r != I2C_OK) return r;
    r = i2c_write_byte((uint8_t)(addr7 << 1));
    i2c_stop();
    return r;
}

int bsp_sw_i2c_write(uint8_t addr7, const uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0u) return I2C_ERR_BUS;
    int r = i2c_start();
    if (r != I2C_OK) return r;
    r = i2c_write_byte((uint8_t)(addr7 << 1));
    for (uint16_t i = 0; (i < len) && (r == I2C_OK); i++) {
        r = i2c_write_byte(buf[i]);
    }
    i2c_stop();
    return r;
}

int bsp_sw_i2c_read(uint8_t addr7, uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0u) return I2C_ERR_BUS;
    int r = i2c_start();
    if (r != I2C_OK) return r;
    r = i2c_write_byte((uint8_t)((addr7 << 1) | 0x01u));
    for (uint16_t i = 0; (i < len) && (r == I2C_OK); i++) {
        buf[i] = i2c_read_byte((i + 1u) < len);
    }
    i2c_stop();
    return r;
}

/* 寄存器写：先发寄存器地址，再发数据 */
int bsp_sw_i2c_write_reg8(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    int r = i2c_start();
    if (r != I2C_OK) return r;
    r = i2c_write_byte((uint8_t)(addr7 << 1));
    if (r == I2C_OK) r = i2c_write_byte(reg);
    for (uint16_t i = 0; (i < len) && (r == I2C_OK); i++) {
        r = i2c_write_byte(buf[i]);
    }
    i2c_stop();
    return r;
}

/* 寄存器读：先写寄存器地址（不 STOP，改 RESTART），再读 */
int bsp_sw_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0u) return I2C_ERR_BUS;
    int r = i2c_start();
    if (r != I2C_OK) return r;
    r = i2c_write_byte((uint8_t)(addr7 << 1));
    if (r == I2C_OK) r = i2c_write_byte(reg);
    if (r == I2C_OK) {
        /* 重复起始条件 */
        SDA_H();
        i2c_dly();
        SCL_H();
        i2c_dly();
        if (scl_wait_high() != I2C_OK) { i2c_stop(); return I2C_ERR_BUS; }
        SDA_L();
        i2c_dly();
        SCL_L();
        i2c_dly();
        r = i2c_write_byte((uint8_t)((addr7 << 1) | 0x01u));
    }
    for (uint16_t i = 0; (i < len) && (r == I2C_OK); i++) {
        buf[i] = i2c_read_byte((i + 1u) < len);
    }
    i2c_stop();
    return r;
}

/* 扫总线：把有应答的地址填进 out，返回个数。
 * 典型用法：上电时扫一遍，串口打印出来，立刻知道屏/IMU/舵机板在不在 */
uint8_t bsp_sw_i2c_scan(uint8_t *out, uint8_t max)
{
    uint8_t n = 0;
    for (uint8_t a = 0x08u; a < 0x78u; a++) {
        if (bsp_sw_i2c_probe(a) == I2C_OK) {
            if (n < max) out[n] = a;
            n++;
        }
    }
    return n;
}
