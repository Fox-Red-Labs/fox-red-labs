# Additional MSPM0 build rules

# Setup the toolchain
CROSS_PREFIX=arm-none-eabi-

dirs-y += src/mspm0 src/generic

MCU := $(shell echo $(CONFIG_MCU))
MCU_UPPER := $(shell echo $(CONFIG_MCU) | tr a-z A-Z)

CFLAGS-$(CONFIG_MACH_MSPM0G3507) += -mcpu=cortex-m0plus -D__MSPM0G3507__
CFLAGS += $(CFLAGS-y) -mthumb -Ilib/cmsis-core -Ilib/mspm0/include

CFLAGS_klipper.elf += -nostdlib -lgcc -lc_nano
CFLAGS_klipper.elf += -T $(OUT)src/generic/armcm_link.ld
$(OUT)klipper.elf: $(OUT)src/generic/armcm_link.ld

# Add source files
src-y += mspm0/main.c mspm0/gpio.c mspm0/timer.c generic/timer_irq.c
src-y += generic/crc16_ccitt.c
src-y += generic/armcm_boot.c generic/armcm_irq.c generic/armcm_reset.c
src-$(CONFIG_SERIAL) += mspm0/serial.c generic/serial_irq.c

# Binary output file rules
target-y += $(OUT)klipper.bin

$(OUT)klipper.bin: $(OUT)klipper.elf
	@echo "  Creating bin file $@"
	$(Q)$(OBJCOPY) -O binary $< $@
