# Required platform files for the TI MSPM0G518x HAL port (ChibiOS-Contrib layout: this folder sits under $(CHIBIOS_CONTRIB)).
PLATFORMSRC := $(CHIBIOS)/os/hal/ports/common/ARMCMx/nvic.c \
               $(CHIBIOS_CONTRIB)/os/hal/ports/TI/MSPM0/hal_lld.c \
               $(CHIBIOS_CONTRIB)/os/hal/ports/TI/MSPM0/hal_pal_lld.c \
               $(CHIBIOS_CONTRIB)/os/hal/ports/TI/MSPM0/hal_serial_lld.c \
               $(CHIBIOS_CONTRIB)/os/hal/ports/TI/MSPM0/hal_usb_lld.c

PLATFORMINC := $(CHIBIOS)/os/hal/ports/common/ARMCMx \
               $(CHIBIOS_CONTRIB)/os/hal/ports/TI/MSPM0

ALLCSRC += $(PLATFORMSRC)
ALLINC  += $(PLATFORMINC)
