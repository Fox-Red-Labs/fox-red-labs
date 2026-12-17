# Start-up files for the TI MSPM0G518x (Cortex-M0+) with ChibiOS's own crt0 and a vector table that carries the SDK's handler names.
# Needs the MSPM0 SDK for its device header: set MSPM0_SDK.
# MSPM0_SDK comes from the environment (build.sh requires it; SDK 2.11.00.07 was used).

STARTUPSRC = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/crt1.c

STARTUPASM = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/crt0_v6m.S \
             $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/mspm0g518x_vectors.S

STARTUPINC = $(CHIBIOS)/os/common/portability/GCC \
             $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC \
             $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/devices/MSPM0G518X \
             $(MSPM0_SDK)/source \
             $(MSPM0_SDK)/source/third_party/CMSIS/Core/Include

STARTUPLD         = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/ld
STARTUPLD_CONTRIB = $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/ld

OPT_DEFS += -D__MSPM0G5187__ -D__USE_SYSCONFIG__

ALLXASMSRC += $(STARTUPASM)
ALLCSRC    += $(STARTUPSRC)
ALLINC     += $(STARTUPINC)
