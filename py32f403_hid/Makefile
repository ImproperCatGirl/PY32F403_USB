TARGET = py32f403_hid
BUILD_DIR = build
export CCACHE_DISABLE = 1

TINYUSB_DIR = ../tinyusb_musb_fork/tinyusb
FIRMWARE_DIR = ../PY32F4xx_Firmware
HAL_DIR = $(FIRMWARE_DIR)/Drivers/PY32F403_HAL_Driver
CMSIS_DIR = $(FIRMWARE_DIR)/Drivers/CMSIS
DEVICE_DIR = $(CMSIS_DIR)/Device/PUYA/PY32F403
TEMPLATE_DIR = $(FIRMWARE_DIR)/Templates/PY32F403xx_Templates
EXAMPLE_DIR = $(TINYUSB_DIR)/examples/device/hid_composite/src

PREFIX ?= arm-none-eabi-
CC = $(PREFIX)gcc
AS = $(PREFIX)gcc -x assembler-with-cpp
CP = $(PREFIX)objcopy
SZ = $(PREFIX)size

CPU = -mcpu=cortex-m4
FPU = -mfpu=fpv4-sp-d16
FLOAT_ABI = -mfloat-abi=hard
MCU = $(CPU) -mthumb $(FPU) $(FLOAT_ABI)

OPT ?= -O0
DEBUG ?= 1

C_DEFS = \
  -DUSE_HAL_DRIVER \
  -DPY32F403xD \
  -DCFG_TUSB_MCU=OPT_MCU_PY32F0

C_INCLUDES = \
  -IInc \
  -IInc/bsp \
  -I$(TINYUSB_DIR)/src \
  -I$(TINYUSB_DIR)/src/portable/mentor/musb \
  -I$(TEMPLATE_DIR)/Inc \
  -I$(HAL_DIR)/Inc \
  -I$(DEVICE_DIR)/Include \
  -I$(CMSIS_DIR)/Include

C_SOURCES = \
  Src/app.c \
  Src/usb_descriptors.c \
  $(TINYUSB_DIR)/src/tusb.c \
  $(TINYUSB_DIR)/src/common/tusb_fifo.c \
  $(TINYUSB_DIR)/src/device/usbd.c \
  $(TINYUSB_DIR)/src/class/cdc/cdc_device.c \
  $(TINYUSB_DIR)/src/class/hid/hid_device.c \
  $(TINYUSB_DIR)/src/portable/mentor/musb/dcd_musb.c \
  $(TEMPLATE_DIR)/Src/system_py32f403.c \
  $(HAL_DIR)/Src/py32f403_hal.c \
  $(HAL_DIR)/Src/py32f403_hal_cortex.c \
  $(HAL_DIR)/Src/py32f403_hal_flash.c \
  $(HAL_DIR)/Src/py32f403_hal_gpio.c \
  $(HAL_DIR)/Src/py32f403_hal_pwr.c \
  $(HAL_DIR)/Src/py32f403_hal_rcc.c \
  $(HAL_DIR)/Src/py32f403_hal_rcc_ex.c \
  $(HAL_DIR)/Src/py32f403_hal_uart.c

ASM_SOURCES = \
  $(TEMPLATE_DIR)/EIDE/startup_py32f403xx.s

ASFLAGS = $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections
CFLAGS = $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections
CFLAGS += -Wno-unused-parameter -Wno-cast-align -MMD -MP -MF"$(@:%.o=%.d)"

ifeq ($(DEBUG),1)
CFLAGS += -g -gdwarf-2
ASFLAGS += -g -gdwarf-2
endif

LDSCRIPT = $(TEMPLATE_DIR)/EIDE/py32f403xd.ld
LIBS = -lc -lm -lnosys
LDFLAGS = $(MCU) -specs=nano.specs -T$(LDSCRIPT) $(LIBS)
LDFLAGS += -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections

OBJECTS = $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin

$(BUILD_DIR)/%.o: %.c Makefile | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) $< -o $@

$(BUILD_DIR)/%.o: %.s Makefile | $(BUILD_DIR)
	$(AS) -c $(ASFLAGS) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) Makefile
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	$(SZ) $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(CP) -O ihex $< $@

$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(CP) -O binary -S $< $@

$(BUILD_DIR):
	mkdir $@

clean:
	$(RM) -r $(BUILD_DIR)

-include $(wildcard $(BUILD_DIR)/*.d)
