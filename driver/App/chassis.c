/* 差速底盘：4 轮独立转速环 + 加速度斜坡 + IMU 航向修正
 *
 * 控制链： 上位机/遥控 (vx, ω)
 *        → 斜坡限幅（加速度约束，避免瞬间电流冲击）
 *        → 差速分配（左 = vx - ω·W/2，右 = vx + ω·W/2）
 *        → 线速度转轮速 rpm
 *        → 每轮独立 PI（4 路编码器反馈）
 *        → 死区补偿 / 主动刹车
 *        → bsp_motor_set()
 *
 * 说明：左右各两轮目标值相同，但每轮有独立 PI，因此左右两侧轮胎直径差异、
 *       摩擦差异会被各自吸收，不会互相拖拽。
 */
#include <math.h>
#include <string.h>
#include "chassis.h"
#include "bsp.h"

typedef struct { float integ; int out; } pi_t;

static cmd_vel_t g_cmd;         /* 原始指令（已限幅） */
static imu_state_t g_imu;
static pi_t   g_pi[MOT_MAX];    /* 每个电机一个速度环 */
static float  g_rpm_f[MOT_MAX]; /* 滤波后的实测转速 */
static float  g_rpm_set[MOT_MAX];

/* 调试用峰值（事后用 SWD 读，不必卡在推杆瞬间） */
volatile float   g_peak_rpm_set;
volatile float   g_peak_rpm;
volatile int16_t g_peak_duty;
volatile float   g_peak_vx;
static float  g_vx_sp;          /* 斜坡后的设定值 */
static float  g_w_sp;
static uint8_t  g_test_mode;    /* 1 = 开环直通（台架测试） */
static uint32_t g_test_ms;      /* 最近一次测试指令时刻 */

/* 布置表：点 i 的线速度 = vx + ω·s_k[i]
 *   模型 1（单侧双轮）：A 在前、B 在后，靠正反转自转
 *   模型 2（左右双轮）：左侧 -W/2、右侧 +W/2
 * s_active[i]=0 表示该电机物理上不存在（掩码外），全程不输出。 */
static float   s_k[MOT_MAX];
static uint8_t s_active[MOT_MAX];

static void build_layout(void)
{
#if (CFG_DRIVE_MODEL == 1)
    const float half = CFG_WHEEL_SPACING * 0.5f;
    s_k[MOT_A] = +half * CFG_YAW_SIGN;   /* A 前 */
    s_k[MOT_B] = -half * CFG_YAW_SIGN;   /* B 后 */
    s_k[MOT_C] = 0.0f;
    s_k[MOT_D] = 0.0f;
#else
    const float half = CFG_TRACK_W * 0.5f * CFG_YAW_SIGN;
    s_k[MOT_A] = -half;      /* 左前（A/B 同侧） */
    s_k[MOT_B] = -half;      /* 左后 */
    s_k[MOT_C] = +half;      /* 右前（C/D 同侧） */
    s_k[MOT_D] = +half;      /* 右后 */
#endif
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        s_active[i] = (uint8_t)((CFG_MOTOR_MASK >> i) & 1u);
        if (!s_active[i]) s_k[i] = 0.0f;
    }
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* 一阶斜坡：每周期最多变化 step */
static float slew(float cur, float target, float step)
{
    float d = target - cur;
    if (d >  step) return cur + step;
    if (d < -step) return cur - step;
    return target;
}

static void pi_init(pi_t *p) { p->integ = 0.0f; p->out = 0; }

static int pi_step(pi_t *p, float target, float actual)
{
    const float dt = 1.0f / (float)CFG_CTRL_HZ;
    float e = target - actual;

    p->integ += e * dt;
    p->integ = clampf(p->integ, -CFG_PI_ILIM, CFG_PI_ILIM);

    float u = CFG_PI_KP * e + CFG_PI_KI * p->integ;
#if CFG_FF_ENABLE
    u += CFG_FF_GAIN * target;      /* 前馈：标定 CFG_RPM_MAX 后开启，减小跟随误差 */
#endif
    if (u >  1.0f) { u =  1.0f; p->integ -= e * dt; }   /* 饱和回退，抗积分饱和 */
    if (u < -1.0f) { u = -1.0f; p->integ -= e * dt; }

    p->out = (int)(u * (float)CFG_PWM_PERMILLE);
    return p->out;
}

void chassis_init(void)
{
    memset(&g_cmd, 0, sizeof(g_cmd));
    memset(&g_imu, 0, sizeof(g_imu));
    build_layout();
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        pi_init(&g_pi[i]);
        g_rpm_f[i] = 0.0f;
        g_rpm_set[i] = 0.0f;
    }
    g_vx_sp = 0.0f;
    g_w_sp  = 0.0f;
    g_test_mode = 0;
    bsp_motor_set_all(0, 0, 0, 0);
}

void chassis_set_cmd(float vx, float w)
{
    g_cmd.vx = clampf(vx, -CFG_VX_MAX, CFG_VX_MAX);
    g_cmd.w  = clampf(w,  -CFG_W_MAX,  CFG_W_MAX);
    g_test_mode = 0;                  /* 收到正常指令就退出测试模式 */
}

/* 台架测试：绕过速度环，直接给 4 个电机的占空比（-1000..1000）
 * 用途：验证接线/方向/编码器极性。给一次即生效，直到调用 chassis_set_cmd() 或 chassis_brake()。*/
void chassis_test_raw(int16_t a, int16_t b, int16_t c, int16_t d)
{
    g_test_mode = 1;
    g_test_ms   = bsp_time_ms();
    g_vx_sp = 0.0f;
    g_w_sp  = 0.0f;
    bsp_motor_set(MOT_A, a);
    bsp_motor_set(MOT_B, b);
    bsp_motor_set(MOT_C, c);
    bsp_motor_set(MOT_D, d);
}

