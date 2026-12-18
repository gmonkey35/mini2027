#include "cli.h"
#include "servo.h"
#include "usart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define CLI_RX_BUF_SIZE 256u
#define CLI_LINE_MAX    96u

static volatile uint8_t  s_rx_head = 0u;
static volatile uint8_t  s_rx_tail = 0u;
static volatile uint8_t  s_rx_buf[CLI_RX_BUF_SIZE];
static uint8_t           s_rx_byte = 0u;

static char     s_line[CLI_LINE_MAX];
static uint16_t s_line_len = 0u;

static uint8_t  s_debug_on = 1u;
static uint32_t s_last_dbg_ms = 0u;
static uint32_t s_rx_bytes = 0u;
static uint32_t s_rx_ovf = 0u;
static uint32_t s_cmds = 0u;

/* ------------------------------------------------------------------------- */
/* transmit helpers (main-loop context only)                                  */
/* ------------------------------------------------------------------------- */
static void tx_str(const char *s)
{
    HAL_UART_Transmit(&huart3, (uint8_t *)s, (uint16_t)strlen(s), 100u);
}

static void tx_printf(const char *fmt, ...)
{
    char buf[192];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0)
    {
        return;
    }
    if (n >= (int)sizeof(buf))
    {
        n = (int)sizeof(buf) - 1;
    }
    HAL_UART_Transmit(&huart3, (uint8_t *)buf, (uint16_t)n, 100u);
}

static uint32_t get_sysclk_hz(void)
{
    return HAL_RCC_GetSysClockFreq();
}

static void print_angle(int32_t x10)
{
    int32_t whole = x10 / 10L;
    int32_t frac = x10 % 10L;
    if (frac < 0L)
    {
        frac = -frac;
    }
    tx_printf("%ld.%ld", (long)whole, (long)frac);
}

/* ------------------------------------------------------------------------- */
/* receive ring buffer (ISR context)                                          */
/* ------------------------------------------------------------------------- */
static void rx_push(uint8_t b)
{
    uint8_t next = (uint8_t)(s_rx_head + 1u);
    if (next != s_rx_tail)
    {
        s_rx_buf[s_rx_head] = b;
        s_rx_head = next;
    }
    else
    {
        s_rx_ovf++;
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART3)
    {
        rx_push(s_rx_byte);
        s_rx_bytes++;
        (void)HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1u);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART3)
    {
        __HAL_UART_CLEAR_OREFLAG(huart);
        (void)HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1u);
    }
}

/* ------------------------------------------------------------------------- */
/* number parsing                                                             */
/* ------------------------------------------------------------------------- */
static int parse_x10(const char *s, int32_t *out)
{
    int32_t v = 0;
    int neg = 0;
    int frac1 = 0, frac2 = 0, frac_digits = 0;

    while (*s == ' ' || *s == '\t') s++;
    if (*s == '+')
    {
        s++;
    }
    else if (*s == '-')
    {
        neg = 1;
        s++;
    }
    if (!isdigit((unsigned char)*s))
    {
        return -1;
    }
    while (isdigit((unsigned char)*s))
    {
        if (v > 100000L)
        {
            return -1;
        }
        v = v * 10L + (int32_t)(*s - '0');
        s++;
    }
    if (*s == '.')
    {
        s++;
        while (isdigit((unsigned char)*s))
        {
            if (frac_digits == 0)
            {
                frac1 = (int)(*s - '0');
            }
            else if (frac_digits == 1)
            {
                frac2 = (int)(*s - '0');
            }
            frac_digits++;
            s++;
        }
    }
    while (*s == ' ' || *s == '\t') s++;
    if (*s != '\0')
    {
        return -1;
    }
    v = v * 10L + (int32_t)(frac1 + ((frac2 >= 5) ? 1 : 0));
    if (neg)
    {
        v = -v;
    }
    *out = v;
    return 0;
}

