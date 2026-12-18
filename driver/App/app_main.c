/* 应用层：BSP 初始化 + 4 个任务的具体逻辑
 *
 * 任务本体（谁创建、优先级、栈大小）在 CubeMX 面板 Middleware->FREERTOS 里配，
 * 生成的 Core/Src/freertos.c 只负责创建，然后转发到本文件的 app_task_xxx()。
 */
#include "cmsis_os.h"
volatile int32_t g_st[4][2];
#include <stdio.h>
#include "app_main.h"
#include "app.h"
#include "chassis.h"
#include "arm.h"
#include "comm.h"
#include "safety.h"
#include "app_ui.h"
#include "bsp.h"

/*======================== 500Hz 底盘闭环 ========================*/
void app_task_ctrl(void const *arg)
{
    (void)arg;
    uint32_t next = bsp_time_ms();

    for (;;) {
        bsp_encoder_update();      /* 读 4 路编码器增量 */
        chassis_update();          /* 差速 + IMU 修正 + PI + 写 PWM */
        bsp_adc_update();          /* DMA 缓冲换算成 mV */

        next += (1000u / CFG_CTRL_HZ);              /* 累加，误差不漂 */
        int32_t wait = (int32_t)(next - bsp_time_ms());
        osDelay((wait > 0) ? (uint32_t)wait : 1u);
    }
}

/*======================== 100Hz 通信 + 安全 =====================*/
void app_task_comm(void const *arg)
{
    (void)arg;
    cmd_vel_t vel;
    arm_cmd_t arm;
    uint32_t last_telem = 0;

    for (;;) {
        bsp_nrf_poll();                          /* 无线收包 → 喂给 comm 解析器 */
        if (comm_poll(&vel, &arm)) {              /* 收到新指令 */
            chassis_set_cmd(vel.vx, vel.w);
            arm_set_joint(ARM_JOINT_YAW,      (float)arm.yaw      * 0.01f);
            arm_set_joint(ARM_JOINT_SHOULDER, (float)arm.shoulder * 0.01f);
            arm_set_joint(ARM_JOINT_ELBOW,    (float)arm.elbow    * 0.01f);
            arm_set_joint(ARM_JOINT_WRIST,    (float)arm.wrist    * 0.01f);
            arm_set_grip(arm.grip);
            safety_arm();
            bsp_led_set(LED_LINK, true);
        }

        if (bsp_elapsed(last_telem) >= 100u) {    /* 10Hz 回传遥测 */
            telemetry_t t;
            last_telem = bsp_time_ms();
            for (uint8_t i = 0; i < 4; i++) {
                t.cur_ma[i]    = chassis_get_current_ma(i);
                t.wheel_rpm[i] = chassis_get_rpm(i);
            }
            t.bat_mv = bsp_adc_battery_mv();
            t.fault  = safety_fault();
            t.link   = (uint8_t)comm_active_link();
            comm_tx_telemetry(&t);
        }

        safety_tick();                            /* 过流/失联/低压/喂狗 */
        osDelay(10);
    }
}

/*======================== 50Hz 人机 =============================*/
void app_task_ui(void const *arg)
{
    (void)arg;
    uint32_t blink = 0;
    uint32_t stat  = 0;

    for (;;) {
        bsp_key_scan();
        ui_task_200ms();                    /* OLED: 5Hz repaint, 3s page turn */

        if (bsp_key_pressed(KEY_1)) { safety_clear(); safety_arm(); bsp_buzzer_beep(2000, 80);  bsp_dbg_printf("[KEY] KEY1 reset+arm\r\n"); }
        if (bsp_key_pressed(KEY_2)) { safety_estop();               bsp_buzzer_beep(500, 300);  bsp_dbg_printf("[KEY] KEY2 estop\r\n"); }
        if (bsp_key_pressed(KEY_3)) { arm_center();                 bsp_buzzer_beep(3000, 60);  bsp_dbg_printf("[KEY] KEY3 arm center\r\n"); }

        /* 链路灯 2Hz 闪 */
        if (bsp_elapsed(blink) >= 500u) {
            blink = bsp_time_ms();
            bsp_led_toggle(LED_LINK);
        }

        /* 1Hz 状态行：没接电机时能看出 ADC/定时器是否在工作 */
        if (bsp_elapsed(stat) >= 1000u) {
            stat = bsp_time_ms();
            bsp_dbg_printf("[%5lus] bat=%dmV I=[%d,%d,%d,%d]mA rpm=[%d,%d,%d,%d] fault=0x%02X heap=%u\r\n",
                           (unsigned long)(stat / 1000u),
                           (int)bsp_adc_battery_mv(),
                           (int)chassis_get_current_ma(0), (int)chassis_get_current_ma(1),
                           (int)chassis_get_current_ma(2), (int)chassis_get_current_ma(3),
                           (int)chassis_get_rpm(0), (int)chassis_get_rpm(1),
                           (int)chassis_get_rpm(2), (int)chassis_get_rpm(3),
                           (unsigned)safety_fault(),
                           (unsigned)xPortGetFreeHeapSize());
        }
        osDelay(20);
    }
}