uint8_t chassis_is_test(void) { return g_test_mode; }

void chassis_brake(void)
{
    g_cmd.vx = 0.0f; g_cmd.w = 0.0f;
    g_vx_sp = 0.0f;  g_w_sp = 0.0f;
    g_test_mode = 0;
    for (uint8_t i = 0; i < MOT_MAX; i++) pi_init(&g_pi[i]);
    bsp_motor_set_all(0, 0, 0, 0);
}

void chassis_set_imu(const imu_state_t *imu) { g_imu = *imu; }
void chassis_get_imu(imu_state_t *out) { *out = g_imu; }
int16_t chassis_get_rpm(uint8_t idx) { return (int16_t)(g_rpm_f[idx & 3] + ((g_rpm_f[idx & 3] >= 0.0f) ? 0.5f : -0.5f)); }
int16_t chassis_get_current_ma(uint8_t idx) { return bsp_adc_current_ma(idx); }
float chassis_get_vx(void) { return g_vx_sp; }
float chassis_get_w(void)  { return g_w_sp; }

void chassis_update(void)
{
    /* 0) 测试模式：不跑控制环；超时无新指令则自动停车（防止串口掉线后电机一直转） */
    if (g_test_mode) {
        if ((uint32_t)(bsp_time_ms() - g_test_ms) > CFG_TEST_TIMEOUT_MS) {
            g_test_mode = 0;
            bsp_motor_set_all(0, 0, 0, 0);
        }
        for (uint8_t i = 0; i < MOT_MAX; i++) {
            g_rpm_f[i] = bsp_encoder_rps((motor_id_t)i) * 60.0f / (2.0f * 3.14159265f) * CFG_SLIP;
        }
        return;
    }

    const float dt = 1.0f / (float)CFG_CTRL_HZ;

    /* 1) 斜坡：线速度 / 角速度分别限幅 */
    g_vx_sp = slew(g_vx_sp, g_cmd.vx, CFG_ACC_LIMIT * dt);
    g_w_sp  = slew(g_w_sp,  g_cmd.w,  CFG_WACC_LIMIT * dt);

    /* 2) IMU 航向修正：实测 ω 与指令不符时微调 ω（只在有转向指令时生效） */
    float w_use = g_w_sp;
    if (g_imu.ok && fabsf(g_w_sp) > 0.05f) {
        float werr = g_w_sp - (g_imu.yaw_rate_dps * 0.017453293f);
        w_use += clampf(werr * 0.10f, -0.15f, 0.15f);
    }

    /* 3) 线速度分配：v_i = vx + ω·K_i（模型 1/2 通用，K_i 见 build_layout） */
    const float k = 60.0f / (2.0f * 3.14159265f * CFG_WHEEL_R);
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        g_rpm_set[i] = s_active[i] ? (g_vx_sp + w_use * s_k[i]) * k : 0.0f;
    }

    /* 4) 实测转速 + 一阶低通（编码器每 2ms 的增量抖动很大） */
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        if (!s_active[i]) { g_rpm_f[i] = 0.0f; continue; }
        float raw = bsp_encoder_rps((motor_id_t)i) * 60.0f / (2.0f * 3.14159265f) * CFG_SLIP;
        g_rpm_f[i] += CFG_RPM_LP * (raw - g_rpm_f[i]);
    }

    /* 5) 每轮独立速度环 + 死区补偿（未启用的电机直接输出 0） */
    int u[MOT_MAX];
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        if (!s_active[i]) { pi_init(&g_pi[i]); u[i] = 0; continue; }
        if (g_rpm_set[i] == 0.0f) {   /* no target: clear integrator and output 0 (no-encoder safe) */
            pi_init(&g_pi[i]);
            u[i] = 0;
            continue;
        }
        u[i] = pi_step(&g_pi[i], g_rpm_set[i], g_rpm_f[i]);

        if (g_rpm_set[i] != 0.0f && u[i] > -CFG_DEADZONE && u[i] < CFG_DEADZONE) {
            u[i] = (g_rpm_set[i] > 0.0f) ? CFG_DEADZONE : -CFG_DEADZONE;
        }
    }

    /* 6b) 峰值统计（调试） */
    for (uint8_t i = 0; i < MOT_MAX; i++) {
        float ar = (g_rpm_set[i] < 0.0f) ? -g_rpm_set[i] : g_rpm_set[i];
        float am = (g_rpm_f[i]   < 0.0f) ? -g_rpm_f[i]   : g_rpm_f[i];
        int16_t ad = (int16_t)((u[i] < 0) ? -u[i] : u[i]);
        if (ar > g_peak_rpm_set) g_peak_rpm_set = ar;
        if (am > g_peak_rpm)     g_peak_rpm = am;
        if (ad > g_peak_duty)    g_peak_duty = ad;
    }
    {
        float av = (g_vx_sp < 0.0f) ? -g_vx_sp : g_vx_sp;
        if (av > g_peak_vx) g_peak_vx = av;
    }

    /* 7) 输出（可选主动刹车：目标为 0 且还在转时，两半桥同高做短路制动） */
    for (uint8_t i = 0; i < MOT_MAX; i++) {
#if (CFG_BRAKE_ACTIVE > 0)
        if (g_rpm_set[i] == 0.0f && fabsf(g_rpm_f[i]) > 5.0f) {
            bsp_motor_brake((motor_id_t)i);
            continue;
        }
#endif
        bsp_motor_set((motor_id_t)i, (int16_t)u[i]);
    }
}