static int parse_int(const char *s, int32_t *out)
{
    int32_t v = 0;
    int neg = 0;
    int digits = 0;

    while (*s == ' ' || *s == '\t') s++;
    if (*s == '+')
    {
        s++;
    }
    else if (*s == '-')
    {
        neg = 1;
        s++;
    }
    while (isdigit((unsigned char)*s))
    {
        if (v > 1000000L)
        {
            return -1;
        }
        v = v * 10L + (int32_t)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0)
    {
        return -1;
    }
    while (*s == ' ' || *s == '\t') s++;
    if (*s != '\0')
    {
        return -1;
    }
    if (neg)
    {
        v = -v;
    }
    *out = v;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* commands                                                                   */
/* ------------------------------------------------------------------------- */
static void cmd_help(void)
{
    tx_str("Commands:\r\n"
           "  help | ?                 show this help\r\n"
           "  angle <0..180> | a       set servo angle in degrees (e.g. 90 or 45.5)\r\n"
           "  pulse <500..2500> | p    set pulse width in us (1500 = center)\r\n"
           "  center                   set 90 deg / 1500 us\r\n"
           "  sweep [min max speed]    start sweep, default 0 180 60 (deg/s)\r\n"
           "  stop                     stop sweep and hold current position\r\n"
           "  status | s               print servo / UART / encoder status\r\n"
           "  debug on | off           enable or disable 1 Hz debug output\r\n"
           "Note: for a 360-deg servo, pulse 1500 = stop, >1500 / <1500 = direction/speed.\r\n");
}

static void cmd_status(void)
{
    uint32_t f = servo_get_pwm_freq_x100();

    tx_str("[STATUS] angle=");
    print_angle(servo_get_angle_x10());
    tx_printf(" deg pulse=%u us ccr=%lu sweep=%s\r\n",
              (unsigned)servo_get_pulse_us(),
              (unsigned long)servo_get_ccr(),
              (servo_sweep_active() != 0u) ? "on" : "off");
    tx_printf("[STATUS] psc=%lu arr=%lu pwm=%lu.%02lu Hz enc=%ld sysclk=%lu Hz\r\n",
              (unsigned long)servo_get_psc(),
              (unsigned long)servo_get_arr(),
              (unsigned long)(f / 100u), (unsigned long)(f % 100u),
              (long)servo_get_encoder(),
              (unsigned long)get_sysclk_hz());
    tx_printf("[STATUS] uptime=%lu ms rx=%lu ovf=%lu cmds=%lu debug=%s\r\n",
              (unsigned long)HAL_GetTick(),
              (unsigned long)s_rx_bytes,
              (unsigned long)s_rx_ovf,
              (unsigned long)s_cmds,
              (s_debug_on != 0u) ? "on" : "off");
    if (servo_sweep_active() != 0u)
    {
        tx_str("[STATUS] sweep min=");
        print_angle(servo_sweep_min());
        tx_str(" max=");
        print_angle(servo_sweep_max());
        tx_str(" speed=");
        print_angle(servo_sweep_speed());
        tx_str(" deg/s\r\n");
    }
}

static void cmd_debug(const char *arg)
{
    char lower[8];
    size_t i = 0;

    while ((arg[i] != '\0') && (i < (sizeof(lower) - 1u)))
    {
        lower[i] = (char)tolower((unsigned char)arg[i]);
        i++;
    }
    lower[i] = '\0';
    if (strcmp(lower, "on") == 0)
    {
        s_debug_on = 1u;
        tx_str("OK debug=on\r\n");
    }
    else if (strcmp(lower, "off") == 0)
    {
        s_debug_on = 0u;
        tx_str("OK debug=off\r\n");
    }
    else
    {
        tx_str("ERR syntax: debug on|off\r\n");
    }
}

static void exec_line(char *line)
{
    char *p = line;
    char *argv[5];
    int argc = 0;
    int32_t v;

    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0')
    {
        return;
    }
    tx_printf("[CMD] %s\r\n", p);
    s_cmds++;

    while (argc < 5)
    {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0')
        {
            break;
        }
        argv[argc++] = p;
        while ((*p != '\0') && (*p != ' ') && (*p != '\t')) p++;
        if (*p != '\0')
        {
            *p = '\0';
            p++;
        }
    }
    for (char *q = argv[0]; *q != '\0'; q++)
    {
        *q = (char)tolower((unsigned char)*q);
    }

    if ((strcmp(argv[0], "help") == 0) || (strcmp(argv[0], "?") == 0))
    {
        cmd_help();
    }
    else if ((strcmp(argv[0], "angle") == 0) || (strcmp(argv[0], "a") == 0) || (strcmp(argv[0], "set") == 0))
    {
        if (argc != 2)
        {
            tx_str("ERR syntax: angle <0..180>\r\n");
            return;
        }
        if (parse_x10(argv[1], &v) != 0)
        {
            tx_str("ERR format: angle must be a number\r\n");
            return;
        }
        if (servo_set_angle_x10(v) != 0)
        {
            tx_str("ERR range: angle 0..180 deg\r\n");
            return;
        }
        tx_str("OK angle=");
        print_angle(v);
        tx_printf(" deg pulse=%u us ccr=%lu\r\n", (unsigned)servo_get_pulse_us(), (unsigned long)servo_get_ccr());
    }
    else if ((strcmp(argv[0], "pulse") == 0) || (strcmp(argv[0], "p") == 0) || (strcmp(argv[0], "us") == 0))
    {
        if (argc != 2)
        {
            tx_str("ERR syntax: pulse <500..2500>\r\n");
            return;
        }
        if (parse_int(argv[1], &v) != 0)
        {
            tx_str("ERR format: pulse must be an integer us\r\n");
            return;
        }
        if (v < 500 || v > 2500)
        {
            tx_str("ERR range: pulse 500..2500 us\r\n");
            return;
        }
        (void)servo_set_pulse_us((uint16_t)v);
        tx_printf("OK pulse=%u us angle=", (unsigned)servo_get_pulse_us());
        print_angle(servo_get_angle_x10());
        tx_str(" deg\r\n");
    }
    else if (strcmp(argv[0], "center") == 0)
    {
        servo_center();
        tx_printf("OK angle=90.0 deg pulse=%u us\r\n", (unsigned)servo_get_pulse_us());
    }
    else if (strcmp(argv[0], "sweep") == 0)
    {
        int32_t mn = 0L, mx = 1800L, sp = 600L;

        if (argc == 4)
        {
            if ((parse_x10(argv[1], &mn) != 0) || (parse_x10(argv[2], &mx) != 0) || (parse_x10(argv[3], &sp) != 0))
            {
                tx_str("ERR format: sweep [min_deg max_deg speed_deg_s]\r\n");
                return;
            }
            if ((mn < SERVO_ANGLE_MIN_X10) || (mx > SERVO_ANGLE_MAX_X10) || (mn >= mx) || (sp <= 0L))
            {
                tx_str("ERR range: 0<=min<max<=180, speed>0\r\n");
                return;
            }
            if (sp > 1800L)
            {
                tx_str("ERR range: speed <=180 deg/s\r\n");
                return;
            }
            servo_sweep_start(mn, mx, sp);
        }
        else if (argc == 1)
        {
            servo_sweep_start(mn, mx, sp);
        }
        else
        {
            tx_str("ERR syntax: sweep [min_deg max_deg speed_deg_s]\r\n");
            return;
        }
        tx_str("OK sweep min=");
        print_angle(mn);
        tx_str(" max=");
        print_angle(mx);
        tx_str(" speed=");
        print_angle(sp);
        tx_str(" deg/s\r\n");
    }
    else if (strcmp(argv[0], "stop") == 0)
    {
        servo_sweep_stop();
        tx_str("OK stop angle=");
        print_angle(servo_get_angle_x10());
        tx_str(" deg\r\n");
    }
    else if ((strcmp(argv[0], "status") == 0) || (strcmp(argv[0], "s") == 0))
    {
        cmd_status();
    }
    else if (strcmp(argv[0], "debug") == 0)
    {
        if (argc != 2)
        {
            tx_str("ERR syntax: debug on|off\r\n");
            return;
        }
        cmd_debug(argv[1]);
    }
    else
    {
        tx_printf("ERR unknown command '%s' (try 'help')\r\n", argv[0]);
    }
}

/* ------------------------------------------------------------------------- */
/* public API                                                                 */
/* ------------------------------------------------------------------------- */
void cli_init(void)
{
    s_rx_head = 0u;
    s_rx_tail = 0u;
    s_line_len = 0u;
    s_rx_bytes = 0u;
    s_rx_ovf = 0u;
    s_cmds = 0u;
    s_debug_on = 1u;
    s_last_dbg_ms = HAL_GetTick();
    (void)HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1u);
}

