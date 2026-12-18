# duoji 舵机串口控制工程

STM32F103C8T6（64KB Flash / 20KB RAM，72MHz），VSCode + EIDE 工作流。

## 硬件接线

| 功能 | 引脚 | 说明 |
|---|---|---|
| 舵机信号 | **PB8** | TIM4_CH3，50Hz PWM，500~2500us |
| 调试串口 TX | **PB10** | USART3_TX，接 USB-TTL 的 RXD |
| 调试串口 RX | **PB11** | USART3_RX，接 USB-TTL 的 TXD |
| 串口参数 | — | 115200 8N1，共地 |
| 供电 | — | 舵机独立 5V（或按舵机规格），与主控共地；ST-Link 只接 SWDIO/SWCLK/GND |

注意：TIM1 编码器占用 PA8/PA9，所以调试串口用 USART3（PB10/PB11），没有用 USART1。

## 串口指令（发送时以 `\r` 或 `\n` 结尾）

| 指令 | 作用 |
|---|---|
| `help` 或 `?` | 打印命令列表 |
| `angle <0..180>`（别名 `a` / `set`） | 设置角度，支持小数如 `angle 45.5` |
| `pulse <500..2500>`（别名 `p` / `us`） | 直接设置脉宽（微秒） |
| `center` | 回中 90°（1500us） |
| `sweep [min max speed]` | 往复扫动，默认 0~180°、60°/s，例如 `sweep 30 150 40` |
| `stop` | 停止扫动（保持当前角度） |
| `status` 或 `s` | 打印当前状态 |
| `debug on|off` | 打开/关闭每秒一次的自动调试输出 |

示例：

```
angle 90
pulse 1500
sweep 30 150 40
stop
status
```

## 上电调试信息

上电后串口会打印：

```
=== STM32F103 Servo CLI ===
SYSCLK=72000000 Hz  TIM4: PSC=71 ARR=19999  PWM=50.00 Hz
Servo: PB8/TIM4_CH3 500-2500us  angle=90.0 deg pulse=1500 us
UART : USART3 PB10(TX) PB11(RX) 115200 8N1
Type 'help' for commands.
```

之后默认每秒一行 `[DBG] ...`（可用 `debug off` 关闭），内容包括角度、脉宽、CCR、TIM4 实际输出频率、编码器读数、串口收发字节数等。

## 构建 / 烧录

已改为 GCC + EIDE：

- VSCode 里如果 EIDE 显示的还是旧配置，执行 `Ctrl+Shift+P → Reload Window` 再构建。
- 命令行：`make -j4`（需 PATH 里有 `C:\Users\LeMalin\.eide\tools\gcc_arm\bin`），产物 `build/MAIJIA_DUOJI.elf/.hex/.bin`。
- 烧录：`make flash`（OpenOCD + ST-Link，target `stm32f1x`）。
- 链接脚本 `STM32F103C8.ld`（64KB Flash @0x08000000 / 20KB RAM @0x20000000）；EIDE 用 ASCII 副本 `C:/Users/LeMalin/.eide/ld/MAIJIA_DUOJI_F103.ld`。

## 改动了哪些文件

- `duoji.ioc`：新增 USART3（PB10/PB11，115200）、NVIC USART3 中断；TIM4 改为 PSC=71/ARR=19999（1us 分辨率，50Hz）。
- `Core/Src/usart.c` + `Core/Inc/usart.h`：USART3 初始化与 `huart3`。
- `Core/Src/servo.c` + `Core/Inc/servo.h`：TIM4_CH3 PWM、角度/脉宽换算、扫动、TIM1 编码器回读。
- `Core/Src/cli.c` + `Core/Inc/cli.h`：中断接收环形缓冲、命令行解析、调试输出。
- `Core/Src/stm32f1xx_hal_msp.c`：USART3 的 MSP（时钟、PB10/PB11 复用、NVIC）。
- `Core/Src/stm32f1xx_it.c` / `.h`：USART3_IRQHandler。
- `Core/Inc/stm32f1xx_hal_conf.h`：打开 `HAL_UART_MODULE_ENABLED`。
- `Core/Src/main.c`：初始化 USART3/servo/CLI，主循环 `cli_poll()`。
- `MDK-ARM/.eide/eide.yml`：工具链改为 GCC、加入新源文件与 HAL UART、补存储区、ASCII 链接脚本。
- `Makefile`、`STM32F103C8.ld`：命令行构建支持。

## 验证记录（2026-12-18）

- 构建：`FLASH 17476 B / 64 KB (26.67%)`，`RAM 2636 B / 20 KB (12.87%)`，`text 17352 data 124 bss 2516`，0 error（仅 newlib `_close/_lseek/_read/_write` 未实现与 RWX 段的正常警告）。
- 烧录：OpenOCD `wrote 17476 bytes`、`verified 17476 bytes`，`reset run` 成功。
- 串口：115200 8N1 下 `help` 返回命令列表，`[DBG]` 每秒输出；`angle 100` 后显示 `ang=100.0 deg pulse=1611 us ccr=1611 freq=50.00 Hz`。
- PWM 寄存器：ST-Link 读回 `TIM4->CR1=1`、`PSC=71`、`ARR=19999`、`CCR3=1611`、`CCMR2=0x68`（PWM1）、`CCER=0x100`（CC3E），PB8 复用正常。
- 舵机物理旋转：**待硬件确认**（用户反馈 SG90 有嗡嗡声但不转；串口/软件/PWM 已排除，需检查 5V 供电电流、180°/360° 版本、机械限位）。
- 详细说明见同目录 `技术文档.md` / `技术文档.docx`。
