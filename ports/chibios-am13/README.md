# ChibiOS/RT 21.11.5 and a HAL port skeleton on the LP-AM13E230

ChibiOS's own RT test suite passes 48 of 48 test cases in each of 3 resets on the LP-AM13E230's Cortex-M33 at 200 MHz, in a 44.5 kB image. A new HAL port (PAL on the GPIO pads, interrupt-driven SERIAL on UART UC4) passes 36 of 36 pad checks and a 5.25 kB echo test in 3 of 3 runs. The RT kernel needed no change.

| Item | Result | Log |
|---|---|---|
| RT test suite, polled console (stage 1) | 48 of 48 cases, "Final result: SUCCESS", 3 resets, same lines each time | `logs/rt1.txt` to `rt3.txt` |
| Same suite built with `-flto` | 48 of 48, 3 resets | `logs/rt-lto1.txt` to `rt-lto3.txt` |
| PAL checks on the LED pad PA5 (stage 2) | 36 of 36, 3 runs | `logs/hal1.txt` to `hal3.txt` |
| SERIAL echo (stage 2) | 5.25 kB back unchanged, 3 runs: 1 kB in 64-byte chunks, a 4 kB burst, 256 single bytes; 0 line error flags | `logs/hal3.txt` |
| RT suite over SERIAL (stage 2) | 48 of 48, 3 runs | `logs/hal-suite1.txt` to `hal-suite3.txt` |
| Image size, `-O2` | stage 1: 44.5 kB flash, 20.8 kB RAM; stage 2: 45.7 kB flash, 21.4 kB RAM | `logs/size-rt.txt`, `logs/size-hal.txt` |
| Context switches per second | 2,232,392 (ChibiOS's STM32G4 report: 1,832,880 at 170 MHz) | `logs/compare-g4.txt` |

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md), [AGENTS.md](AGENTS.md), [all measurements](RESULTS.md). **ChibiOS** is a small real-time operating system (RT is its kernel, HAL its driver layer). **PAL** is its pin driver and **SERIAL** its interrupt-driven UART driver. **UC4** is the chip's UART on the debug probe's serial port. **SysConfig** is TI's tool that writes the clock, pin and peripheral start-up code. **DSLite** is the command-line flasher in UniFlash. **BASEPRI** is the register that masks interrupts below a priority, and **SVC** the instruction that enters the kernel. **PSP** is the process stack pointer, and **CONTROL** the register that selects it. **ppm** is parts per million. **`-flto`** is link-time optimization. 1 kB = 1,024 bytes. Checked 2026-12-14 on macOS 26.5.1 with TI Arm Clang 5.1.1.LTS at `-O2`, AM13E2x SDK 26.01.00.03, SysConfig 1.28.0, Python 3.13, pyserial 3.5 (`logs/versions.txt`) and UniFlash 9.6.0 (`logs/tool-versions.txt`).

## The 48 of 48

The suite has 51 cases in its sources. 3 are compiled out by this port's configuration: 8.2 and 8.3 (priority inheritance, which need `CH_DBG_THREADS_PROFILING`, off) and 8.6 (recursive mutex locks, `CH_CFG_USE_MUTEXES_RECURSIVE` off; `board/chconf.h`). The log numbers the cases that ran in order, so its test case 8.2 is the source's 8.4.

## What you get

- ChibiOS's ARMv8-M mainline kernel port compiles with TI Arm Clang and runs as it is. It needs only a processor description (`chibios-port/os/common/startup/ARMCMx/devices/AM13E230/cmparams.h`: Cortex-M33, FPU, 4 priority bits, 48 interrupts).
- A pad shows a new level up to 29 core cycles after the write (`pad_settle_max_cycles=29`, `logs/hal3.txt`), so wait before reading it back.
- A 4 kB burst needs 256-byte queues (`SERIAL_BUFFERS_SIZE 256`); subscribe to `SD_QUEUE_FULL_ERROR` to see an overflow.
- Semaphores run at half the per-MHz rate of ChibiOS's STM32G4 report and virtual timers at twice. The cause of the first is not found, and messages came in 9 percent under the written expectation; [RESULTS.md](RESULTS.md) has the table.

## How it is put together

