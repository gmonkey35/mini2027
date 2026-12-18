# ---------------------------------------------------------------------------
# duoji 舵机固件 Makefile （STM32F103C8T6, 64KB Flash / 20KB RAM, cortex-m3）
#
#   make           构建 -> build/MAIJIA_DUOJI.elf/.hex/.bin
#   make -j4       并行构建
#   make clean     删除 build/
#   make flash     OpenOCD + ST-Link 烧录
# ---------------------------------------------------------------------------
MSYS_BIN   ?= C:/Users/LeMalin/.eide/bin/builder/msys/bin
RM         := $(MSYS_BIN)/rm -rf
MKDIR      := $(MSYS_BIN)/mkdir -p

GCC_ROOT   ?= C:/Users/LeMalin/.eide/tools/gcc_arm
CC         := $(GCC_ROOT)/bin/arm-none-eabi-gcc.exe
OBJCOPY    := $(GCC_ROOT)/bin/arm-none-eabi-objcopy.exe
SIZE       := $(GCC_ROOT)/bin/arm-none-eabi-size.exe
OPENOCD    ?= C:/Users/LeMalin/.eide/tools/openocd/bin/openocd.exe

TARGET     := MAIJIA_DUOJI
BUILD      := build

MCU        := -mcpu=cortex-m3 -mthumb
DEFS       := -DUSE_HAL_DRIVER -DSTM32F103xB
OPT        := -O2 -g
WARN       := -Wall -fdata-sections -ffunction-sections

INCLUDES   := -ICore/Inc \
              -IDrivers/STM32F1xx_HAL_Driver/Inc \
              -IDrivers/STM32F1xx_HAL_Driver/Inc/Legacy \
              -IDrivers/CMSIS/Device/ST/STM32F1xx/Include \
              -IDrivers/CMSIS/Include

CFLAGS     := $(MCU) $(DEFS) $(INCLUDES) $(OPT) $(WARN) -std=gnu11 -MMD -MP

LDSCRIPT   := STM32F103C8.ld
LDFLAGS    := $(MCU) -specs=nano.specs -specs=nosys.specs -T$(LDSCRIPT) \
              -Wl,-Map=$(BUILD)/$(TARGET).map,--cref -Wl,--gc-sections -Wl,--print-memory-usage
LDLIBS     := -lc -lm -lnosys

CORE_SRC   := Core/Src/main.c Core/Src/gpio.c Core/Src/tim.c Core/Src/usart.c \
              Core/Src/servo.c Core/Src/cli.c \
              Core/Src/stm32f1xx_it.c Core/Src/stm32f1xx_hal_msp.c \
              Core/Src/system_stm32f1xx.c

HAL_SRC    := Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_cortex.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc_ex.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio_ex.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_dma.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim_ex.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_uart.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash_ex.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_pwr.c \
              Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_exti.c

ASM_SRC    := Drivers/CMSIS/Device/ST/STM32F1xx/Source/Templates/gcc/startup_stm32f103xb.s

C_SRC      := $(CORE_SRC) $(HAL_SRC)
OBJS       := $(addprefix $(BUILD)/,$(notdir $(C_SRC:.c=.o)))
vpath %.c $(sort $(dir $(C_SRC)))
OBJS       += $(BUILD)/startup_stm32f103xb.o

.PHONY: all clean flash size

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).bin size

$(BUILD):
	@$(MKDIR) $(BUILD)

$(BUILD)/%.o: %.c | $(BUILD)
	@echo "  CC  $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/startup_stm32f103xb.o: $(ASM_SRC) | $(BUILD)
	@echo "  AS  $<"
	@$(CC) $(MCU) $(DEFS) $(INCLUDES) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	@echo "  LD  $@"
	@$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@

$(BUILD)/%.hex: $(BUILD)/%.elf
	@$(OBJCOPY) -O ihex $< $@

$(BUILD)/%.bin: $(BUILD)/%.elf
	@$(OBJCOPY) -O binary $< $@

size: $(BUILD)/$(TARGET).elf
	@$(SIZE) --format=berkeley $<

flash: $(BUILD)/$(TARGET).elf
	@$(OPENOCD) -f interface/stlink.cfg -f target/stm32f1x.cfg \
	  -c "program $(BUILD)/$(TARGET).elf verify reset exit"

clean:
	@echo "  CLEAN $(BUILD)"
	@$(RM) $(BUILD)

-include $(wildcard $(BUILD)/*.d)
