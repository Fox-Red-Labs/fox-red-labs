/* The MSPM33C321A (Cortex-M33, 160 MHz, FPU, TrustZone) side of the STM32 HAL layer: what stm32_hal_mspm0.h needs from the chip.
   Included by stm32_hal_mspm0.h when __MSPM33C321A__ is defined (build_mspm33.sh). Names checked against MSPM33 SDK 1.04.00.00. */
#ifndef STM32_HAL_MSPM33_H
#define STM32_HAL_MSPM33_H
#include <ti/driverlib/m33/dl_core.h>
#define FR_HAL_MSPM33 1
/* the MSPM33 DriverLib names its low-power policies STOP, STANDBY0, STANDBY1 and SHUTDOWN: ST's STOP0 and STOP1 map to STOP, STOP2 to STANDBY0 */
#define DL_SYSCTL_setPowerPolicySTOP0() DL_SYSCTL_setPowerPolicySTOP()
#define DL_SYSCTL_setPowerPolicySTOP1() DL_SYSCTL_setPowerPolicySTOP()
#define DL_SYSCTL_setPowerPolicySTOP2() DL_SYSCTL_setPowerPolicySTANDBY0()
#endif
