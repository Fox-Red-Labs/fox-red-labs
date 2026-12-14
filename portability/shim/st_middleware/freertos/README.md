# CMSIS-RTOS (v1 and v2) over TI's FreeRTOS

Terms: [vocab](../../../../docs/vocab.md). **Builds only: no RTOS image has run on a board.** ST's CubeMX projects call `cmsis_os.h` (v1: `osThreadDef`, `osThreadCreate`, `osDelay`, `osMessagePut`) or `cmsis_os2.h` (v2: `osThreadNew`, `osMutexNew`, `osMessageQueueNew`, `osTimerNew`). Here those calls run on the FreeRTOS Kernel 11.2.0 in TI's MSPM0 SDK (`kernel/freertos/Source`, TI Arm Clang port). The SDK has no CMSIS-RTOS wrapper, so ST's and ARM's are fetched, not rewritten (`../CORPUS-middleware.md`).

## What an ST project changes

Nothing in its own files; its `FreeRTOSConfig.h`, even a kernel-10 one, is the one used. Swap these:

| ST project has | Build with |
|---|---|
| ST's kernel (`tasks.c`, `queue.c`, `list.c`, `timers.c`, `event_groups.c`, `portable/GCC/ARM_CM*`, a heap file) | the same files from the SDK's `kernel/freertos/Source`, `portable/TI_ARM_CLANG/ARM_CM0`, `portable/MemMang/heap_4.c`; compile `port.c` with `-DSysTick_Handler=xPortSysTickHandler` |
| ST's `cmsis_os.c` (v1) | the same file, this folder's `include/` first on the path |
| ST's `cmsis_os2.c` (v2) | the same file (`WRAP=v2st`), or ARM's upstream `cmsis_os2.c` when you use the layer's own `FreeRTOSConfig.h` (`WRAP=v2`) |
| nothing | `fr_rtos_glue.c` (static-allocation callbacks) |

Build line: `BOARD=mspm0g3507|mspm0g3519 MW=<fetch folder> WRAP=v1|v2|v2st build_rtos.sh <name> <syscfg> <Src dir> -I<Inc dir>`. Include order: this folder's `include/`, ST's wrapper folder, the SDK kernel's `include`, the port folder.

## Numbers

- ST's `Applications/FreeRTOS/*` on Nucleo boards (G0, F4, F7): **177** `Src` files compile unchanged (`../logs/middleware-compile-2026-12-08.md`). The one that does not is `FreeRTOS_MPU`, which needs the kernel's MPU port (`xTaskCreateRestricted`).
- Link: **42** of 44 applications link for an MSPM0G3507 image and **42** of 44 for an MSPM0G3519 image, each with its own config, ST's wrapper and the SDK kernel (`../logs/rtos-link-2026-12-08.md`, 1 log). The two that do not: `FreeRTOS_MPU` and the STM32F722 `FreeRTOS_LowPower`, whose sleep hooks take the idle time by pointer, the kernel 10 convention, where the 11.2 port passes it by value.
- `test/rtos_test.c` (v2: two tasks, queue, mutex, timer, semaphore; one `RTOS DONE PASS|FAIL` line) builds for both: text 21.5 kB, bss 16.6 kB (G3507) and 16.3 kB (G3519), 12 kB heap (`../logs/build-sizes-2026-12-08.txt`).

## Traps found

- ST's v1 `cmsis_os.c` calls `xTaskGenericNotify` with the pre-10.4 argument list. `include/cmsis_os.h` maps that call to notification index 0.
- Kernel 11 stops at a config without `configENABLE_MPU` (older ST configs); `include/portmacro.h` defaults it to 0.
- ARM's `cmsis_os2.c` defines `SysTick_Handler` itself; an ST project defines its own (`HAL_IncTick`, then `xPortSysTickHandler`), so the build switches that block off in a copy. ARM's wrapper also needs `configMAX_PRIORITIES` 56 and `INCLUDE_xTaskAbortDelay`, which ST's configs lack: with an ST config use ST's v2 wrapper.
- The TI port names its tick function `SysTick_Handler`; renamed at compile time it is the `xPortSysTickHandler` that `osSystickHandler` calls. A config line `#define xPortSysTickHandler SysTick_Handler` (CubeMX with a timer as HAL time base) turns it back, so both CubeMX styles work.
- ST's `main` does not call `SYSCFG_DL_init()`; a running program needs it before `HAL_Init`.

## Limits

`configUSE_PORT_OPTIMISED_TASK_SELECTION 1` (CubeMX writes it for a Cortex-M3 or M4 project) links: `fr_rtos_port.h` gives the kernel the three priority macros the Cortex-M0+ port lacks, in C. Builds for one project (`../../stm32hal_on_mspm0/port/README.md`, the large application).

Tickless idle is off. The G3519 build uses the G3507 pin tables. No run: timing, stack sizes and the HAL tick under the scheduler are untested.
