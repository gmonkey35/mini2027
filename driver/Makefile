# STM32F407VET6 + FreeRTOS + HAL —— GCC(arm-none-eabi) 构建
# 用法：make          （生成 build/MAIJIA_F407.elf .hex .bin）
#       make clean
#       make flash    （OpenOCD + ST-Link，烧写并复位）

PROJ      = MAIJIA_F407
BUILD     = build

# ---- 工具链（EIDE 自带的那套） ----
GCC_ROOT  ?= C:/Users/LeMalin/.eide/tools/gcc_arm
# make.exe 所在目录里有 rm/mkdir，但不会自动进 PATH，这里直接给绝对路径
MSYS_BIN  ?= C:/Users/LeMalin/.eide/bin/builder/msys/bin
RM        := $(MSYS_BIN)/rm -rf
MKDIR     := $(MSYS_BIN)/mkdir -p
PREFIX    ?= $(GCC_ROOT)/bin/arm-none-eabi-
CC        := $(PREFIX)gcc
AS        := $(PREFIX)gcc -x assembler-with-cpp
OBJCOPY   := $(PREFIX)objcopy
SIZE      := $(PREFIX)size

# ---- 编译选项 ----
CPU     = -mcpu=cortex-m4
FPU     = -mfpu=fpv4-sp-d16
FLOAT   = -mfloat-abi=hard        # FreeRTOS CM4F 端口要求硬件浮点
MCU     = $(CPU) -mthumb $(FPU) $(FLOAT)

C_DEFS  = -DUSE_HAL_DRIVER -DSTM32F407xx

C_INCLUDES = \
  -ICore/Inc \
  -IApp \
  -IBsp \
  -IConfig \
  -IDrivers/STM32F4xx_HAL_Driver/Inc \
  -IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy \
  -IDrivers/CMSIS/Device/ST/STM32F4xx/Include \
  -IDrivers/CMSIS/Include \
  -IMiddlewares/Third_Party/FreeRTOS/Source/include \
  -IMiddlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F \
  -IMiddlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS

CFLAGS  = $(MCU) $(C_DEFS) $(C_INCLUDES) -O2 -g -Wall -fdata-sections -ffunction-sections
CFLAGS += -std=gnu11

LDSCRIPT = GCC/STM32F407VETx_FLASH.ld
LDFLAGS  = $(MCU) -specs=nano.specs -T$(LDSCRIPT) -Wl,-Map=$(BUILD)/$(PROJ).map,--cref
LDFLAGS += -Wl,--gc-sections -Wl,--print-memory-usage
LDLIBS   = -lc -lm -lnosys

# ---- 源文件 ----
C_SOURCES  = $(wildcard Core/Src/*.c)
C_SOURCES += $(wildcard App/*.c)
C_SOURCES += $(wildcard Bsp/*.c)
C_SOURCES += $(filter-out %_template.c,$(wildcard Drivers/STM32F4xx_HAL_Driver/Src/*.c))
C_SOURCES += Middlewares/Third_Party/FreeRTOS/Source/croutine.c \
             Middlewares/Third_Party/FreeRTOS/Source/event_groups.c \
             Middlewares/Third_Party/FreeRTOS/Source/list.c \
             Middlewares/Third_Party/FreeRTOS/Source/queue.c \
             Middlewares/Third_Party/FreeRTOS/Source/stream_buffer.c \
             Middlewares/Third_Party/FreeRTOS/Source/tasks.c \
             Middlewares/Third_Party/FreeRTOS/Source/timers.c \
             Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS/cmsis_os.c \
             Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F/port.c \
             Middlewares/Third_Party/FreeRTOS/Source/portable/MemMang/heap_4.c

ASM_SOURCES = GCC/startup_stm32f407xx.s

OBJECTS  = $(addprefix $(BUILD)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
OBJECTS += $(addprefix $(BUILD)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

all: $(BUILD)/$(PROJ).elf $(BUILD)/$(PROJ).hex $(BUILD)/$(PROJ).bin

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	@echo "  CC   $<"
	@$(CC) -c $(CFLAGS) -MMD -MP -MF"$(@:%.o=%.d)" -o $@ $<

$(BUILD)/%.o: %.s Makefile | $(BUILD)
	@echo "  AS   $<"
	@$(AS) -c $(MCU) -o $@ $<

$(BUILD)/$(PROJ).elf: $(OBJECTS) Makefile $(LDSCRIPT)
	@echo "  LD   $@"
	@$(CC) $(OBJECTS) $(LDFLAGS) $(LDLIBS) -o $@
	@$(SIZE) $@

$(BUILD)/%.hex: $(BUILD)/%.elf
	@$(OBJCOPY) -O ihex $< $@

$(BUILD)/%.bin: $(BUILD)/%.elf
	@$(OBJCOPY) -O binary -S $< $@

$(BUILD):
	@$(MKDIR) $(BUILD)

clean:
	@$(RM) $(BUILD)
	@echo "  CLEAN $(BUILD)"

# ---- 烧录（ST-Link）----
OPENOCD ?= C:/Users/LeMalin/.eide/tools/openocd/bin/openocd.exe
flash: $(BUILD)/$(PROJ).elf
	$(OPENOCD) -f interface/stlink.cfg -f target/stm32f4x.cfg \
	  -c "program $(BUILD)/$(PROJ).elf verify reset exit"

.PHONY: all clean flash
