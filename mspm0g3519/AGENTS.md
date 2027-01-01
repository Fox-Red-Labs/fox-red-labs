# AI assistant notes for the TI LP-MSPM0G3519 LaunchPad development kit

> **Not in this repository:** `ports/uart-update-g3519/host/software_por.py`. The steps on this page that use it will not run from a clone.

It behaves like the LP-MSPM0G3507 at 80 MHz with four times the memory, so bare-metal code ported from that board runs, and that Zephyr's blinky for it does not run. This file is the short list of numbers and traps, each item from runs on one board unless it says otherwise.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0G3519 FAQ](FAQ.md) in the Fox Red Labs repo. In short: **SysConfig** is TI's tool that writes a chip's pin and clock setup code; **DriverLib** is TI's C library for the chip's parts; **CoreMark** is a standard CPU speed test; **ECC** is error-correcting memory; **NMI** is the interrupt that cannot be turned off; **MATHACL** is the chip's math accelerator; **OpenOCD** is the open-source debug and flash tool. 1 kB = 1,024 bytes. Checked 2026-10-08 on an Intel Mac, macOS 15.7, with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, xPack OpenOCD 0.12.0-7, UniFlash 9.6.0 and Zephyr 4.4.2, on one LP-MSPM0G3519 (probe firmware 3.0.0.43 after an update).

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Most coding assistants read that name; for one that reads `CLAUDE.md`, copy it under that name or add the line `@AGENTS.md` to your `CLAUDE.md`. Paths below in backticks starting `mspm0g3519/` or `data/` are in the Fox Red Labs repo; they are not in your copy, and links in this file only work inside that repo.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0G3519: Arm Cortex-M0+, 80 MHz, 512 kB dual-bank flash, 128 kB RAM (`mspm0g3519/README.md`) |
| On the chip | Two 4 Msps ADCs, 12-bit DAC, math accelerator, AES with key storage, true random-number generator, two CAN-FD ports (`mspm0g3519/README.md`) |
| Flash wait states | `FLASHWAIT` reads 2 at both 32 MHz and 80 MHz (`mspm0g3519/RESULTS-mspm0g3519.md`) |
| Serial | UART0 on PA10 and PA11; the Zephyr backchannel uses jumpers J12 and J13 on the XDS side (`mspm0g3519/RESULTS-mspm0g3519.md`) |
| Analog test wire | DAC on PA15 to ADC on PA25 (`mspm0g3519/RESULTS-mspm0g3519.md`) |
| Debugger | XDS110 on the board with EnergyTrace; a new board shipped on probe firmware 3.0.0.31 (`mspm0g3519/FAQ.md`) |
| Display, when fitted | Waveshare 3.5 inch panel: ST7796S screen, FT6336U touch at I2C address 0x38 over software I2C (`mspm0g3519/RESULTS-mspm0g3519.md`) |

## Start here

