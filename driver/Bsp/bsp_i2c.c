/**
  ******************************************************************************
  * @file    bsp_i2c.c
  * @brief   I2C 统一接口：优先硬件 I2C2，失败自动退回软件 bit-bang
  *
  * 后端选择策略（"能用硬件的用硬件，不行再用软件"）：
  *   1) 上电默认走硬件 I2C2（HAL），CPU 零开销、速度高——主控板 PB10=SCL、
  *      PB11=SDA 顺序正确，硬件能正常用。
  *   2) 每次传输失败（NACK / 总线错误 / 超时）累计一次；连续
  *      CFG_I2C_FAIL_SWITCH（默认 3）次失败后，判定"硬件这条路走不通"，
  *      永久切到软件 bit-bang，并打印一次告警（只在切换时打印，不刷屏）。
  *   3) 切到软件后不再切回——中途来回切会让两根引脚在 AF/开漏之间反复
  *      重配，反而更容易出问题；真要切回，复位即可。
  *
  * 什么时候硬件会失败：
  *   - 遥控板那种 SDA/SCL 反接（F1 的 I2C2 没有交换 remap，硬件无解）
  *   - I2C 外设被从机拉死（BUSY 不清），HAL 一直返回 HAL_BUSY
  *   - 现场走线太长、上拉不足，400kHz 硬件时序太陡峭
  *
  * 注意：本文件所有函数都是忙等/阻塞调用，只能在任务上下文使用，
  *       不要在中断里调用（软件后端会占用几十微秒）。
  ******************************************************************************
  */

#include "bsp.h"

/* 后端编号 */
#define I2C_BE_HW   0u
#define I2C_BE_SW   1u

static uint8_t s_backend = I2C_BE_HW;   /* 当前后端 */
static uint8_t s_fail_run = 0u;         /* 连续失败计数 */
static uint8_t s_switched = 0u;         /* 是否已经切过（只切一次） */

/* 统一返回码 */
#define I2C_OK        0
#define I2C_ERR_NACK (-1)
#define I2C_ERR_BUS  (-2)

/* 硬件后端正常返回 0，否则 -1 —— 让上层只看到 0/负数 */
static int hw_result(HAL_StatusTypeDef st)
{
    return (st == HAL_OK) ? I2C_OK : I2C_ERR_NACK;
}

/* 记录一次结果：成功清计数，失败累加，够数就切软件 */
static void note_result(int r)
{
    if (r == I2C_OK) {
        s_fail_run = 0u;
        return;
    }
    if (s_fail_run < 0xFFu) s_fail_run++;

    if (!s_switched && s_fail_run >= CFG_I2C_FAIL_SWITCH) {
        s_switched = 1u;
        s_backend  = I2C_BE_SW;
        bsp_sw_i2c_init();                    /* 引脚由 AF 改成开漏 */
        bsp_dbg_printf("[i2c] HW I2C2 failed %u times -> fallback to SW I2C\r\n",
                       (unsigned)s_fail_run);
    }
}

/*--------------------------- 初始化 -----------------------------*/
/* 硬件后端不需要做什么：MX_I2C2_Init() 已经在 main() 里配好 AF 引脚和 400kHz。
   这里只重置状态，并把当前后端打出来，便于上电一眼确认。 */
/* 上电自愈：上一次传输没走完（MCU 复位时正忙、从机拉住 SCL）会让 BUSY 永远置位，
   之后每一次读写都直接失败。这里先软复位外设，必要时用 GPIO 补 9 个时钟 + STOP。 */
static void hw_bus_fix(void)
{
    if ((hi2c2.Instance->SR2 & I2C_SR2_BUSY) == 0u) return;

    __HAL_I2C_DISABLE(&hi2c2);
    __HAL_I2C_ENABLE(&hi2c2);
    if ((hi2c2.Instance->SR2 & I2C_SR2_BUSY) == 0u) {
        bsp_dbg_printf("[i2c] BUSY cleared by PE toggle\r\n");
        return;
    }

    bsp_dbg_printf("[i2c] bus stuck -> gpio clock recovery\r\n");
    GPIO_InitTypeDef io;
    io.Pin   = GPIO_PIN_10 | GPIO_PIN_11;
    io.Mode  = GPIO_MODE_OUTPUT_OD;
    io.Pull  = GPIO_PULLUP;
    io.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &io);

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_SET);     /* 放 SDA */
    for (uint8_t i = 0; i < 10u; i++) {                       /* 补 9+ 个时钟 */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
        HAL_Delay(1);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
        HAL_Delay(1);
    }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_RESET);    /* 手动 STOP */
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_SET);
    HAL_Delay(1);

    HAL_I2C_DeInit(&hi2c2);                                   /* MspInit 会把引脚改回 AF_OD */
    (void)HAL_I2C_Init(&hi2c2);
}

