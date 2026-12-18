/**
  * @file    app_cfg.h
  * @brief   全部可调参数集中处：标定时只改这个文件
  */
#ifndef __APP_CFG_H
#define __APP_CFG_H

/*--------------------------- 调度周期 ---------------------------*/
#define CFG_CTRL_HZ             500u      /* 底盘 + 机械臂控制环 */
#define CFG_CTRL_DT             (1.0f / (float)CFG_CTRL_HZ)
#define CFG_COMM_HZ             100u      /* 通信收发 */
#define CFG_UI_HZ               20u       /* 按键 / LED / 蜂鸣器 */

/*--------------------------- PWM -------------------------------*/
#define CFG_PWM_PERMILLE        1000u     /* 占空比统一 0..1000 */
#define CFG_PWM_TIM1_ARR        8399u     /* TIM1 168MHz/8400 = 20kHz */
#define CFG_PWM_TIM3_ARR        4199u     /* TIM3  84MHz/4200 = 20kHz */
/* 软 PWM：PD2(C 右半桥) / PD4(D 左半桥) 无定时器通道，只能 GPIO 翻转。
 * 取 10kHz × 100 级 = 1% 分辨率（20kHz 只有 50 级 = 2%，低速段太粗；8kHz 以下电机啸叫明显）。*/
#define CFG_SOFTPWM_HZ          10000u    /* TIM7 软PWM/蜂鸣器时基 */
#define CFG_SOFTPWM_ARR         99u       /* 84MHz/(83+1)/(99+1) = 10kHz */
#define CFG_SOFTPWM_STEPS       100u      /* 一个周期的级数，必须等于 ARR+1 */

/*--------------------------- 电机布置 ----------------------------*/
/* 2026-12-09 现场：C、D 的引脚未接定时器（形同置空），只有 A、B 可用，且同在一侧。
 * CFG_MOTOR_MASK 用位掩码标记「物理上装了、能驱动」的电机：
 *      bit0=A(左前)  bit1=B(左后)  bit2=C(右前)  bit3=D(右后)
 * 未在掩码里的电机：EN 保持关闭、不输出 PWM、不参与闭环，遥测转速恒 0。
 *
 * CFG_DRIVE_MODEL 决定「左右怎么分配」：
 *      1 = 单侧双轮：A、B 同侧前后布置，靠 A/B 正反转自转（车身纵轴为前进方向）
 *      2 = 左右双轮：一个左一个右，常规差速（需要把其中一个电机装到另一侧） */
#define CFG_MOTOR_MASK          0x0Fu     /* 12-12 版：A/B/C/D 四台全部正常 */
#define CFG_DRIVE_MODEL         2u        /* 当前：左右差速（四驱） */
/*--------------------------- 无线链路 ---------------------------*/
/* nRF24L01+ 信道：25 = 2425MHz，落在 WiFi ch1(2402-2422) 与 ch6(2427-2447) 之间的缝里。
 * 备选 50(2450MHz)、88(2488MHz)。遥控器固件必须用同一个值。 */
#define CFG_NRF_CHANNEL         88u

#define CFG_WHEEL_SPACING       0.200f    /* m，A/B 前后轮距（模型 1 决定转向半径，实测填） */
#define CFG_YAW_SIGN            (+1.0f)   /* 模型 1 转向符号：打 ω>0 车往右偏就把这改成 -1.0f */

/*--------------------------- 底盘 -------------------------------*/
/* ---- 软件 I2C（主控板 I2C2：PB10=SCL / PB11=SDA，开漏 + 板上 4.7k 上拉）---- */
#define CFG_I2C_TIMEOUT_MS      20u     /* 硬件 I2C 单次传输超时 */
#define CFG_I2C_FAIL_SWITCH     3u      /* 硬件连续失败几次后永久切软件 I2C */

#define CFG_SWI2C_NOP           10u     /* 半位延时的空循环次数：168MHz 下约 400kHz，示波器实测可调 */
#define CFG_SWI2C_TIMEOUT       2000u   /* 等待 SCL 释放的最大轮询次数，防止从机拉死后死锁 */

#define CFG_WHEEL_R             0.040f    /* 轮半径 m */
#define CFG_TRACK_W             0.240f    /* 左右轮中心距 m（模型 2 用） */
#define CFG_ENC_CPR             1024.0f   /* 编码器每转计数（4 倍频后） */
#define CFG_GEAR_RATIO          1.0f      /* 减速比 */
#define CFG_SLIP                1.00f     /* 滑移补偿，实测修正 */
#define CFG_VX_MAX              1.20f     /* m/s */
#define CFG_W_MAX               3.00f     /* rad/s */
#define CFG_ACC_LIMIT           2.50f     /* m/s^2 线加速度限幅 */
#define CFG_WACC_LIMIT          8.00f     /* rad/s^2 角加速度限幅 */
#define CFG_RPM_MAX             320.0f    /* 轮子额定最高转速 rpm（前馈用，实测填） */
#define CFG_RPM_LP              0.60f     /* 转速一阶低通系数 0..1（1=不滤波，抖动大） */
/* 1 = 上电后轮流点动 A/B/C/D 各 1.5s（正反各一次），用于台架验证电机与接线；
   验证完改回 0，否则每次上电都会自己转。 */
#define CFG_SELFTEST            0

