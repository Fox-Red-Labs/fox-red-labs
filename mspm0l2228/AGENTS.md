# AI assistant notes for the TI LP-MSPM0L2228 LaunchPad development kit

The chip is a 32 MHz Cortex-M0+ with a segment LCD, AES and a battery-backed domain. The tools are the LP-MSPM0G3519's. DSLite (4.2 s) and xPack OpenOCD 0.12.0-7 (20.6 s) both flash it. Each line below comes from a run on one board, 2026-11-09.

Terms: [docs/vocab.md](../docs/vocab.md) and the [LP-MSPM0L2228 FAQ](FAQ.md). **SysConfig** is TI's pin and clock setup tool; **DSLite** is TI's command-line flasher; **NONMAIN** is the flash area that holds the chip's boot settings.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Paths below starting `mspm0l2228/` or `data/` are in the Fox Red Labs repository.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+, 32 MHz SYSOSC, MCLKCFG FLASHWAIT reads 2; 256 kB flash, 32 kB RAM; DEVICEID 0x1BB9F02F (`data/results/mspm0l2228.csv`) |
| LEDs | This board is Rev. A: silkscreen puts blue on PA16, red PB10, green PB9. TI's guide and gpio_toggle_output say blue is PA23 (Rev E; E2E thread 1497347), so blue may stay dark. The one-command run timed red PB10 to 150,150,150,900 ms; TI's example toggles PA23, PB10, PB9 and PA21 (USER_TEST) and the pin reads only showed outputs changing. After the restore the pin that toggled was PA0 (red LED LED3), not the green RGB pin TI's README names (`data/results/mspm0l2228.csv`, tests `time_to_blink`, `backup_restore`) |
| Serial | `/dev/cu.usbmodem<probe serial>1`, UART0 at 115200; silent for 5 s after plug-in (test `serial_idle`) |
| Probe | XDS110 serial <probe serial>, firmware 3.0.0.43 after an update (`FAQ.md`) |

## Start here

| Step | This board |
|---|---|
| Tools | MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1 (`mspm0l2228/README.md`) |
| Connect | Check `xdsdfu -e` first; DSLite refuses firmware 3.0.0.28 (`FAQ.md`) |
| Build TI's blink | `mspm0g3507/mcu-bench/sdk-common/sdkmake.sh gpio_toggle_output/ticlang`, 2.5 to 3.6 s (test `blink_build`) |
| Flash | `mspm0l2228/bench/dsflash.sh <image.out>` (DSLite `flash -e -f -v`), 4.2 to 4.8 s (test `blink_flash`) |
| Read a result | `mspm0l2228/bench/dsread.sh <address> <words>`; reads do not reset the chip and each takes about 2 s |
| Probe lock | Run every probe command under `python3 tools/frl/lock.py exec --serial <probe serial> --` |

## Rules this board taught

- A pad driven by a timer reads flat (0) through the GPIO data-in on this chip. The output is reaching the pad: measure it through a spare capture channel of the same timer (1,000 to 1,001 Hz at 24.9 and 74.9 percent and 4,004 Hz at 39.9 percent as asked; `portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/pwm-pad-2026-12-11/`). Capture shows timing, not voltage; use a scope for the level.
- The internal temperature sensor is ADC channel 29 on this part, not the 11 the other boards' layer used. With 11 the reading swings 2,970 to 3,700 counts; with 29 it reads 825 to 827 (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/vrefbuf-run1.log`; the failed series is in `vrefbuf-2026-12-11-first/`).
- Check a first blink with the output registers: GPIOA DOUT is 0x400A1280 and GPIOB DOUT is 0x400A3280. A read per 2 s shows that bits change, not the period (test `time_to_blink`).
- Build CoreMark with `mspm0l2228/bench/coremark/build.sh` and run it with `run.sh <opt> <wait> <run>`. A run of 1.5k iterations needs a 30 to 50 s wait before the read (test `coremark`).
- Expect 74.58 per second at -O3, not the 78.84 the LP-MSPM0G3519 gives at 32 MHz. Runs repeat exactly (test `coremark`).
- The timing test uses PB9 (the green LED) for the GPIO store, and interrupt 28 (AESADV) as the spare line (test `irq_latency`).
- Back up main flash and NONMAIN first. Restore with `DSLite flash -c <ccxml> -e -f -v mspm0l2228/data/shipped-main-flash.bin,0x0` (17 s) and read both regions back; NONMAIN stayed identical (test `backup_restore`).
- Never write NONMAIN (0x41C00000), and run no `bsl/`, `boot_manager/` or `flashctl_nonmain_memory_write` example. The sweep here only built examples (test `examples_built`).
- `./start.sh mspm0l2228 blink` is tested: backup, build 3.0 s, OpenOCD write and read-back 20.6 s, red LED PB10 timed, shipped image restored and read back identical, 41 s in all (test `time_to_blink`).
- TI's LCD example wrote LCD memory (LCDCTL0 0x181D); nobody looked at the glass (test `port_example_behavior`).