| Step | This board |
|---|---|
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3, xPack OpenOCD 0.12.0-7, UniFlash 9.6.0, probe firmware 3.0.0.43 (`mspm0g3519/README.md`) |
| Probe serial and firmware | `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e` |
| Back up | No `backup.py` recipe. Plan used on this board: DSLite `memory` reads of main flash (`-r 0x0,0x20000` words, 512 kB), data flash (0x41D00000, 16 kB) and NONMAIN (0x41C00000), each read twice and compared. Copies are in `mspm0g3519/data/` |
| Build TI's blink | `cp -R <SDK>/examples/nortos/LP_MSPM0G3519/driverlib/gpio_toggle_output .` then `../mspm0-first-blink/mcu-bench/sdk-common/sdkmake.sh gpio_toggle_output/ticlang` (3.0 to 4.1 s) |
| Flash | `<UniFlash>/dslite.sh --mode flash -c MSPM0G3519_<serial>.ccxml -e -f -v gpio_toggle_output/ticlang/gpio_toggle_output.out` (4.6 to 4.8 s; the `.ccxml` is `mspm0g3519/MSPM0G3519_<probe serial>.ccxml` with your serial). OpenOCD also works, 0.6 s |
| Check | `python3 tools/check/blink.py --board mspm0g3519 --probe <serial>` reads only PB22, PB26 and PB27; it printed FAIL on TI's shipped image, which drives none of them, and PASS on the blink image the 2026-10-13 front-door run built (PB27 toggled). For your own LED pin, read the pin or look |
| Restore | `<UniFlash>/dslite.sh --mode flash -c <ccxml> -e -f -v backup-flash.bin,0x0` then a power cycle, read back and compare |

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| HardFault or no wake from STOP or STANDBY | The stack or data is in the upper 64 kB of RAM, which is off in STANDBY and, by default, in STOP | Link the stack, .data and .bss into 0x20200000 to 0x2020FFFF; for STOP only, `DL_SYSCTL_setSRAMBank1PowerLevelInSTOP` also works | The stack pointer is below 0x20210000 (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`) |
| A timer is dead after STOP or STANDBY | TIMG6, TIMG7 and TIMG12 are in PD1 and lose their registers | Set the timer up again on wake, or use TIMG0 or TIMG8 | CTRCTL enable bit reads 1 after the wake (PWREN reads 1 either way) (`docs/research/forum-queue/evidence/2026-12-31-zephyr-122127/how.md`) |
| Short pulses do not wake the chip from STOP2 or STANDBY | Pins are sampled at 32 kHz, or not at all in STANDBY1 | `DL_GPIO_enableFastWakePins` | A pulse of 9 µs wakes it every time (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`) |
| A new image never starts and the program counter sits in `SYSCFG_DL_SYSCTL_CLK_init`; CLKSTATUS (0x400B0204) reads 0x22202650 | An earlier program switched LFCLK to the 32 kHz crystal (`DL_SYSCTL_setLFCLKSourceLFXT`). A reset by the reset line or the debugger leaves the internal low-frequency oscillator off, and the generated clock set-up waits for it for ever | Run `python3 ports/uart-update-g3519/host/software_por.py --serial <probe serial>` (a software power-on reset over SWD; it writes no flash and needs pyserial). In your own image, wait for either low-frequency clock (`ports/uart-update-g3519/common/clk_init.h`) | CLKSTATUS reads 0x22202A10 and the image starts; four CAN programs that had been silent then passed unchanged (`mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`, 2026-12-23; first shown in `ports/uart-update-g3519/logs/lfxt-repro.txt`, 2026-12-14) |
| Zephyr blinky builds and flashes, nothing blinks; program counter at `z_SysNmiOnReset`, `SYSCTL.NMIIIDX` reads 6 | NMI index 6 is SRAMDED (SRAM double-error); it follows DSLite's start-after-flash path, why is not found | Pulse nRST after the DSLite flash (`mspm0_board_reset` in OpenOCD); the image then runs (`portability/arduino/zephyr/README.md`, 2026-10-25) | LED blinks |
| Zephyr prints `FLASH: 256 KB` and `RAM: 64 KB` | The board file describes bank 0 only; the chip has 512 kB and 128 kB | Size a Zephyr application for 256 kB flash and 64 kB RAM | The build summary fits |
| `adc12_internal_temp_sensor_mathacl` prints about 507 | The raw code is about 815 as on the G3507, but the factory trim constant is 1881 here and 795 there | Treat the raw code as relative; cause unknown | Code is near 815 |
| UART0 loopback PA10 to PA11 fails at 5.5 and 6.0 Mbaud, sends nothing at 12 Mbaud | Cause unknown | Use 9,600 baud to 5.33 Mbaud or 6.4 to 10.67 Mbaud, and test your exact rate | Echo matches |
| A Zephyr peripheral pin stays low (or does the wrong thing) although the peripheral runs, for example PWM on PB27 | `lp_mspm0g3519.dts` includes the shared MSPM0G1x0x/G3x0x pin file, whose function numbers differ on the G351x for 136 of 443 entries (`tima1_ccp1_pb27` is function 6 there, COMP2.OUT here; TIMA1.CCP1 is 9) | Define the pin group yourself from SysConfig's `MSPM0G351X.json` (`portability/arduino/zephyr/variants/lp_mspm0g3519/lp_mspm0g3519-zw.overlay`) | The pin reads the expected duty (2026-10-25) |
| Zephyr main on this board: a second interrupt edge mode on a pin fires on both edges, and PWM duty comes out inverted | `gpio_mspm0` ORs edge bits into `POLARITY15_0` and never clears them; `pwm_mspm0` writes the pulse as the low time in edge-aligned down count | Clear the pin's two polarity bits before attaching; write `period - pulse` | The interrupt fires on one edge and the duty is right (2026-10-25) |
| The first I2C transfer to the Waveshare panel's FT6336U fails right after boot | The FT6336U holds the bus busy for about 65 ms after its reset line (PB11) goes high | Hold the reset low 5 ms, release it, wait 400 ms before the first transfer | The device-ID read returns 0x64 (`ports/renesas-ra-fsp/README.md`, run 2026-10-25) |
| An I2C read returns the ID, then the next write never completes and the bus stays busy | The I2C controller's ACK bit was left on for a read, so the last byte is acknowledged and the slave keeps sending | Leave the ACK bit off on reads so the controller sends the NACK that ends them | Writes complete after reads (`ports/renesas-ra-fsp/README.md`, run 2026-10-25) |
| A Pico SDK example linked with TI Arm Clang fails with `symbol "puts" redefined`, or keeps a 256 B stack | The C library keeps `puts` and `fputs` in one object; the SysConfig `device_linker.cmd` sets `--stack_size=256` and overrides an earlier `-Wl,--stack_size` | Replace `fputs` as well; put `-Wl,--stack_size=0x800` after `device_linker.cmd` | Five pico-examples link and run unchanged (`ports/pico-sdk/README.md`, run 2026-10-25) |
| The portable ADC app reads a swinging 900 to 2,600 on PA25 with nothing wired | Something on the header or BoosterPack drives PA25; the G5187's floating PA25 is steady | Read ADC channel 11 (internal temperature sensor, `disChan11 = true`) with the 2.5 V reference; steady at 1,085 to 1,086 | Lines `t=<n> adc=1085 avg=1085` once a second (2026-10-25) |
| `adc_singlechannel` under FreeRTOS prints only its start line | TI's own SDK example for this board does the same; cause not found | Use DriverLib ADC calls | Result lines appear (2026-10-25) |
| An F3 TI Drivers example in the G3519 project runs but the LED stays dark | The MSPM0 GPIO table leaves PA0 as `GPIO_DO_NOT_CONFIG`, so the F3 source's `GPIO_write` drives nothing | Add `GPIO_setConfig` for the LED before the first write | PA0 output enable reads 1 (2026-10-25) |
| No MSPM0 SPI or I2C driver in Zephyr 4.4.2 | Zephyr lacks them | Write a driver first (`docs/experiments/2026-10-10-mspm0g3519-zephyr-lvgl.md`) | The touch chip answers |
| TI's UART console example prints nothing | The example uses UART1 on PA10 and PA11, which reach the probe's USB serial port only through jumpers J12 and J13 on the XDS side | Leave J12 and J13 on XDS, nothing wired to J4 PA10 to PA13, read `/dev/cu.usbmodem<probe serial>1` at 115200 with a held-open capture | Banner `==== MSPM0 Console Test ====`, then `> Testing...N` once a second (2026-10-24) |
| A TI MSPM33 DriverLib example carried over stops with `GPIO_LEDS_USER_LED_2_PORT` undeclared, or a UART example waits forever | The MSPM33 LEDs sit on three ports and the UART examples expect a TX to RX wire | Change the 5 lines to `GPIO_LEDS_PORT`; add `UART1.enableInternalLoopback = true;` to the `.syscfg`; keep PA10 to PA13 reserved (`portability/everywhere/PORTING.md` section 7.2) | LED pins toggle; `rxPacket` reads MSP! |
| UART3 on PB12 and PB13 never goes idle: `STAT` reads 0x41 or 0x49 (BUSY set, TX FIFO empty) and code that waits for BUSY hangs | With nothing wired, PB13 (RX) reads low, the receiver sees a break and fills its FIFO, and BUSY stays set; the bytes do leave | Put an internal pull-up on the RX pin (`bias-pull-up` in Zephyr), or wait on TXFE, not BUSY | `STAT` 0x44; 200 bytes at 115,156 bit/s on Zephyr main, 9 of 9 passes (2026-12-20, `docs/research/forum-queue/evidence/2026-10-19-zephyr-114782/how.md`) |
| An ST `FLASH_EraseProgram` example erases the program itself | It erases from page 4 to `FLASH_BASE + FLASH_SIZE - 1`; an ST page is 2 kB, a sector here is 1 kB | Build it with `-DFLASH_BASE=0x60000u -DFLASH_SIZE=0x10000u` (a free window) and use `FLASH_PAGE_SIZE` in every address (`portability/shim/stm32hal_on_mspm0/FLASH-AND-BOOT.md`) | ST's compare of 0x61000 to 0x6FFFF passes, LED on (`logs/mspm0g3519/st_flash_eraseprogram-run1.log`, 2026-12-08) |
| The program stops in the default handler after it reads a flash doubleword it programmed twice | A doubleword that is not erased programs without an error; the next read ends in the default handler (most likely the flash double-error NMI; not read) | Erase the sector, program each doubleword once; the layer's `HAL_FLASH_Program` refuses a non-blank doubleword | `HAL_FLASH_Program` returns `HAL_ERROR`, the word keeps its value (`flash_g3519-run1.log`; hang: `flash_program_over_data_hang-run1.log`, 2026-12-08) |
| The application behind a bootloader prints once, then `HAL_Delay` never ends | `PRIMASK` is still set from the bootloader's `__disable_irq()` | `__enable_irq()` right before the jump, after `SCB->VTOR`, `__set_MSP` and all NVIC and SysTick enables are off | `APP tick=1005 systick_irqs=1005` once a second (`boot_app-run1.log`, 2026-12-08) |
| The ROM bootloader stays silent after `fr_jump_to_bsl()` (the CPU runs in the ROM at 0x01003xxx) | The BSL's CRC-32 has no final inversion | Send `80 01 00 12 3a 61 44 de` at 9,600 baud on PA10 and PA11 (J12 and J13 on XDS) | Reply `00`; GET_DEVICE_INFO gives a 25-byte message (`bsl_connect-run1.log`, 2026-12-08) |
| SPI1 runs 58 percent fast after ST's 64 MHz clock set-up | SPI1 is clocked from MCLK, not ULPCLK, on this chip | Use the layer from 2026-12-08 (`fr_clk_spi_scr` follows MCLK) | 4k bytes in 36 ms at ST's 1 Mbit/s setting (`selftest_clock-run1.log`) |
| ST's `IWDG_Reset` stalls after start | It waits for two timer captures of the LSI clock; no MSPM0 timer can capture LFCLK | Use the layer from 2026-12-08: the capture call counts LFCLK with the frequency counter and calls back twice; the scripted press calls ST's button vector only while the watchdog runs | `portability/shim/stm32hal_on_mspm0/logs/mspm0g3519/st_iwdg_reset-postfix-run1.log` to `-run3.log` |
| `HAL_GPIO_Init` ignores PB28 to PB31 | The layer used the G3507 pin table | Use the layer from 2026-12-08 (G3519 table) | `portability/shim/stm32hal_on_mspm0/logs/mspm0g3519/selftest_gfix-postfix-run1.log` (G8) |
| `HAL_FLASHEx_Erase` or `HAL_FLASH_Program` returns `HAL_ERROR`, `HAL_FLASH_GetError` 5, for an address you meant | Addresses outside main flash (0x0 to 0x80000) are refused, also a page number that wraps past 2^32 | Use `FLASH_BASE` and `FLASH_PAGE_SIZE`; ST's 0x08000000 addresses do not exist here | `portability/shim/stm32hal_on_mspm0/logs/mspm0g3519/flash_g3519-postfix-run1.log` (F6) |
| `HAL_Delay` hangs after a build with 10 or more objects | The startup file's weak `SysTick_Handler` beat the layer's: `o10.o` sorted before `o2.o` on the link line | `build.sh` links in build order; `HAL_Init` returns `HAL_ERROR` if the tick vector is the startup default | `portability/shim/stm32hal_on_mspm0/logs/mspm0g3519/selftest_clock-postfix-run1.log` |
| `HAL_DAC_*` returns `HAL_ERROR` | The layer tested `#ifdef DAC0`, a pointer variable, so the DAC body never compiled in | Use the layer from 2026-12-08; the DAC output PA15 is also ADC1 channel 0, so a test needs no wire | Codes 0 to 4,095 read back within 11 counts (`dac_g3519-run1.log`, 2026-12-08) |

