# Port an STM32CubeMX project to a TI MSPM0 LaunchPad (LP-MSPM0G5187, LP-MSPM0G3519)

Yes, from source. One command takes a CubeMX or CubeIDE project (a folder with a `.ioc` file) to an MSPM0 LaunchPad, builds it, and writes `PORT-REPORT.md`, which says what carried over and what did not. "The layer" is the code that gives ST's HAL, LL and BSP (board support package) calls bodies that run on an MSPM0 chip. Three real applications went through it with no edited line in the project, and each printed its own text on a board in 3 of 3 runs. Checked 2026-12-09 with MSPM0 SDK 2.11.00.07 and TI Arm Clang 5.1.1.LTS, on a Mac with [DSLite](../../vocab.md) as the flasher. No sensor or other part was wired to either board. Of 19 other public projects tried on 2026-12-11, one built unchanged and three linked with the suggested patch, host builds only ([FAQ](../../../mspm0g3519/FAQ.md#how-far-do-other-public-stm32-projects-get-through-frl-port)).

| Application | ST part | TI board | Result |
|---|---|---|---|
| BME280 temperature logger | STM32F446RE | LP-MSPM0G5187 | `ERROR,SENSOR_INIT`, 3 of 3 runs |
| CawFOC motor controller | STM32F407VG | LP-MSPM0G3519 | `CAW FOC` boot line, 3 of 3 runs |
| GPS tracker | STM32F401CC | LP-MSPM0G3519 | `main: GPS Tracker v5`, 3 of 3 runs |

## Run it

Install the MSPM0 SDK, TI Arm Clang and SysConfig first. From the root of this repository, for a project without FreeRTOS:

```
python3 tools/frl/frl.py port <st-project-folder> --to mspm0g5187 --out <folder> --flash --probe <probe serial> --console <port> --runs 3
```

Use `--to mspm0g3519` for a FreeRTOS project. Your folder is not edited. All three runs above added `--boot-once`, for a program that prints only at boot. The GPS tracker also needed `--pin PB9=PA10 --baud 9600` for its software UART at 9600 baud ([FAQ](../../../mspm0g3519/FAQ.md#a-ported-project-prints-through-a-software-uart-and-the-console-stays-empty-what-does---pin-pb9pa10-do)). Other boards and options are in the [port README](../../../portability/shim/stm32hal_on_mspm0/port/README.md).

## What a report looks like

The small application, a BME280 temperature logger (STM32F446RE, bare metal), on the LP-MSPM0G5187:

```
Built and flashed. 3 runs of 10 s at 115200 baud: 1, 1, 1 console lines.
- Calls to ST's HAL, LL and BSP: 36 different (30 carried, 6 stand-in, 0 missing)
- Lines a person must change: 0
- Pins: 5 mapped, 0 not mapped, 7 need no pin
[   5.231] ERROR,SENSOR_INIT
```

## What does not carry over, and why

- **A compiled `.hex` or `.bin`.** The image is fixed to ST's addresses and memory map, so the port starts from source.
- **Direct register writes.** An MSPM0 block has no member with ST's register name, so the compiler stops with `no member named 'sTimerxRegs' in 'HRTIM_TypeDef'` (a G4 project, 2026-12-11; [FAQ](../../../mspm0g3519/FAQ.md#frl-port-stops-with-no-member-named-stimerxregs-in-hrtim_typedef-what-now)). Rewrite that line with a TI driver call. The register table says which accesses reach the chip. Only the SPI speed change through `CR1` has run on a board (3 of 3 runs on three boards); the rest build only.
- **Stand-ins.** The name compiles and does nothing. If your program depends on one, treat that feature as not ported.
- **Missing calls.** The layer has no such name. The TI part's data sheet says whether it has the block at all.
- **Clock and timing.** The LP-MSPM0G5187 and LP-MSPM0G3519 run 80 MHz at most. The report shows the clock the project asked for and the clock the chip gives. Code that counts CPU cycles runs 1.05 times slower from 84 MHz and 2.1 times from 168 MHz.
- **ST's USB library sources.** ST's license allows use only with ST parts, so they are not built. On the LP-MSPM0G5187, `USBD_*` CDC calls map onto TinyUSB and echoed 256 kB in 3 of 3 runs. That test was not a ported ST project.

## Questions

**The build warns `call to undeclared function 'timegm'`, then `unresolved symbols remain`?** TI Arm Clang 5.1.1.LTS has no `timegm`. Use a checkout from 2026-12-09 or later, which has a weak `timegm`; see the [G3519 FAQ entry](../../../mspm0g3519/FAQ.md#the-build-warns-call-to-undeclared-function-timegm-then-the-link-says-unresolved-symbols-remain).

**`ERROR,SENSOR_INIT` on the console?** The program's own answer when no BME280 was wired. With a sensor wired, check the I2C pins in the report's pin table.

**Does a FreeRTOS project build for the LP-MSPM0G5187?** No: it builds for `mspm0g3507` and `mspm0g3519` only, and the GPS tracker ran on the LP-MSPM0G3519. The layer's FreeRTOS build script has settings for those two chips only. CubeMX writes the CMSIS-RTOS wrapper into the project; the layer adds none.

**What does "carried" mean in the report?** The layer has code that does the job on the TI chip. Run it on your hardware before you rely on it.

Problems with a build or run: [LP-MSPM0G3519 FAQ](../../../mspm0g3519/FAQ.md), [LP-MSPM0G5187 FAQ](../../../mspm0g5187/FAQ.md). Terms: [vocab](../../vocab.md). Next: the [port README](../../../portability/shim/stm32hal_on_mspm0/port/README.md) lists every option and board.