/*======================== 50Hz 舵机 =============================*/
void app_task_arm(void const *arg)
{
    (void)arg;
    for (;;) {
        arm_update();
        osDelay(20);
    }
}

/*======================== 上电初始化 ===========================*/
static void app_stage(const char *s)
{
    bsp_wdi_feed();   /* TPS3823 1.6s 窗口：启动阶段每一步都喂一次 */
    bsp_dbg_printf("[BOOT] %-14s ok\r\n", s);
}

void app_start(void)
{
    bsp_wdi_feed();
    /* CubeMX 把 HAL 时基从 SysTick 换成了 TIM6，但没生成它的中断函数也没开 NVIC。
     * 不开这个中断，HAL_GetTick() 永远返回 0 → 所有超时/延时判定全部失效。 */
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, 15, 0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);

    bsp_time_init();
    bsp_bus_init();                        /* 串口最先起来，后面才能打印 */
    bsp_dbg_printf("\r\n\r\n=== MAIJIA F407 BOOT ===\r\n");
    bsp_dbg_printf("[BOOT] build %s %s\r\n", __DATE__, __TIME__);

    bsp_io_init();        app_stage("gpio/led/key/buzzer");
    bsp_motor_init();     app_stage("motor + TIM7 10kHz");
    bsp_encoder_init();   app_stage("encoder");
    bsp_adc_init();       app_stage("adc + dma");
    bsp_i2c_init();       app_stage("i2c bus check");   /* 必须早于 ui_init：OLED 挂在 I2C2 */
    ui_init();            app_stage("oled + i2c scan");

    chassis_init();       app_stage("chassis");
    arm_init();           app_stage("arm(PCA9685)");
    if (bsp_nrf_init()) { bsp_dbg_printf("[init] nRF24L01+ OK (ch=%u, 250kbps)\r\n", (unsigned)CFG_NRF_CHANNEL); }
    else                { bsp_dbg_printf("[init] nRF24L01+ NOT FOUND (check U10/SPI2)\r\n"); }
    comm_init();          app_stage("comm(nRF/UART)");
    safety_init();

#if CFG_SELFTEST
    /* 台架映射测试：A/B/C/D 依次 正转 3 秒 -> 停 1 秒 -> 反转 3 秒，循环。
       OLED 显示当前电机与方向，用眼睛看是哪个轮子动，从而确认
       「固件里的 A/B/C/D」与「驱动板通道」是否一一对应。 */
    app_stage("selftest motor map");
    {
        static const char nm[4] = { 'A', 'B', 'C', 'D' };
        for (;;) {
            for (uint8_t m = 0u; m < 4u; m++) {
                for (uint8_t dir = 0u; dir < 2u; dir++) {
                    int16_t d = dir ? -300 : 300;
                    char b[18];
                    int32_t c0;

                    bsp_encoder_update();
                    c0 = bsp_encoder_total((motor_id_t)m);

                    bsp_oled_clear();
                    bsp_oled_text(0, 0, "MOTOR MAP TEST");
                    (void)snprintf(b, sizeof(b), "MOTOR %c", nm[m]);
                    bsp_oled_text(1, 0, b);
                    bsp_oled_text(2, 0, dir ? "REV 30%" : "FWD 30%");
                    bsp_oled_present();

                    bsp_motor_set((motor_id_t)m, d);
                    for (uint16_t k = 0; k < 300u; k++) {   /* 3 s */
                        bsp_encoder_update();
                        bsp_wdi_feed();
                        bsp_delay_ms(10);
                    }
                    bsp_motor_set((motor_id_t)m, 0);
                    bsp_encoder_update();
                    g_st[m][dir ? 1 : 0] = bsp_encoder_total((motor_id_t)m) - c0;
                    (void)snprintf(b, sizeof(b), "enc %ld", (long)g_st[m][dir ? 1 : 0]);
                    bsp_oled_text(3, 0, b);
                    bsp_oled_present();
                    for (uint16_t k = 0; k < 100u; k++) { bsp_wdi_feed(); bsp_delay_ms(10); }
                }
            }
        }
    }
#endif        app_stage("safety");

    /* ui / arm 两个任务 CubeMX 里没配，这里手动建（栈单位：字，1 字 = 4 字节） */
    if (xTaskCreate((TaskFunction_t)app_task_ui, "ui", 256, NULL, 3, NULL) != pdPASS) {
        bsp_dbg_printf("[BOOT] CREATE ui TASK FAILED\r\n");
    }
    if (xTaskCreate((TaskFunction_t)app_task_arm, "arm", 384, NULL, 2, NULL) != pdPASS) {
        bsp_dbg_printf("[BOOT] CREATE arm TASK FAILED\r\n");
    }

    bsp_dbg_printf("[BOOT] init done, heap=%u B\r\n", (unsigned)xPortGetFreeHeapSize());
    bsp_dbg_printf("[BOOT] KEY1=reset KEY2=estop KEY3=center\r\n");
}