Traps shared with other boards: TRAPS.md.

## What fits and what does not

Memory was never the limit here (`mspm0g3519/RESULTS-mspm0g3519.md`):

| Program | Flash and RAM | Source |
|---|---|---|
| Zephyr blinky | 11.8 kB flash, 4 kB RAM; builds and flashes, does not run | `data/results/mspm0g3519.csv` |
| LVGL 9.6 touch demo, bare metal | 126.2 kB flash, 25.2 kB RAM | `mspm0g3519/RESULTS-mspm0g3519.md` |
| Zephyr 4.4.2 with LVGL 9.5.0, dummy display | 253.5 kB flash, 49.5 kB RAM; linked, not flashed | `docs/experiments/2026-10-10-mspm0g3519-zephyr-lvgl.md` |
| All four room-occupancy models, up to 30k parameters | all give the right answer on 20 of 20 test vectors | `mspm0g3519/RESULTS-mspm0g3519.md` |

## What ran here

- Interrupt entry is 31 cycles bare metal and 89 clocks in the control loop, where the G3507 took 69; cause not found (`mspm0g3519/RESULTS-mspm0g3519.md`).
- CoreMark 182.73 per second at -O3 and 80 MHz (2.284 per MHz); 78.84 at 32 MHz (`mspm0g3519/RESULTS-mspm0g3519.md`).
- GPIO register write 1.0 cycle; ADC with DMA 3.93 million samples a second (same file).
- Control loop top rate with no missed period: 4.29, 10.79, 37.95 and 70.30 kHz in the four builds (same file).
- Occupancy model with 30k parameters: 129.39 ms at -O3; handwriting model 2.64M cycles at 32 MHz (same file).
- Hardware AES on 1 kB in CBC: 9.6k cycles; hardware CRC-32 1.9k cycles (same file).
- LVGL on the panel: 15 to 19 refreshes a second at 80 MHz, read from firmware counters; the demo was seen on the screen on 2026-10-09 (same file).
- Example sweep: 251 of 259 build; 107 ran with no fault (same file).
- MicroPython full image: 1,112 pystones per second at 80 MHz with `ports/micropython/tests/pystone_lowmem.py` (3 runs, 1,111 to 1,114). Run it with `python3 ports/micropython/tools/paste_raw.py` on `/dev/cu.usbmodem<probe serial>1`; the 1 ms tick matched the Mac's clock (`data/results/mspm0g3519.csv`).
- `python3 tools/frl/frl.py run --board mspm0g3519 --probe <serial> --pattern 150,150,150,900 --no-backup` took 9.5 s warm and 30.0 s cold to a verified blink on PB26. It needs `FRL_SYSCONFIG` pointed at SysConfig 1.28.0 when 1.26.3 is not installed, and xPack OpenOCD at `~/xpack-openocd-0.12.0-7` (`data/results/mspm0g3519.csv`).
- LVGL 9.6.0 with no source change renders a 240 x 135 RGB565 frame into RAM: 136.4 kB flash, 101.2 kB RAM, 54.2 ms a full frame at 80 MHz; the frame CRC-32 equals a Mac build's in 15 of 15 frames (`ports/lvgl-mspm0/logs/runs-summary.txt`, `ports/lvgl-mspm0/logs/size.txt`).
- The 64,800-byte frame plus 24,576 heap and 9,600 strip buffer is 98,976 bytes, over one 64 kB SRAM bank; join both banks in the linker script (0x20200000 to 0x2021FFFF); do not use STANDBY in that build, and call `DL_SYSCTL_setSRAMBank1PowerLevelInSTOP(DL_SYSCTL_SRAM_BANK1_POWER_LEVEL_STOP_MODE_RETAIN)` before STOP: the upper bank is otherwise lost (`ports/lvgl-mspm0/logs/ram-breakdown.txt`, `ports/lvgl-mspm0/build.sh`).
- TinyGo 0.45.0 has no MSPM0 target upstream; `ports/tinygo-mspm0` adds one as an overlay and the proof program runs 7 of 7 host checks in 3 runs at 32 MHz (`ports/tinygo-mspm0/logs/summary.txt`).
- UART0 receive and the LED pin are not verified under TinyGo: the host script never sends data and nobody watched the LED (`ports/tinygo-mspm0/RESULTS-ROWS.csv`, port_host_checks row).
- Zephyr's proposed native DMA driver (pull request 118085, head 53934da8a on main 1f784729c) passes its five `tests/drivers/dma` tests in 3 of 3 captures each (2026-12-14, `ports/zephyr-mspm-open-prs/logs/g3519/dma-*.txt`).
- Zephyr's proposed frequency counter (pull request 128159) measures MCLK at 80,549,888 to 80,574,464 Hz in 3 captures against the board file's 80 MHz; the reference is LFCLK, whose accuracy was not measured (2026-12-14, `ports/zephyr-mspm-open-prs/logs/g3519/fcc.txt`).
- Not run: power, the Audio BoosterPack tone (the pack is on another board) and AI cost runs (`data/results/mspm0g3519.csv`).

