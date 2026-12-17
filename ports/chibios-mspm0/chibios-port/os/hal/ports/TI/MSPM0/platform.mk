# Required platform files (the build.sh of the port lists the same files).
PLATFORMSRC := $(CHIBIOS)/os/hal/ports/common/ARMCMx/nvic.c \
               $(CHIBIOS)/os/hal/ports/TI/MSPM0/hal_lld.c \
               $(CHIBIOS)/os/hal/ports/TI/MSPM0/hal_pal_lld.c \
               $(CHIBIOS)/os/hal/ports/TI/MSPM0/hal_serial_lld.c

PLATFORMINC := $(CHIBIOS)/os/hal/ports/common/ARMCMx \
               $(CHIBIOS)/os/hal/ports/TI/MSPM0

ALLCSRC += $(PLATFORMSRC)
ALLINC  += $(PLATFORMINC)