#define CFG_BRAKE_ACTIVE        0         /* 1=目标为 0 时主动刹车（两半桥同高），0=自由停车 */
#define CFG_FF_ENABLE           0         /* 1=启用速度前馈（需先标定 CFG_RPM_MAX） */
#define CFG_FF_GAIN             (1000.0f / CFG_RPM_MAX)
#define CFG_TEST_TIMEOUT_MS     1000u     /* 开环测试帧超时：超过这么久没新指令自动停 */

#define CFG_PI_KP               2.20f
#define CFG_PI_KI               0.35f
#define CFG_PI_ILIM             0.60f
#define CFG_DEADZONE            80        /* 电机死区 PWM(‰)，实测填 */

/*--------------------------- 编码器极性 --------------------------*/
/* 单轮吊起来正转（PWM 给 +300‰），实测速度符号不对就把对应极改成 -1 */
#define CFG_ENC_POL_A           ( 1)      /* PA0/PA1   TIM2 */
#define CFG_ENC_POL_B           ( 1)      /* PC6/PC7   TIM8 */
#define CFG_ENC_POL_C           ( 1)      /* PB6/PB7   TIM4 */
#define CFG_ENC_POL_D           ( 1)      /* PE9/PE11  EXTI 软件解码 */

/*--------------------------- 机械臂 -----------------------------*/
#define CFG_ARM_L1              120.0f    /* 大臂 肩轴->肘轴 mm */
#define CFG_ARM_L2              110.0f    /* 小臂 肘轴->腕轴 mm */
#define CFG_ARM_LTIP            60.0f     /* 腕轴->爪尖 mm */
#define CFG_ARM_D               30.0f     /* 回转轴->肩轴 水平偏置 mm */
#define CFG_ARM_REACH           (CFG_ARM_L1 + CFG_ARM_L2 + CFG_ARM_LTIP)
#define CFG_ARM_R_MIN           60.0f
#define CFG_ARM_R_MAX           CFG_ARM_REACH
#define CFG_ARM_Z_MIN           (-80.0f)
#define CFG_ARM_Z_MAX           CFG_ARM_REACH
#define CFG_ARM_YAW_LIMIT       180.0f

#define CFG_ARM_SPEED_R         150.0f    /* mm/s */
#define CFG_ARM_SPEED_Z         100.0f    /* mm/s */
#define CFG_ARM_SPEED_YAW       90.0f     /* deg/s */
#define CFG_ARM_FINE_RATIO      0.25f

/* 腕俯仰「自动保持爪子竖直朝下」的机械零点补偿：
 * 公式 servo_wrist = 360 - servo_shoulder - servo_elbow + CFG_ARM_WRIST_OFF
 * 机械零位不可能正好与你的一致，装机后用「机械臂伸平、爪子竖直」这一姿态实测一次，
 * 把差的角度（度）填到这里即可，正负都行。 */
#define CFG_ARM_WRIST_OFF       0.0f

/*--------------------------- PCA9685 ----------------------------*/
#define CFG_SERVO_COUNT         6u
#define CFG_SERVO_FREQ_HZ       50u
#define CFG_SERVO_MIN_US        500u
#define CFG_SERVO_MAX_US        2500u
#define CFG_SERVO_CENTER_US     1500u

#define CFG_SERVO_CH_YAW        0u
#define CFG_SERVO_CH_SHOULDER   1u
#define CFG_SERVO_CH_ELBOW      2u
#define CFG_SERVO_CH_WRIST      3u
#define CFG_SERVO_CH_GRIP_L     4u
#define CFG_SERVO_CH_GRIP_R     5u

/*--------------------------- I2C 地址 ---------------------------*/
#define CFG_ADDR_MPU6050        0x68u
#define CFG_ADDR_PCA9685        0x40u
#define CFG_ADDR_INA226         0x40u     /* 与 PCA9685 冲突，需改 A0/A1 */

/*--------------------------- 安全 -------------------------------*/
#define CFG_CUR_NOMINAL_A       8.0f      /* 单路过流阈值 A */
#define CFG_CUR_TRIP_MS         200u
#define CFG_LINK_TIMEOUT_MS     3000u
#define CFG_WDI_PERIOD_MS       200u      /* 必须 < TPS3823 的 1.6s */
#define CFG_BAT_LOW_MV          10500     /* 3S 低压阈值 */
#define CFG_BAT_CHECK_EN        0         /* bench: 1 = enable low-battery trip, 0 = ignore (no calibrated divider) */
#define CFG_BAT_SENSE_MIN_RAW_MV 200      /* PA3 原始电压低于此值视为"没接电池"，台架调试不判低压 */

/*--------------------------- 任务栈 -----------------------------*/
#define CFG_STK_CTRL            256u
#define CFG_STK_COMM            384u
#define CFG_STK_UI              256u
#define CFG_STK_ARM             384u


/*--------------------------- OLED (SSD1306 128x64 on I2C2) ---------------*/
#define CFG_OLED_ADDR           0x3Cu     /* typical module address */
#define CFG_OLED_ADDR_ALT       0x3Du     /* some modules use 0x3D */
#define CFG_OLED_REFRESH_HZ     5u        /* repaint rate */
#define CFG_OLED_PAGE_MS        3000u     /* page switch period */
#endif /* __APP_CFG_H */