void cli_boot_banner(void)
{
    uint32_t f = servo_get_pwm_freq_x100();

    tx_str("\r\n=== STM32F103 Servo CLI ===\r\n");
    tx_printf("SYSCLK=%lu Hz  TIM4: PSC=%lu ARR=%lu  PWM=%lu.%02lu Hz\r\n",
              (unsigned long)get_sysclk_hz(),
              (unsigned long)servo_get_psc(),
              (unsigned long)servo_get_arr(),
              (unsigned long)(f / 100u), (unsigned long)(f % 100u));
    tx_str("Servo: PB8/TIM4_CH3 500-2500us  angle=");
    print_angle(servo_get_angle_x10());
    tx_printf(" deg pulse=%u us\r\n", (unsigned)servo_get_pulse_us());
    tx_str("UART : USART3 PB10(TX) PB11(RX) 115200 8N1\r\n");
    tx_str("Type 'help' for commands.\r\n\r\n");
}

void cli_poll(void)
{
    while (s_rx_tail != s_rx_head)
    {
        uint8_t c = s_rx_buf[s_rx_tail];
        s_rx_tail = (uint8_t)(s_rx_tail + 1u);

        if ((c == '\r') || (c == '\n'))
        {
            if (s_line_len > 0u)
            {
                s_line[s_line_len] = '\0';
                exec_line(s_line);
                s_line_len = 0u;
            }
        }
        else if ((c == 0x08u) || (c == 0x7Fu))
        {
            if (s_line_len > 0u)
            {
                s_line_len--;
            }
        }
        else if ((c >= 0x20u) && (c <= 0x7Eu))
        {
            if (s_line_len < (CLI_LINE_MAX - 1u))
            {
                s_line[s_line_len++] = (char)c;
            }
            else
            {
                s_line_len = 0u;
                tx_str("ERR line too long\r\n");
            }
        }
    }

    servo_tick();

    if (s_debug_on != 0u)
    {
        uint32_t now = HAL_GetTick();
        if ((uint32_t)(now - s_last_dbg_ms) >= 1000u)
        {
            uint32_t f = servo_get_pwm_freq_x100();
            s_last_dbg_ms = now;
            tx_printf("[DBG] t=%lu ms ang=", (unsigned long)now);
            print_angle(servo_get_angle_x10());
            tx_printf(" deg pulse=%u us ccr=%lu freq=%lu.%02lu Hz sw=%s enc=%ld rx=%lu\r\n",
                      (unsigned)servo_get_pulse_us(),
                      (unsigned long)servo_get_ccr(),
                      (unsigned long)(f / 100u), (unsigned long)(f % 100u),
                      (servo_sweep_active() != 0u) ? "on" : "off",
                      (long)servo_get_encoder(),
                      (unsigned long)s_rx_bytes);
        }
    }
}