## Check a blink without looking

After a flash, prove the LED pin is toggling through the debugger: `python3 tools/check/blink.py --board mspm0g3519 --probe <your probe serial>` from the repository root (xPack OpenOCD; it reads the GPIO registers for 3 s and never writes). PASS means an LED pin enabled as an output changed state; its pins come from TI's blink example for this board; it ran on this board 2026-10-13 (FAIL on TI's shipped image, PASS on the front-door run's image). This is the check to paste into a report.

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| 2048 and Minesweeper on the LP-MSPM0G3519 with a 3.5 inch touch display (also built for the LP-MSPM0G3507 and LP-MSPM33C321A) | Works | 2048 and Minesweeper run on the LP-MSPM0G3519 with a 3.5 inch touch display. The same source builds for the LP-MSPM0G3507 (10.8 kB of flash) and, with a stub screen, for the LP-MSPM33C321A (8.1 kB). | `ports/touch-games/README.md` |
| Arduino sketches on the LP-EM-CC2340R5 and LP-MSPM0G3519 through the Zephyr-based core: Blink and AnalogReadSerial | Works | Arduino's stock Blink and AnalogReadSerial run unchanged on the LP-EM-CC2340R5 and LP-MSPM0G3519 through the Zephyr-based core. | `portability/arduino/zephyr/README.md` |
| CANopenNode on the LP-MSPM0G3519 | Works | CANopenNode v4.1 runs on the LP-MSPM0G3519's CAN FD controller in internal loopback: a CANopen device and an SDO client in one 31.7 kB image pass 21 of 21 checks in each of 3 runs, with an SDO round trip of 0.80 ms. | `ports/canopennode/README.md` |
| CHIP-8 interpreter and the chip8-test-suite on the LP-MSPM0G3519 touch panel | Works | A CHIP-8 interpreter runs the chip8-test-suite ROMs on the LP-MSPM0G3519 touch panel, with the board's frame buffer equal to the host's for all five ROMs compared, of six (the keypad ROM was checked on the host only). | `ports/chip8/README.md` |
| ESP32-BLE-Gamepad (a Bluetooth HID gamepad library) on TI, ST and C2000 boards | Works | The ESP32-BLE-Gamepad descriptor and reports match the library's output byte for byte on four boards, and 15 of 15 button changes from the LP-EM-CC2340R5 reached a Mac as gamepad reports. | `docs/experiments/2026-10-19-esp32-ble-gamepad-port-matrix.md` |
| isotp-c (ISO 15765-2) on the LP-MSPM0G3519 | Works | isotp-c runs on the LP-MSPM0G3519's CAN FD controller in internal loopback: two links in one 14.7 kB image pass 27 of 27 checks in each of 3 runs, moving 4,095 bytes in 94.7 ms at 1 Mbit/s with block size and separation time honoured. | `ports/isotp-c/README.md` |
| JerryScript JavaScript engine on the LP-MSPM33C321A and the LP-MSPM0G3519 | Works | JerryScript 3.0.0 gives a JavaScript prompt on the LP-MSPM33C321A and the LP-MSPM0G3519: 8 of 8 test scripts match the Mac build on both, and Ctrl-C stops a running loop. | `ports/jerryscript/README.md` |
| libcanard (Cyphal/CAN) on the LP-MSPM0G3519 | Works | libcanard v5.0.0 runs on the LP-MSPM0G3519's CAN FD controller in internal loopback: two Cyphal nodes in one 24.9 kB image pass 38 of 38 checks in each of 3 runs, on classic CAN and CAN FD, moving a 300 byte message in 8.0 ms and 2.0 ms. | `ports/libcanard/README.md` |
| liblc3 (LC3, the Bluetooth LE Audio codec) on the LP-MSPM33C321A and LP-MSPM0G3519 | Works | liblc3 (LC3, the Bluetooth LE Audio codec) encodes and decodes frames on the LP-MSPM33C321A with the CRC-32 of every frame equal to the Mac build. | `ports/lc3/README.md` |
| littlefs power-loss-safe file system on the LP-MSPM0G3519's internal flash | Works | littlefs v2.11.3 runs unmodified on the LP-MSPM0G3519's internal flash, and 200 of 200 boots after random resets (100 mid-write, 100 during boot) mounted clean with every file whole. | `ports/littlefs/README.md` |
| LVGL 9.6 on the LP-MSPM0G3519 (RAM framebuffer) | Works | LVGL 9.6.0 renders a fixed scene (label, button, bar, arc, line chart) into a 240 x 135 RGB565 RAM frame on the LP-MSPM0G3519 in 54.2 ms, and the frame's CRC-32 equals the Mac build's in 15 of 15 frames over 3 runs: 136.4 kB of flash, 101.2 kB of RAM. | `ports/lvgl-mspm0/README.md` |
| MicroPython 1.29.0 on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM0G5187 | Works | A new MicroPython port boots on the LP-MSPM0G3519 with the MicroPython banner and drives a 3.5 inch touch screen from Python. | `ports/micropython/README.md` |
| minimp3 MP3 decoder on the LP-MSPM33C321A and LP-MSPM0G3519 | Works | minimp3 decodes MP3 clips bit-exact against the Mac on the LP-MSPM33C321A and LP-MSPM0G3519. | `ports/minimp3/README.md` |
| minmea GPS sentence parser on MSPM0 | Works | minmea, an NMEA GPS parser, runs on the LP-MSPM0G3519 with its files unchanged and a 21-line shim for one missing call. | `ports/minmea/README.md` |
| Peanut-GB Game Boy emulator on MSPM0 and MSPM33 | Works | Peanut-GB plays Tobu Tobu Girl on the LP-MSPM33C321A with the Educational BoosterPack screen at the console's own speed. | `ports/peanut-gb/README.md` |
| Post-quantum key exchange and signatures on seven boards: LP-CC1354P10-1, LP-EM-CC2340R5, LP-AM243, LP-MSPM0G3519, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-MSPM0G5187 | Works | ML-KEM-768 key exchange passes NIST's known-answer vectors on seven boards and ML-DSA-44 signatures on six, from a 36 kB Cortex-M0+ to an 800 MHz Cortex-R5F; the LP-CC1354P10-1 also agrees a key with a Mac. | `cc1354p10/pqc-join/README.md` |
| Raspberry Pi Pico SDK examples on the LP-MSPM0G3519 | Works | Raspberry Pi pico-examples (serial hello, I2C bus scan, blink, PWM fade, ADC read) run unchanged on the LP-MSPM0G3519 over a thin layer on DriverLib. | `ports/pico-sdk/README.md` |
| Renesas FSP examples (UART, ADC, I2C, GPT timer) on the LP-MSPM0G3519 | Works | Four of five Renesas FSP examples (FSP is Renesas's driver layer) run on the LP-MSPM0G3519 on a layer that maps FSP calls onto DriverLib, TI's register-level driver library. | `ports/renesas-ra-fsp/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | `docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md` |
| STM32 UART Xmodem bootloader (ferenc-nemeth/stm32-bootloader) on the LP-MSPM0G3519 | Works | ferenc-nemeth's STM32 Xmodem bootloader takes an application over UART on the LP-MSPM0G3519, writes it to flash and jumps to it. | `docs/experiments/2026-10-20-porting-pack-race.md` |
| Stock Zephyr ADC, PWM, I2C, DMA and flash samples on the MSPM0 and MSPM33 | Works | Zephyr's own adc_dt, fade_led, nvs and settings samples run on the LP-MSPM0G3519 with one devicetree overlay each (settings also a three-line config fragment), on Zephyr main f8da8ea37 plus the open I2C and flash pull requests. With patches 0011 and 0012 the DMA tests pass (dma_mspm0 13 of 13, loop_transfer 2 pass and 1 skip, chan_blen_transfer 4 of 4). The I2C sensor sample builds and waits for a BoosterPack. The LP-MSPM33C321A has run the console, GPIO and an I2C probe only: no ADC, flash or PWM driver builds for it. | `portability/zephyr-drivers/README.md` |
| TinyGo 0.45.0 on the LP-MSPM0G3519 | Works | TinyGo 0.45.0 has no MSPM0 target upstream; this adds one for the LP-MSPM0G3519. A Go program with goroutines, channels, time.Sleep and the garbage collector runs on the probe's serial port: 10,476 B of flash, 4,276 B of RAM, 7.92 us per goroutine switch at 32 MHz, 7 of 7 host checks in each of 3 runs. | `ports/tinygo-mspm0/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| wasm3 (WebAssembly interpreter) on the LP-MSPM0G3519, LP-MSPM0G3507 and LP-MSPM33C321A | Works | wasm3 runs a WebAssembly module on the LP-MSPM0G3519 and prints PASS on the serial line. | `ports/wasm3/README.md` |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Runs in part | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | `portability/boosterpacks/edumkii/RUN-LOG.md` |
| FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5 and the LP-MSPM0G3519 | Runs in part | FlashDB, CmBacktrace and letter-shell run unchanged on the LP-EM-CC2340R5 (51.2 kB image) and the LP-MSPM0G3519 (43.3 kB): FlashDB passes 9, 10 and 10 of 10 checks on the first and 10 of 10 in each of 3 runs on the second, CmBacktrace 8 of 8 three times on both. FlashDB lost the key being updated after a reset in 1 of 250 cuts on the CC2340R5 and in 2 of 1,030 on the LP-MSPM0G3519; the cause is open and the flash contents of both G3519 cases are kept. | `ports/armink-libs/README.md` |
| ZX Spectrum 48K (floooh/chips Z80 core) on the LP-MSPM0G3519 touch panel | Runs in part | A ZX Spectrum 48K runs on the LP-MSPM0G3519 touch panel, and its screen memory equals the host machine's after 400 frames. | `ports/zx-spectrum/README.md` |
<!-- ports:end -->

## Where the evidence lives

Start at `mspm0g3519/README.md`, then `mspm0g3519/FAQ.md` for each problem, `mspm0g3519/RESULTS-mspm0g3519.md` for numbers, and `data/results/mspm0g3519.csv` for every row. If this file gets something wrong on your board, correct the FAQ first.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-23. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- A running program leaves the factory region unreadable (all zeros) in a low-power state (`tools/frl/target.py`, 2026-10-24)
- frl flash refused with DEVICEID 0x00000000 while a low-power program was running; a retry after the program reset worked (`mspm0g3519/FAQ.md`, `mspm0g3519/AGENTS.md`, 2026-12-08)
- OpenOCD program failed with "auto_probe failed" while a watchdog image reset the chip every few seconds (`mspm0g3519/FAQ.md`, `mspm0g3519/AGENTS.md`, 2026-12-08)
- After a program asked for the ROM bootloader (a reset at the bootloader-entry level), every image flashed with the probe stayed silent: OpenOCD's reset run does not leave the bootloader (`docs/experiments/2026-12-11-mspm0-bsl-host-mac-linux.md`, `tools/bsl/logs/mspm0g3519/bsl-flash-run1.jsonl`, 2026-12-11)
- After the comparison timing image (a build whose clock set-up waits in SYSCFG_DL_SYSCTL_CLK_init) was loaded with DSLite, the program never left the clock wait, a later flash failed three times, and the probe read DEVICEID 0x00000000; frl identify and frl restore refused with FRL-E005. The DSLite restore then wrote and verified the backup, but after a hub-port power cycle the debug port stopped answering (DSLite: DAP Connection Error; OpenOCD: xds110 error -615) until the reset line was held through the probe for one DSLite connect (`docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20)
- After each set of timing images ran (FFT, then interrupt latency, 2026-12-20) the probe read DEVICEID 0x00000000 again and frl identify refused with FRL-E005; after the interrupt-latency set, frl restore ended with "Programming Failed" (FRL-E099) three times, each after a reconnect (`docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20)
- State "32 kHz crystal latched on": 32 kHz crystal latched on as the low-frequency clock: after any program switched LFCLK to the crystal (`DL_SYSCTL_setLFCLKSourceLFXT`), a reset by the reset line or a debugger leaves the internal low-frequency oscillator off, and every later image whose SysConfig clock set-up waits for it stops in `SYSCFG_DL_SYSCTL_CLK_init` (CLKSTATUS 0x400B0204 reads 0x22202650: LFXTGOOD set, LFOSCGOOD clear). Seen 2026-12-14 (reproduced), 2026-12-20, 2026-12-22 and 2026-12-23 (four CAN tasks of the regression bench silent). The board answers the debugger throughout (`ports/uart-update-g3519/logs/lfxt-repro.txt`, `mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`, `docs/research/bench-postmortem-2026-12-23.md`, 2026-12-23)
- After a Zephyr image that erases and writes its storage partition at every start (pull request 91500 flash test, 2026-12-31) ran and passed, frl restore ended with "Programming Failed" (FRL-E099, OpenOCD: Unknown Device ID[0x0], auto_probe failed), a second frl restore refused with FRL-E005 (DEVICEID 0x00000000), and a read of 0x41C40004 with the core halted gave 0; frl backup in between still read main flash twice, identical (`ports/zephyr-mspm0-flash-driver/logs/g3519/restore.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/recovery/ladder.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/restore-proof.txt`, 2026-12-31)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

**State: 32 kHz crystal latched on**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Software power-on reset over SWD: `python3 ports/uart-update-g3519/host/software_por.py --serial <probe serial>` (SYSCTL RESETLEVEL 0x400B0300 = 3, RESETCMD 0x400B0304 = 0xE4000001; writes no flash) (2 of 2: 2026-12-14 and 2026-12-23 (CLKSTATUS 0x22202650 to 0x22202A10; the four CAN tasks then passed unchanged). Needs pyserial. A reset-line reset, a system reset and BOOTRST do not clear it) | remote | proven | `ports/uart-update-g3519/logs/software-por.txt`, `mspm0g3519/bench/logs/recovery-2026-12-23/software-por.txt`, 2026-12-23 |

**State: not tied to one state**

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| OpenOCD reset halt, read, reset run (writes nothing) (the program runs again afterwards) | remote | proven | `tools/frl/target.py`, 2026-10-24 |
| DSLite -e -f -v restore of the saved image (OpenOCD could not probe the resetting chip) (restored the program, read back) | remote | proven | `mspm0g3519/FAQ.md`, 2026-12-08 |
| The bootloader's start application command: python3 tools/bsl/mspm0_bsl.py --port /dev/cu.usbmodem<probe serial>1 start (9,600 baud on the kit's USB serial port) (the start command at the end of each flash started the program, which answered on its console, in 3 of 3 runs; an NRST pulse or power cycle is the documented alternative, not tried) | remote | proven | `tools/bsl/logs/mspm0g3519/bsl-flash-run1.jsonl`, 2026-12-11 |
| Hold nRST through the probe, one DSLite connect while held, release: xds110reset -s <probe serial> -a assert, 2 s, DSLite memory read of 16 words (its "Connection to MSPM0 core failed" is expected), xds110reset -a deassert; tools/recovery/mspm0_reconnect.sh does it when the plain connect fails (OpenOCD read DPIDR 0x6BA02477 while held and after release (access ports: memory port AP0, power port AP4); DSLite then read main flash twice, equal to the backup, and frl identify passed; nothing written) | remote | proven | `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20 |
| tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial> (nothing written; the core is left halted at its reset vector), then the DSLite -e -f -v restore of the backup, then two DSLite memory reads compared with the backup (worked where frl restore had failed three times with Programming Failed; read back equal twice and frl identify passed) | remote | proven | `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20 |
| `tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial> <backup folder>` (reset line held through the probe for one DSLite connect, then the ladder writes main flash from the backup and reads it back) (1 of 1 on 2026-12-31: main flash read back equal to the backup (sha256 2d9d9140) and frl identify answered again. Slow: 512 kB written in 738 s at the ladder's 100 kHz SWD clock, so allow 15 minutes and never stop it. OpenOCD's checksum step printed a mismatch and its byte compare then verified all 512 kB) | remote | proven | `ports/zephyr-mspm0-flash-driver/logs/g3519/recovery/ladder.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3519/restore-proof.txt`, 2026-12-31 |

Do not: uhubctl power cycle of the kit's hub port (5 s) after the DSLite restore (the probe came back on USB, but the debug port then refused both DSLite (DAP Connection Error) and OpenOCD (-615); a reset pulse (xds110reset toggle) did not change that; `docs/research/g3519-lockup-2026-12-20.md`, 2026-12-20).

Restore: DSLite: dslite.sh --mode flash -e -f -v backup-flash.bin,0x0, then read back and compare. If the debug port stops answering afterwards, run tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial>; do not cycle the hub port. Regions: main flash. (`mspm0g3519/AGENTS.md`)

<!-- recovery:end -->