- An I2C call on an empty bus returns `HAL_TIMEOUT` after its timeout, never the no-acknowledge error; use a finite timeout, never `HAL_MAX_DELAY` (FAQ.md, `portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/kick-run1.log`, rows K6b and B6).
- ST's low-power, RTC and LCD calls run on this board through the HAL layer (`portability/shim/stm32hal_on_mspm0/`, `LOW-POWER.md`): RTC_A and the scratchpad keep the date and BKP_DR0 to DR6 across a software reset, a debugger reset and a flash (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-selftest-run1.log`, T10 and T11). Read the reset cause with `fr_pwr_reset_cause()`: the chip's register clears when read (0x1a debugger, 0x1d `NVIC_SystemReset`, 0xd the layer's boot reset after STANDBY).
- Use `%d` and `%x` in `printf`: `%u` and `%08x` print no digits in this C library (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-probe-run1.log`).
- LFXT works with `SYSCTL.LFCLKSource = "LFXT"` in SysConfig and nothing else; the RTC, the LCD and LFCLK timers then run in STOP and STANDBY (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-probe-run2.log`: STANDBY0 for 2 s counted 2 s on the RTC).
- Only tamper I/O 0 (PA7, J3 pin 5) and 1 are bonded; a loopback scan of all 16 saw events on those two (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-probe3-run1.log`).
- The RTC's 1 Hz interrupt comes before the seconds register moves; compare after the register changes (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-selftest-dev4.log` against `dev6`).
- A sleeping test image must wake by itself and wait 3 s after reset before it first sleeps; the layer enforces the 3 s (`FR_LP_BOOT_GUARD_MS`). A flash plus verify can take 30 s or more on a loaded Mac, so capture 60 s or more (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/st_rtc_alarm-run1.log` holds only the previous image's tail).
- Read the reset cause with `fr_pwr_reset_cause()`, never `DL_SYSCTL_getResetCause()`: the layer's start-up already read the register, so a second read gives 0 and a watchdog-reset test restarts for ever (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/selftest-run1.log`, 14 BOOT lines).
- A byte-by-byte SPI loop at divider 15 reads 0.80 Mbit/s although the wire runs at 1.01: the block idles 1.4 clock periods between frames; the SPI clock is the 32.3 MHz ULPCLK (`portability/shim/stm32hal_on_mspm0/CLOCKS.md`).
- littlefs v2.11.3 runs unmodified on the top 64 kB of main flash (0x30000 to 0x3FFFF): 1 kB erase, 8 B program with hardware ECC, the G3519 port's block device with a new base address; 199 of 200 boots mounted with every file whole after nRST resets at random moments; these are resets, not supply cuts (`ports/littlefs-mspm0l2228/logs/powerloss.log`).
- At 32 MHz a 4 kB littlefs write takes a median 68 ms and a CRC-checked read 14.5 ms (`ports/littlefs-mspm0l2228/logs/demo-runs.txt`).
- Starting a script that opens OpenOCD resets the board once, so a boot counter rises by 2 per script run (`ports/littlefs-mspm0l2228/logs/demo-runs.txt`).
- The LCD frame rate is 253.5 per second at 4-mux divided by the SysConfig frequency divider, counted from the module's frame-start flag against SysTick (63.5 per second at divider 4, 0.8 to 3.1 percent under 256 divided by the divider, whole-frame counts); static and 2-mux give the same counted rate, 3-mux 4/3 of it; the counted frame-start rate was the same with 1/4 bias and with the charge pump on, which says nothing about the pump running or the glass voltage (`ports/lcd-setup-mspm0l2228/logs/run1.txt`).
- Mux rate is LCDCTL0 bits 3 and 4 (0x05, 0x0d, 0x15, 0x1d for static to 4-mux), the divider is bits 11 to 15, 1/4 bias is LCDVCTL bit 1 (`ports/lcd-setup-mspm0l2228/logs/run1.txt`).
- SHUTDOWN was not run: the SDK's example wakes it from a pin only, and no pin can be driven without hands.
- STANDBY0 reads 3.1 µA and STANDBY1 2.6 µA, whole board on the probe's 3.3 V. If yours reads far more, look for: LED on (+3.9 to 4.4 mA), pending interrupt (+1.9), pin against a 2.2 k pull-up (+1.5), ADC repeating (+1.4), debugger since power-on (+1.4), policy never set (+1.24); the FAQ's STANDBY0 table has the smaller ones. Run 2026-12-31, macOS 26.5.1, TI Arm Clang 5.1.1.LTS, SDK 2.11.00.07, 3 captures each, base over 9, one board, three resistor controls within 1.9 % of Ohm's law (`docs/research/forum-queue/evidence/2026-12-31-mspm0-standby-causes/l2228/how.md`). SHUTDOWN current was not measured.
- Mbed TLS 3.6.8 (crypto only) runs on this board at 70.2 kB of flash and 14.7 kB of RAM with a 6 kB heap and a 3.5 kB stack; all 23 checks pass in each of 3 runs (`ports/mbedtls-mspm0/logs/ladder-heap6144-stdout.txt`, `ports/mbedtls-mspm0/logs/run3-stdout.txt`).
- Give Mbed TLS a heap of at least 6 kB: with 4 kB the elliptic-curve self-test, ECDSA and ECDH fail with `rc=-16` while the peak counter reads 2.6 kB (`ports/mbedtls-mspm0/logs/ladder-heap4096-stack3584-stdout.txt`).
- ECDSA P-256 signs in 664 ms and verifies in 2.32 s in software at `-Os`; `-O2` signs in 720 ms and the image grows from 70.2 kB to 106.1 kB (`ports/mbedtls-mspm0/logs/run1-summary.json`, `ports/mbedtls-mspm0/logs/O2-summary.json`).
- The crash-dump kit (`ports/crashdump-mspm0/`) ran here: 15 of 15 deliberate faults left a record with a good CRC after the software reset (reset cause 0x1d), faults 1 to 3 named to function and line 9 of 9 and the soft fault 3 of 3, and 15 of 15 records decoded with the flashed ELF and were refused against the L1306 build's ELF. The kit is 1.47 kB of flash and a 584-byte `.noinit` block (`ports/crashdump-mspm0/logs/final-mspm0l2228/SUMMARY.md`, `run-summary.txt`).
- Your own `HardFault_Handler` and `NMI_Handler` definitions replace the SDK's weak ones with no linker option: the kit defines both, and every fault in the run reached the kit's entry stub (`ports/crashdump-mspm0/logs/final-mspm0l2228/kit-size.txt`, section `.text.crashdump_entry`; `run-summary.txt`).
- The final run was flashed with `frl flash`: `OK: programmed and read back crashdump.out` in 21.8 s (`ports/crashdump-mspm0/logs/final-mspm0l2228/flash.txt`).

- Zephyr's flash write does not check that the cell is erased. A different pattern written onto a programmed word returns 0 and the word reads all zero bits; erase the sector first. Cause: driver does not check the cell (`ports/zephyr-mspm0-flash-driver/logs/g3507/boundary.txt`, `ports/zephyr-mspm0-flash-driver/logs/g3507/second-way-openocd-read.txt`).
- Pull request 91500's board files choose the MCUboot slot at 0x8000 as the code partition; the runs here drop it with `ports/zephyr-mspm0-flash-driver/overlays/nocode.overlay`.
- Zephyr's proposed native DMA driver (pull request 118085, head 53934da8a on main 1f784729c) passes its five `tests/drivers/dma` tests in 3 of 3 captures each (2026-12-14, `ports/zephyr-mspm-open-prs/logs/l2228/dma-*.txt`).
- Zephyr's proposed frequency counter (pull request 128159) measures MCLK at 32,303,104 to 32,305,152 Hz in 3 captures against the board file's 32 MHz; the reference is LFCLK, whose accuracy was not measured (2026-12-14, `ports/zephyr-mspm-open-prs/logs/l2228/fcc.txt`).
- Short pulses (about 9 µs) do not reliably wake STOP2 or STANDBY0, and no pulse up to 30 ms wakes STANDBY1, until `DL_GPIO_enableFastWakePins` is set for the pin; then 720 of 720 woke it. TIMG12 is in PD0 on this chip and keeps its registers through STANDBY, unlike on the G3507 and G3519 (`docs/research/forum-queue/evidence/2026-12-31-embassy-7513/how.md`, `docs/research/forum-queue/evidence/2026-12-31-zephyr-122127/how.md`).
<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-07. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- after a flash tool was cut off mid-call, OpenOCD and DSLite both report Examination failed (-6311): the debug port answers (DPIDR 0x6ba02477) but the memory access port (AP0) is absent, while the power access port (AP4) is reachable. The flash was intact and the firmware valid; reset state was not captured, a reset line left held is the likely cause (`tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| tools/recovery/mspm0_recover.sh mspm0l2228 <serial> [backup folder]: release nRST, wait-for-debug hold through the power access port (AP4), halt at the first instruction, then program the backup's main flash and read it back (AP0 came up, core halted at the reset vector; 256 kB written at 100 kHz in about 520 s, read-back equal to the backup; nothing erased beyond the programmed sectors, NONMAIN not written) | remote | proven | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |

<details>
<summary>Also tried, did not work (2)</summary>

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| xds110reset -s <serial> -a toggle -d 200 (still Examination failed at 2500, 1000 and 100 kHz) | remote | failed | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |
| uhubctl power-off of only the board's hub port for 32 s (the probe came back, the memory port did not) | remote | failed | `tools/recovery/mspm0_recover.sh`, `mspm0l2228/FAQ.md`, 2026-12-07 |

</details>

Restore: frl restore <backup folder> --probe <probe serial>, or DSLite flash -c mspm0l2228/MSPM0L2228_PROBE019.ccxml -e -f -v mspm0l2228/data/shipped-main-flash.bin,0x0; read back and compare. Regions: main flash (256 kB); NONMAIN read only, never written. (`data/results/mspm0l2228.csv`)

<!-- recovery:end -->

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| Berry 1.1.0 on the LP-MSPM0L2228 | Works | Berry 1.1.0 (the language inside Tasmota) gives a line-editing prompt and a board module on the LP-MSPM0L2228's serial port: 126.3 kB of flash, 23.5 kB of the 26.0 kB heap free after start, fib(25) in 8.29 s, 32 of 32 prompt and board checks in each of 3 runs, 42 of Berry's 58 own tests identical to the Mac build. | `ports/berry/README.md` |
| Crash-dump kit for Cortex-M0+ and Cortex-M33: five boards, LP-MSPM0C1104 to LP-AM13E230 | Works | An open crash-dump kit for Cortex-M0+ and Cortex-M33: on a HardFault it saves the stacked frame, r4 to r11, both stack pointers and the top stack words into .noinit RAM and resets; a Mac decoder names the function and line from the ELF and refuses an ELF that is not the build that crashed. On the Cortex-M33 boards LP-MSPM33C321A and LP-AM13E230 the record also holds the reason, and stack overflows are named: 12 kinds of fault, 36 of 36 named on each in 3 runs. On three Cortex-M0+ boards, 3 runs each: records kept 15 of 15 on the LP-MSPM0L2228 and 18 of 18 on the LP-MSPM0L1306 and LP-MSPM0C1104, null call, unaligned load and undefined instruction named 9 of 9 on each, wrong ELF refused every time. Cortex-M0+ size: 1.47 kB of flash and 584 bytes of RAM (392 bytes in the small build for 1 kB parts). | `ports/crashdump-mspm0/README.md` |
| JPEGDEC JPEG decoder on the LP-MSPM0L2228 | Works | JPEGDEC 1.8.5 (bitbank2/JPEGDEC, unmodified) decodes baseline, 4:4:4, greyscale and restart-marker JPEGs on the LP-MSPM0L2228 at full size, 1/2, 1/4 and 1/8 with pixels identical to a Mac build in 62 configurations: 17.5 kB of decoder state, 19.7 kB of 32 kB RAM, 208 kB of flash with 151 kB of test pictures, a 640x480 picture in 2.03 s at 32 MHz, 64 of 64 checks in each of 3 runs. | `ports/jpegdec/README.md` |
| Kilo text editor on the LP-MSPM0L2228 | Works | Kilo (antirez/kilo, one C file) edits a file from a terminal on the LP-MSPM0L2228's serial port: 26.9 kB of flash, a 4 kB RAM file, files up to 3.3 to 4.0 kB, 59 of 59 host checks in each of 3 runs, and 'Out of memory' reported at the heap limit with the editor still running. | `ports/kilo/README.md` |
| LCD set-up matrix on the LP-MSPM0L2228: mux rate, divider, bias and charge pump against registers and frame rate | Works | On the LP-MSPM0L2228 the LCD frame rate halves with each doubling of the divider (253.5 to 15.5 frames per second at 4-mux) and is the same with 1/4 bias and with the charge pump on (counted frame-start flag only); registers read back as written in 3 identical runs. Glass look and voltage not checked. | `ports/lcd-setup-mspm0l2228/README.md` |
| littlefs file system that survives a reset during a write, on the LP-MSPM0L2228's internal flash | Works | littlefs v2.11.3 runs unmodified on the LP-MSPM0L2228's internal flash: 199 of 200 boots after random nRST resets mounted with every file whole (one boot counter ran one ahead of the last READY seen, not explained and not seen again in 300 more resets); an earlier run stopped at 170 of 170 clean when the debug probe left USB. | `ports/littlefs-mspm0l2228/README.md` |
| Mbed TLS 3.6.8 on the LP-MSPM0L2228 | Works | Mbed TLS 3.6.8, unmodified and trimmed to crypto only, runs on the LP-MSPM0L2228: 70.2 kB of flash, 101 self-test passes and 23 of 23 checks in each of 3 runs, SHA-256 of 1 kB in 6.1 ms, ECDSA P-256 sign 664 ms and verify 2.32 s, random numbers from the chip's TRNG. | `ports/mbedtls-mspm0/README.md` |
| mruby/c 4.0.0 on the LP-MSPM0L2228 | Works | mruby/c 4.0.0 (the small Ruby VM) runs Ruby programs compiled on the Mac on the LP-MSPM0L2228's serial port, linked into flash or loaded into RAM: 100.2 kB of flash, 21.2 kB VM pool inside 32 kB of RAM, fib(25) in 17.3 s, 21 of 21 test programs (437 of 437 lines) identical to the Mac build of the same VM and 13 of 13 board checks in each of 3 runs. | `ports/mrubyc/README.md` |
| ST's STM32 HAL on TI boards through one porting layer: MSPM0, MSPM33 and the layer's other targets | Works | ST's HAL and LL calls run on six more TI boards through one layer: ST's own example programs ran with no source line changed on the LP-MSPM0G3519, G5187, L2228, L1306, C1104 and LP-MSPM33C321A, each board's self-test passes in 3 logs and again on the merged layer (23, 36, 23, 15, 14 and 15 checks). | `portability/shim/stm32hal_on_mspm0/README.md` |
| Zephyr's proposed MSPM0 flash driver, tested on four LaunchPad kits | Works | The flash driver of open Zephyr pull request 91500 erases, writes and reads correctly on the LP-MSPM0G3507, LP-MSPM0L2228 and LP-MSPM0L1306, and the MSPM33 commits of pull request 127578 do the same on the LP-MSPM33C321A, each over 3 resets. On all four, writing a different pattern onto a word that already holds data returns 0 and leaves the word at all zero bits; the driver does not check for an erased word, so erase the sector first. | `ports/zephyr-mspm0-flash-driver/README.md` |
| Zork I (mojozork Z-machine interpreter) on the LP-MSPM0L2228 | Works | mojozork plays Zork I from flash on the LP-MSPM0L2228: 108.5 kB of flash (story 84.8 kB), 22.9 kB of RAM, a 376-command walkthrough with 0 differing lines against the unmodified interpreter on a Mac in each of 3 runs, 34 ms a command, 72,356 Z-machine instructions a second; score and moves go to the segment LCD (read back from its registers; the glass was not watched). | `ports/zork/README.md` |
<!-- ports:end -->