- **Start-up.** The SDK's start-up and linker file are used. They enter `main()` on the main stack, while ChibiOS runs threads on the process stack, so `main()` is a 6-instruction stub that loads PSP with a static 4 kB array, sets CONTROL to use it and jumps to `ch_main()`. That calls the SDK's `Device_Init()` and SysConfig's `SYSCFG_DL_init()` (200 MHz from the 25 MHz crystal and the PLL, UC4, the LED pin) with interrupts off, then `halInit()` and `chSysInit()`.
- **Kernel.** ChibiOS/RT 7.0.6 in advanced kernel mode (BASEPRI and SVC). SysTick (the Arm core's tick timer) runs at 10 kHz and calls `osalOsTimerHandlerI()`. Priorities: tick 8, UART 12, kernel limit 2.
- **HAL port `os/hal/ports/TI/AM13`.** `hal_lld` (clock points), `hal_pal_lld` (the four 32-pad GPIO modules), `hal_serial_lld` (UC4 as `SD1`, receive and transmit interrupts, line errors into the event flags) and `hal_st_lld`. Pin mux, clocks and peripheral power come from `board/chibios.syscfg`.

**Changes to upstream:** none to ChibiOS's files. `chconf.h` and `halconf.h` are copies of the ChibiOS STM32L552 demo's with three edits: `CH_CFG_ST_TIMEDELTA` 0 (periodic tick), `CH_CFG_MEMCORE_SIZE` 8192 (a static heap) and `SERIAL_BUFFERS_SIZE` 256. The test suite's size report is off (`board/testconf.h`) because it needs linker symbols TI's linker does not define; sizes come from the map file.

## Run it

`flash.sh` overwrites the main flash of the board and nothing else. Your old firmware is lost unless you back it up first (`python3 tools/frl/frl.py backup --board am13e230 --probe <probe serial>`); see Restore.

    cd ports/chibios-am13
    bash build.sh rt
    bash flash.sh out/rt/chibios.out <probe serial>

You see `Program verification successful`, then `Failed: Target is not halted`. The image is written and running (`logs/flash-rt.txt`).

    python3 -m venv out/venv && out/venv/bin/pip install pyserial
    bash run.sh <probe serial> out/venv/bin/python3 out/rt

You see 3 lines `RESULT test_cases=48 success=48 failure=0 final=SUCCESS failed=0`, then the clock-fit line.

    bash build.sh hal
    bash flash.sh out/hal/chibios.out <probe serial>
    out/venv/bin/python3 host/hal_test.py --port /dev/cu.usbmodem<probe serial>1 --suite-log out/hal-suite1.txt

The last line is `STAGE2 RESULT pal_checks=36 pal_failed=0 echo_bytes=5376 echo_errors=0 suite_cases=48 suite_failed=0 PASS`.

Next: [ports/nanomodbus-am13](../nanomodbus-am13/README.md) runs the same start-up under a second program. To extend this port, add the pad interrupt and a second UART to `chibios-port/`.

## Restore

The board's flash before the runs was read with `frl backup` on 2026-12-14: main flash sha256 `96eb9f409d4e28c8`, NONMAIN `7cb48c5e468ca716` (`logs/backup.txt`). Put it back with `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`, or `bash restore_dslite.sh <backup folder> <probe serial>` when `frl` cannot attach while this image runs (`am13e230/FAQ.md`). The second needs only DSLite and a folder holding the backup as `main-flash.bin`. Neither was run for this port.

## Limits

- One compiler (TI Arm Clang 5.1.1.LTS, `-O2` and `-O2 -flto`) and one clock (200 MHz).
- Only the standard suite exercised the FPU context switch. ChibiOS's `FPU_STORM` and other stress tests, the OS library suite (`test/oslib`) and the debug-enabled kernel build were not run.
- The tick is periodic; tickless mode is not written.
- SERIAL ran at 115,200 baud on UC4 only, without provoking break, parity or framing errors.
- PAL ran on one pad (PA5) and a one-bit group. The pull-up, pull-down and input modes are written, but their levels were not read back.
- The clock fit (-351 ppm, 33 lines over 320 s) is from the first build of the image.

## What this does not show

- That the semaphore result is a defect in this port or in the chip: the cause is not found.
- Anything about tickless mode, other UARTs, SPI, I2C, ADC, DMA, pad interrupts or low-power modes.
- A comparison of the two chips: core, compiler, flash and tick mode differ from ChibiOS's STM32G4 report.

## FAQ

[FAQ.md](FAQ.md) answers: `Failed: Target is not halted` after a flash, a pad that reads the old level, serial bytes lost in a burst, and the low semaphore score.

## Source and license

The upstream is ChibiOS 21.11.5 (commit f4bbadf964fc), kept unedited in `third-party/chibios/` (`UPSTREAM.txt`); its license text is `third-party/chibios/license.txt`. Per the file headers (`logs/licenses.txt`, 41 files linked), the RT kernel, oslib, the ARMv8-M-ML port and the test runtime (29 files) are GPL-3.0 only. The HAL core, OSAL, nvic, chprintf and 2 test files (12 files) are Apache-2.0. The files in `chibios-port/` and `board/` derive from ChibiOS and its demos and carry their Apache-2.0 header text; `board/chconf.h` and `halconf.h` are edited copies of a ChibiOS demo's files. The SDK libraries are linked from TI's SDK, not copied. A product that ships an image linking the GPL-3.0 parts distributes code under that license, and its maker reads the license terms. Shipping an image that holds the GPL-3.0 parts means offering that image's source under GPL-3.0.
