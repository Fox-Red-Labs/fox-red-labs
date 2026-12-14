/* Wrapper over the TI Arm Clang Cortex-M0+ port's portmacro.h: older ST FreeRTOSConfig.h files (kernel 10.x era) do not define
 * configENABLE_MPU, which the 11.x port insists on. Defines the default for such a file; a file that defines it is not touched.
 * Put this folder before the port's folder on the include path. */
#ifndef FR_PORTMACRO_WRAPPER_H
#define FR_PORTMACRO_WRAPPER_H
#ifndef configENABLE_MPU
#define configENABLE_MPU 0
#endif
#ifndef configENABLE_FPU
#define configENABLE_FPU 0
#endif
#include_next "portmacro.h"
#endif