void bsp_i2c_init(void)
{
    s_backend  = I2C_BE_HW;
    s_fail_run = 0u;
    s_switched = 0u;
    hw_bus_fix();
    bsp_dbg_printf("[i2c] backend = HW I2C2 (PB10/PB11, 400kHz)\r\n");
}

uint8_t bsp_i2c_backend(void) { return s_backend; }

/*--------------------------- 探测 -----------------------------*/
int bsp_i2c_probe(uint8_t addr7)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_probe(addr7);

    HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(&hi2c2, (uint16_t)(addr7 << 1), 2u,
                                                 CFG_I2C_TIMEOUT_MS);
    /* 探测失败绝大多数是"这个地址本来就没器件"，属于正常现象（扫总线时会出现上百次），
       绝不能拿它当切换依据；真正的总线故障由下面的读写失败来判定。 */
    return hw_result(st);
}

/*--------------------------- 写 -----------------------------*/
int bsp_i2c_write(uint8_t addr7, const uint8_t *buf, uint16_t len)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_write(addr7, buf, len);

    HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(&hi2c2, (uint16_t)(addr7 << 1),
                                                   (uint8_t *)buf, len, CFG_I2C_TIMEOUT_MS);
    int r = hw_result(st);
    note_result(r);
    return r;
}

/*--------------------------- 读 -----------------------------*/
int bsp_i2c_read(uint8_t addr7, uint8_t *buf, uint16_t len)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_read(addr7, buf, len);

    HAL_StatusTypeDef st = HAL_I2C_Master_Receive(&hi2c2, (uint16_t)(addr7 << 1),
                                                  buf, len, CFG_I2C_TIMEOUT_MS);
    int r = hw_result(st);
    note_result(r);
    return r;
}

/*--------------------------- 寄存器写 -----------------------------*/
int bsp_i2c_write_reg8(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_write_reg8(addr7, reg, buf, len);

    HAL_StatusTypeDef st = HAL_I2C_Mem_Write(&hi2c2, (uint16_t)(addr7 << 1), reg,
                                             I2C_MEMADD_SIZE_8BIT, (uint8_t *)buf, len,
                                             CFG_I2C_TIMEOUT_MS);
    int r = hw_result(st);
    note_result(r);
    return r;
}

/*--------------------------- 寄存器读 -----------------------------*/
int bsp_i2c_read_reg8(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_read_reg8(addr7, reg, buf, len);

    HAL_StatusTypeDef st = HAL_I2C_Mem_Read(&hi2c2, (uint16_t)(addr7 << 1), reg,
                                            I2C_MEMADD_SIZE_8BIT, buf, len,
                                            CFG_I2C_TIMEOUT_MS);
    int r = hw_result(st);
    note_result(r);
    return r;
}

/*--------------------------- 总线救援 -----------------------------*/
/* 硬件后端：先关外设再重初始化（HAL 的经典解法）；
   软件后端：补 9 个时钟让从机释放 SDA。 */
int bsp_i2c_bus_recover(void)
{
    if (s_backend == I2C_BE_SW) return bsp_sw_i2c_bus_recover();

    (void)HAL_I2C_DeInit(&hi2c2);
    (void)HAL_I2C_Init(&hi2c2);
    s_fail_run = 0u;
    return I2C_OK;
}

/*--------------------------- 扫总线 -----------------------------*/
uint8_t bsp_i2c_scan(uint8_t *out, uint8_t max)
{
    uint8_t n = 0u;
    for (uint8_t a = 0x08u; a < 0x78u; a++) {
        if (bsp_i2c_probe(a) == I2C_OK) {
            if (n < max) out[n] = a;
            n++;
        }
    }
    return n;
}
