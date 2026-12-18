# 遥控器固件（mj2027/remote）

STM32F103C8T6 · 3 摇杆 + 2 夹爪键 + nRF24L01+ · 50Hz 发速度帧给主控

## 目录

| 目录 | 作用 | 谁生成 |
|---|---|---|
| `Src/` `Inc/` | `main.c`、中断、MSP、时钟、SPI2/USART1 初始化 | **CubeMX 生成**，不要手改（除 USER CODE 段） |
| `Drivers/` | ST HAL + CMSIS | CubeMX / 手工补齐 |
| `App/` | 应用层：摇杆→速度→帧 | 手写 |
| `Bsp/` | 驱动层：ADC/SPI/nRF/按键/LED | 手写 |
| `Config/` | `remote_cfg.h` 全部参数 | 手写 |
| `_tools/` | `postgen.py` 生成后补丁 | 手写 |
| `MDK-ARM/` | CubeMX 顺带生成的 Keil 工程，**本工程不用它**，构建走 Makefile | CubeMX |
| `MAIJIA_REMOTE.ioc` | **唯一配置源**，面板里改这里 | — |

> **ADC1 是手写自持的**（`Bsp/bsp_periph.c`）：F1 的 ADC 配置在 `.ioc` 里存不住，CubeMX 每次生成都会把 ADC1/DMA 丢掉，所以 ADC 初始化不放在生成代码里，重新生成也不会坏。

## 构建

```powershell
$env:PATH = "C:\Users\LeMalin\.eide\tools\gcc_arm\bin;" + $env:PATH
& "C:\Users\LeMalin\.eide\bin\builder\msys\bin\make.exe" -j4
```

产物：`build/MAIJIA_REMOTE.elf / .hex / .bin`（当前 FLASH 14.9KB / 64KB，RAM 2.3KB / 20KB）

> 首次构建或换过 CubeMX 布局后，若报 `No rule to make target 'Core/Src/main.c'`，说明 `build/` 里还有旧路径的 `.d` 依赖文件，先 `make clean` 再编。

## 烧录

```powershell
make flash        # OpenOCD + ST-Link
```

## 在 CubeMX 里改配置后

1. 打开 `MAIJIA_REMOTE.ioc` → 改 → **GENERATE CODE**
2. 跑一遍补丁：`python _tools/postgen.py`
   - 它会重新把 `app_remote_init()/poll()` 挂回 `main.c`（生成会覆盖）
3. `make -j4`

## 硬件引脚（12-05 版网表核对）

| 功能 | 引脚 |
|---|---|
| 摇杆1 X/Y | PA0 / PA1 |
| 摇杆2 X/Y | PA4 / PA5 |
| 摇杆3 X/Y | PA2 / PA3 |
| 夹爪键 | PA11 / PA12（低有效，上拉） |
| 心跳灯 | PA8 |
| 调试串口 | PA9 / PA10（115200） |
| nRF CSN/CE/IRQ | PB12 / PB0 / PB9 |
| SPI2 SCK/MISO/MOSI | PB13 / PB14 / PB15（9MHz） |

## 无线参数

| 项 | 值 |
|---|---|
| 信道 | RF_CH = 25（2425MHz，避开 WiFi ch1/ch6） |
| 速率 | 250kbps，0dBm |
| 地址 | `LVEDU`（5 字节 ASCII，必须与主控 `Bsp/bsp_nrf.c` 一模一样） |
| 帧 | `A5 5A | len | type | payload | crc8`，type 0x10=速度、0x13=急停 |

## 操作

- 摇杆1 推杆：线速度（前推前进）
- 摇杆1 左右：角速度（自转）
- 按住夹爪键 **GRIP1**：持续发急停帧（主控立即停车）
- 上电后 LED：500ms 慢闪 = nRF 正常；100ms 快闪 = 没检测到模块
