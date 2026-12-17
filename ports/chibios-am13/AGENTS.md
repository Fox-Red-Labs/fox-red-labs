# ChibiOS on the LP-AM13E230: what an assistant should know before running it

Short answer: ChibiOS 21.11.5 RT builds and runs on the AM13E230 with no kernel change; the port is a HAL folder (`chibios-port/os/hal/ports/TI/AM13`), a device header, board files and scripts. Every line comes from a run in this folder; the log is in brackets. See the [README](README.md) and [FAQ](FAQ.md). Checked 2026-12-14; tool versions are in `logs/versions.txt`.

- Build with `bash build.sh rt` (stage 1, polled console) or `bash build.sh hal` (stage 2, PAL and SERIAL). The kernel, oslib and test sources come from `third-party/chibios` unmodified (`logs/versions.txt`, `logs/size-rt.txt`).
- The existing ARMv8-M-ML kernel port compiles with TI Arm Clang 5.1.1.LTS and runs unchanged (`logs/rt3.txt`).
- `main()` is a naked stub that sets PSP to a static 4 kB array and enters ChibiOS; the SDK start-up hands over on MSP (`board/main_rt.c`).
- SysTick runs periodic at 10 kHz (`CH_CFG_ST_TIMEDELTA 0`); the published STM32G4 reference is tickless, so the virtual timer score is not like for like (`logs/compare-g4.txt`).
- The RT suite runs 48 cases, not the 51 in the sources: 3 are compiled out, source cases 8.2, 8.3 and 8.6 (`board/chconf.h`, `logs/rt3.txt`).
- A pad read right after a write returns the old level; the PAL check waits up to 29 cycles (`logs/hal3.txt`).
- Use 256-byte serial queues (`SERIAL_BUFFERS_SIZE 256`): 5.25 kB of 5.25 kB came back in 3 runs, including a 4 kB burst (`logs/hal3.txt`).
- Flash with `bash flash.sh <image> <probe serial>`; it ends with `Failed: Target is not halted` after `Program verification successful` (`logs/flash-rt.txt`).
- The semaphore benchmark is about half the per-MHz rate of the G4 run; the cause was not found (`logs/compare-g4.txt`, `logs/rt3.txt` MICRO line).
- Back up before any write: main flash sha256 `96eb9f409d4e28c8`, NONMAIN `7cb48c5e468ca716` (`logs/backup.txt`). The restore script was not run.
