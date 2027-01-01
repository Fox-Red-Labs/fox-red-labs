# What goes wrong on the TI LP-AM243 LaunchPad development kit from a Mac, and how do you fix it?

Checked 2026-11-08 with MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and CCStudio 21.0.1 on an Intel Mac, probe firmware 3.0.0.15. Each answer starts with the fix and names what caused it.

**What caused it**, one tag per answer: Our mistake, Setup or handling, TI example default, Tool or docs, Chip limit, Third-party behavior, Unknown.

## Power and connecting

### DSLite lists the cores but every connect fails with error -1170 at CS_DAP_0, and a red LED is on. What is wrong?

Give the board a 5 V, 3 A USB-C charger of its own, then unplug and replug the micro-B debug cable. The red LED is LD9, the power-error light. The board does not use USB PD: it reads the charger's current advertisement on the USB-C CC pins and turns on its 5 V rail only at 3 A (TI user guide SPRUJ12F section 3.1). Some dual-port chargers drop each port to 1.5 A when both are in use. The probe has its own supply, so it still answers while the chip has no power. LD9 off and LD7, LD6 and LD8 on mean the rails are up. Seen 2026-11-05 on a shared dual-port 65 W charger; the fix with a single 3 A source is not yet confirmed here. Seen again on 2026-12-08 night with the probe in Runtime mode (firmware 3.0.0.43): `DSLite memory` failed at `CS_DAP_0` with -1170 and the console stayed silent, after RAM loads had worked earlier the same day; no wire or cable was touched from the Mac.

### Do I have to change the boot switches to load a program?

No. Run `/Applications/ti/ccs2101/ccs/scripting/run.sh am243x/tools/ram_run.js <image.out>` with the board as it came. It writes the program to RAM and starts it, and flash is left alone, so a power-cycle returns the board to its shipped firmware. TI's documented route is debug boot: SW4 switches 1 to 4 ON and 5 to 8 OFF, then a power-cycle. CCS's `memory.loadProgram` call hangs in the shipped mode, which is why the script writes the program's segments straight to RAM instead.

### Zephyr stops with "Synchronous External Abort" and a faulting instruction in `slice_reset`. What is wrong?

Start it with `AM243X_BARE=1 am243x/tools/ram_capture.py <zephyr.elf> <log>`. `lp_am243` images set up no memory protection or cache of their own: they expect TI's bootloader to have done it. Without it the first exclusive load on on-chip RAM faults. The stub in `ram_run.js` sets those up first, and blinky then toggles repeatedly on the console (interval not timed) with no flash or switch change.

### A program prints nothing after another one ran, and the debugger finds it in `HwiP_irq_handler_c`. Why?

Load it with `am243x/tools/ram_run.js`, which clears this first. A reset of the core leaves TIMER8 and the interrupt controller as the last program set them. When that timer's match interrupt stays on, TI's SDK clears only the overflow bit, so the handler runs forever. Zephyr's timer driver leaves it this way.

### CCStudio scripting stops with `Module Closed`. What do I do?

Run the script again. If it keeps failing, wait until other debug sessions on the computer have finished, then run it. Nothing reaches the board when this happens. Suspected: another debug session on the computer is starting or stopping; the cause is not isolated. `ports/ethercat-am243/host/run_one.py` retries it up to 15 times per step. In one run the debugger reset failed all 15 tries over 115 s and the RAM load passed after 7 more; the log prints this as "scripting host busy" (`ports/ethercat-am243/logs/dev-load-0.txt`).

## Building

### The bootloader examples stop in SysConfig with "Cannot read properties of undefined (reading 'configurables')". How do I build them?

Install SysConfig 1.27.0 beside the newer one and build with `SYSCFG_PATH=/Applications/ti/sysconfig_1.27.0`. The SDK's `imports.mak` names 1.27.0. With 1.28.0 and CCStudio's 1.28.1, `sbl_null`, `sbl_uart`, `sbl_uart_uniflash`, `sbl_ospi` and `ospi_flash_diag` fail on the flash module; with 1.27.0 all five build. The macOS installer runs unattended: `installbuilder.sh --mode unattended --prefix /Applications/ti/sysconfig_1.27.0`. Checked 2026-11-05.

<!-- recovery:start -->
## When the board stops answering

Checked 2027-01-01. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- DSLite -1170 at CS_DAP_0 with a silent console: the SoC had no power (supply and replug); not yet resolved (`am243x/FAQ.md`, `am243x/AGENTS.md`, 2026-12-08)
- sbl_ospi with a .out or unsigned .mcelf at 0x80000 stays silent in a device manager call, and a RAM load over the debugger then does not run (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/c-after-flasher-try1.txt`, `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/e-after-flasher-try1.txt`, 2026-12-31)
- a PRU XFR2VBUS read left outstanding (PRU_ICSSG0 at 250 MHz with CORE_SYNC 0) and the module then reconfigured: every connect to R5F core 0 fails with -2062, and a System Reset through R5F cannot be issued (`docs/research/forum-queue/evidence/2027-01-01-pru-simulator-157-reply2/logs/recovery.txt`, 2027-01-01)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Debugger System Reset and a halt attempt in the SBL before it reads the application, then load again (worked after both silent cases; the breakpoint mostly timed out) | remote | proven | `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/how.md`, `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/tools/recover.sh`, `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/c-recover.txt`, 2026-12-31 |
| Debugger System Reset issued through the M4F core (recover_m4_sysreset.js), then the usual am243x/tools/sysreset.js (one occurrence) | remote | proven | `docs/research/forum-queue/evidence/2027-01-01-pru-simulator-157-reply2/logs/recovery.txt`, `docs/research/forum-queue/evidence/2027-01-01-pru-simulator-157-reply2/test/recover_m4_sysreset.js`, 2027-01-01 |

<!-- recovery:end -->

## Booting from flash

Terms: **SBL** is TI's secondary bootloader at flash offset 0x0, here `sbl_ospi`. **DMSC** is the chip's system-firmware core, whose version the SBL prints. **PHY tuning data** is a test pattern that the flash driver reads to set its timing. **XMODEM** is a serial file transfer. **HS-FS** is the chip's security state as the kit ships. **OSPI** is TI's name for the chip's flash interface; the flash on this kit is quad SPI. **`.mcelf`** is TI's boot image format, and `.mcelf.hs_fs` is the signed one. The **device manager** is the system firmware on the DMSC core.

### The LP-AM243 does not boot from OSPI flash: `Some tests have failed!!`, `PHY enabling failed` or nothing on the console. What is wrong?

| What the console shows | What is wrong | Fix |
|---|---|---|
| `ERROR: Flash_norOspiPhyTune:1570: Flash_norOspiPhyTune : PHY enabling failed!!! Continuing without PHY...`, then `FLASH open failed for instance 0` and `ASSERT`, with no DMSC lines | The PHY tuning data is not in the flash | Keep `--operation=flash-phy-tuning-data` in the flash configuration |
| DMSC version lines, then `Some tests have failed!!` | No application at 0x80000: nothing there, or the application at 0x100000 | Flash the application at offset 0x80000, or at the offset your SBL is built for |
| DMSC version lines, then `Some tests have failed!!` | A raw binary made with `tiarmobjcopy -O binary -R .vectors` is at 0x80000 | Flash the signed `.mcelf.hs_fs` |
| DMSC version lines, then nothing for 20 s | The compiler's `.out`, or the unsigned `.mcelf`, is at 0x80000 | Flash the signed `.mcelf.hs_fs` |
| `Starting NULL Bootloader ...`, DMSC lines, then `All done, reseting self ...` | `sbl_null` is at 0x0 where `sbl_ospi` belongs; the application does not start | Flash `sbl_ospi` at 0x0 |
| Only `CCCC...` | `sbl_uart` is at 0x0 and is waiting for an image over XMODEM | Flash `sbl_ospi` at 0x0 |
| A `BOOTLOADER_PROFILE` table, `Image loading done, switching to application ...` | The boot worked | Look in the application |

 Read the console from reset: `/dev/cu.usbmodem<probe serial>1` at 115200 baud. A good boot with `sbl_ospi` prints the DMSC version lines, then nothing until the SBL has loaded the application.

In TI's `tools/boot/sbl_prebuilt/am243x-lp/default_sbl_ospi.cfg`, keep the `--flash-writer` line and these three, with your own application path in the last one. Remove the example's `.mcelf_xip` line if your application has no XIP part (code that runs from flash).

```
--operation=flash-phy-tuning-data
--file=sbl_prebuilt/am243x-lp/sbl_ospi.release.hs_fs.tiimage --operation=flash --flash-offset=0x0
--file=<your app>.release.mcelf.hs_fs --operation=flash --flash-offset=0x80000
```

TI's flasher takes that file from the SDK's `tools/boot` folder, with the board in UART boot mode, SW4 positions 1 to 7 at `1110000` (1 is ON). This command was not run here, so its output is not shown:

```
python3 uart_uniflash.py -p <console port> --cfg=sbl_prebuilt/am243x-lp/default_sbl_ospi.cfg
```

Each cause was made on purpose on one LP-AM243 as shipped, in QSPI boot, on 2026-12-31: MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, CCStudio 21.0.1, Python 3.13 with pyserial 3.5, on an Intel Mac. Every boot was a debugger System Reset with 20 s of console capture. The missing tuning data showed its lines in 6 of 6 boots and each other failure in 3 of 3. The working set, `sbl_ospi`, tuning data and signed `hello_world`, booted 6 of 6. The flash was written by a RAM program making the flash driver's calls, not by TI's UART flash tool.

Not run: wrong boot-mode switches (SW4), an image the boot ROM rejects, a power cycle, TI's `sbl_ospi` for the AM243x EVM, and an application with an XIP part. Logs: `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/`.

### A missing application and a wrong flash offset print the same `Some tests have failed!!`. How do you tell them apart?

Check which offset you flashed, or compare the flash at 0x80000 with your file using TI's `--operation=flashverify`. The console output of the two cases was the same, byte for byte. `flashverify` was not run here. Logs: `a-no-app-boot1.txt` and `b-app-at-100000-boot1.txt` in `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/`.

### After a silent boot, a RAM load over the debugger does not run. What do you do?

Run `am243x/tools/halt_in_sbl.js` from the repo folder, then load your program again. The script does a debugger System Reset and tries to stop the SBL at `Bootloader_parseAndLoadMultiCoreELF`, before it reads the application.

```
REPO="$PWD" FRL_PROBE=<probe serial> FRL_BP=<address> /Applications/ti/ccs2101/ccs/scripting/run.sh am243x/tools/halt_in_sbl.js
```

Get the address by running TI Arm Clang's `tiarmnm` on your `sbl_ospi` `.out` and finding that function; it was `0x700058fc` in this build. `FRL_HALTED pc` followed by your address, here `700058fc`, means the core stopped at the breakpoint. Any other value, or an `FRL_run:` line, means it did not. The breakpoint mostly timed out here. Load your program either way: loads worked afterwards on both occasions. This followed the two silent cases, a `.out` or an unsigned `.mcelf` at 0x80000, where the R5F stayed at one address inside a call to the device manager and a load printed only the SBL's own lines. TI's route, UART boot with SW4 moved, was not run. Notes: `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/how.md`.

## Console, flash and SDK

### The console stays empty after a load. Which port is it, and when do I open it?

Open `/dev/cu.usbmodem<serial>1` (list them with `ls /dev/cu.usbmodem*`; the XDS110's second port, 115200 baud) before the load, or use `python3 am243x/tools/ram_capture.py <image.out> <log>`, which does both in order. A program that prints its result once at start is missed by a reader that opens the port later (`am243x/tools/capload.py` exists for this reason). In the SDK sweep, 7 of 121 loaded examples printed nothing in 30 s (`am243x/SWEEP.md`); most examples there need wires, a BoosterPack or a network, so silence usually means that, not a fault.

### Which SDK examples erase flash or burn fuses?

`ospi_flash_diag` erases the first flash block: its source calls `OSPI_norFlashErase`. Do not run it on a board whose flash matters. Do not run any OTP key writer: it burns fuses and cannot be undone (TI user guide SPRUJ12F section 2.6). Neither was run here. Do not flash TI's `sbl_ospi` for the `am243x-evm` to the LaunchPad: its flash setup can write the nonvolatile CFR3 register, `Flash_quirkSpansionUNHYSADisable` in `flash_nor_ospi.c`, which a flash backup does not undo. That was read in the source, not run. A RAM load with `am243x/tools/ram_run.js` writes no flash.

### Why does the flash backup repeat every 16 MiB?

The debugger's window onto the flash at `0x60000000` repeats every 16 MiB, so a backup read through it proves the first 16 MiB of the 64 MiB part only. In the backup of 2026-12-05 (read twice, both reads equal) the slices at 16, 32 and 48 MiB equal each other and equal the first slice except its first four bytes, which read 0xFF; a read of the flash itself at 16 MiB through the flash controller returned only 0xFF (`am243x/bench/logs/backup-window-repeat-2026-12-08.txt`). After a debugger System Reset the window can read one value throughout (suspected: nothing has mapped it), and `am243x/tools/flash_backup.sh` refuses such a read. Sector CRC-32s from the flash driver compare contents but are not a backup. The erase and program test of the ST QSPI layer touched only the SDK's example block at offset 0x200000, which read 0xFF again afterwards.

### How do I get the SDK on a Mac?

TI ships MCU+ SDK for AM243x 12.01.00.33 as a Linux `.run` and a Windows `.exe`, with no Mac installer. Run the Linux installer in an amd64 Linux container, then copy the folder to `~/ti`; the result builds with CCStudio 21.0.1 and TI Arm Clang 4.0.4.LTS on an Intel Mac (673 MB installed, 777 MB after a build). An Apple Silicon Mac was not tried.

### How do I make my program survive a power cycle?

This page's route does not: a RAM load is gone after a power cycle, which returns the board to the firmware in its flash. TI's route is a bootloader (`sbl_ospi`) in the flash with the application at offset 0x80000: see [Booting from flash](#booting-from-flash). That booted `hello_world` after a debugger System Reset on 2026-12-31; a power cycle was not tried.

### Why is a pin I toggle from C slow, and does the AM243 run Linux?

A GPIO store takes 147 cycles (0.184 us) on an R5F core here against 10.02 cycles on the AM263P (`gpio_toggle` rows). A PRU core writes its output register in 5.3 ns (`pru_toggle_ns`), by its own cycle counter; no scope has seen the pin. The AM2434 in this ALX package has no DDR (SPRSP65J Table 4-1), so there is no room for Linux here; the R5F cores run bare-metal, FreeRTOS or Zephyr.

### Why is CoreMark 2,931 here when TI's page lists 3,015.63?

Our number is TI's own example, -O3, code in OCSRAM, three runs, with the clock checked against the Mac's at 799.98 MHz (`data/results/am243x.csv` row `coremark` `ti-port-o3-ocsram`). The cause of the 2.8% gap is not isolated. TI Arm Clang 5.1.1, the copy inside CCStudio, scores 3,151 on the same source.

### Does an RTOS other than the SDK's run on the AM243?

NuttX 13.1.1 reaches its shell and runs all 30 `ostest` sections in 3 of 3 runs on one R5F core, loaded into RAM. NuttX had no AM243x support, so the port is an overlay on the AM67 layer; build errors on a Mac (`kconfig-tweak: command not found`, `flock: command not found`) and the other questions are answered in `ports/nuttx-am243/README.md`, section Questions.

## PRU edge capture and upstream Zephyr tests

### TX_PRU firmware writes CTPPR0 or the cycle counter through C11, and its own registers do not change. Why?

On TX_PRU0 and TX_PRU1, C11 points at the control block of PRU0 or PRU1 in the same slice, so the write lands in that core. CTPPR0 was the register tested; the cycle counter is in the same block. Reach the TX_PRU's own control block by address: `0x25000` for TX_PRU0 and `0x25800` for TX_PRU1. C10 is the same kind of entry: it points at the PRU core's task manager block, and the TX_PRU's own is at `0x2A400` or `0x2A500`. C22 points at the slice's RAT block (`0x8000` or `0x9000`), as on the PRU cores. Read from the constant table debug registers and by writing through C11, 3 loads of 3 passes on ICSSG0, 2026-12-31. The technical reference manual's constant table (SPRUIM2K, Table 6-65) has no TX_PRU rows (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-157/how.md`).

### The PRU executes `slp` and never wakes. Why?

Use `slp 1`, and set the bit you wait on (30 or 31) in the core's `PRU_WAKEUP_EN` register first. `slp 0` has no wake events (TI's PRU assembly guide, SPRUIJ2): on an LP-AM243 (2026-12-31) it was still asleep after 20 ms with the wake bit set and R31 bit 30 high, in 9 of 9 runs. To free a core stuck in `slp 0`, clear bit 2 of its `CONTROL` register from another core, or reset it. Check for the event after waking: with only bit 31 enabled, `slp 1` woke within 1 µs with no event there, cause not found (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-135/how.md`).

### I clear the PRU's IEP compare event in the interrupt controller and it comes straight back. Why?

Clear the compare flag in the IEP's `CMP_STATUS` register first, then clear event 7 in the interrupt controller. Event 7 is a level: it stays set while a compare flag is set (measured with compare 1). After an event write through R31, wait 5 instructions before you read R31 bit 30; after a clear in the interrupt controller, wait 2 (LP-AM243, 200 MHz, 9 of 9 runs, 2026-12-31, `docs/research/forum-queue/evidence/2026-12-31-pru-simulator-135/how.md`).

### How many cycles does a PRU load or store take?

In the PRU's own data RAMs and shared RAM, a read (`LBBO`, `LBCO`) takes 2 cycles plus 1 for each 4 bytes, and a write (`SBBO`, `SBCO`) takes 1 cycle plus 1 for each 4 bytes, counting a part of 4 as 4. Measured on an LP-AM243 (PRU0, 1 to 124 bytes, core clock 200 MHz, 2026-12-31):

| Access | Cycles |
|---|---|
| RAM read, 4 / 32 / 124 bytes | 3 / 10 / 33 |
| RAM write, 4 / 32 / 124 bytes | 2 / 9 / 32 |
| IEP timer read, IEP on its own clock (the reset setting) | 11 |
| IEP timer read, IEP on the PRU core clock (`IEPCLK` = 1) | 3 |
| Interrupt controller read / write | 3 / 2 |
| On-chip MSRAM read, 4 / 32 bytes, median (ICSSG1; ICSSG0 took 25 / 34) | 24 / 33 |

With the core at 333 MHz, the IEP read on its own clock took 13 to 15 cycles and the MSRAM medians were 30 and 42. PRU RAM, interrupt controller and IEP-on-core-clock accesses took the same time on every pass, as long as no other core used the same RAM. A 4-byte shared RAM read went from 3 cycles to a median of 16 and a maximum of 33 while PRU1 read 124-byte blocks in a loop. Keep data with a hard deadline in a RAM the other cores leave alone, or have another PRU read it 4 bytes at a time: with PRU1 doing that, the read stayed at 3 (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-97/how.md`).

### Every PRU core waits forever on a hardware spinlock after I reset or reload one core. Why?

The core you reset still holds the lock. Disabling or resetting a PRU core does not free a lock it had taken. Free it before the next run: the same core can release it after a reload, or another ICSSG core can (flag number in `R1.b0`, `XOUT 0x90, &r1.b3, 1`), because the hardware does not check who owns it. For the same reason, release only flags your own code took. Seen with flags held by PRU0 on ICSSG0: RTU_PRU0 and PRU1 released them, and after PRU0 was reset RTU_PRU0 still read "not free", 3 loads, 2026-12-29 (`docs/research/forum-queue/evidence/2026-12-29-other-pru-simulator-152/how.md`, `docs/research/forum-queue/evidence/2026-12-29-other-open-pru-142/how.md`).

### The SUM32 accelerator returns 0 and the sum is lost

Put at least 3 NOPs between the last SUM32 `XOUT` (47 on PRU0/1, 39 on RTU_PRU0/1) and the `XIN 2`. The reference manual (SPRUIM2K, 6.4.6.2.6) asks for 3. With 0 or 1 the read gives 0 and still clears the sum; 2 was enough on PRU0 and RTU_PRU0 here, 3 loads of 3 passes, 2026-12-29 (`docs/research/forum-queue/evidence/2026-12-29-other-pru-simulator-152/how.md`).

### The PRU capture logs 0 events, or the generator stops after two rows with the pin high. What is wrong?

For 0 events, set the pad PRG0_PRU0_GPO16 to mux mode 0 with its input buffer on; for a generator that stops, keep the status words above 0x10100 in shared RAM. With the pad in GPIO mode or the input buffer off the capture sees 0 events (control runs); GPM_BIDI is not needed. A status word at 0x10020 sat inside the pulse table and stopped the generator after two rows (`docs/experiments/2026-12-20-am243-pru-edgecap.md`).

### Every period reads 1 cycle short, or widths read 2 cycles short now and then. Why?

Add K+1 in the falling-edge handler, and keep the host from reading PRU shared RAM during a capture. The falling handler has one more instruction (`qba lo`) than the rising one, so a period read -1 cycle at every width until `add r5, r5, K+1` (9000 of 9000 intervals then within -1 to +1). Widths of 98 and 9,998 came from R5F reads of shared RAM during the capture: 0 of 70,000 widths off with the host asleep, 13 with a read every 10 us, 17 reading back to back.

### Zephyr's `uart_basic_api` fails `test_poll_out_blocking` and `counter_basic_api` fails its first assert. Is the board broken?

No. `uart_poll_out` returns in 1 us once the byte is in the FIFO, where the test wants 60 us or more. The board has no counter device, so the counter test fails its first assert (it only seemed to build earlier because it compiled empty). Logs in `am243x/bench/zephyr-upstream-tests/2026-12-20/`.

### Zephyr's `k_uptime_get()` falls behind real time on the R5F. Is the crystal off?

The system timer driver loses time, whatever the crystal does. `drivers/timer/ti_dmtimer.c` in Zephyr's main branch (tested at commit 785a80703647; the driver was unchanged on 2026-12-29) drops the part of a tick left over at each timer interrupt, so uptime runs slow by an amount that depends on the load:

| Load on the LP-AM243 | Main branch | Pull request 129011 |
|---|---|---|
| 1 s sleeps, 60 s | 0.36 ms slow | on time |
| Short busy waits and 1 ms sleeps, 60 s | 2.5 s slow (4.2%) | on time |
| 1 ms periodic `k_timer`, 30 s | 53 ms slow (0.18%) | on time |

[Pull request 129011](https://github.com/zephyrproject-rtos/zephyr/pull/129011) fixes it and was still open on 2026-12-29. To use it before it is merged, run this in the `zephyr` folder of a current main tree, then rebuild:

```sh
curl -L https://github.com/zephyrproject-rtos/zephyr/pull/129011.diff | git apply
```

The reference was a second timer on the same 25 MHz oscillator, 3 runs each with the same result, built with GCC 14.3.0; the pull request was run at its own head, d4dbbd44283a.

### In Zephyr, disabling one mailbox channel stops the others, or the core hangs after enabling a channel. Why?

The mailbox driver turns off the whole interrupt line when any one channel is disabled. In `drivers/mbox/mbox_ti_omap.c` on Zephyr's main branch (tested at commit 0517b3e2c55d; the driver was unchanged on 2026-12-29), `mbox_set_enabled_dt(&ch, false)` on one channel leaves the other channels without callbacks. If a message then waits on the disabled channel when another channel is enabled, the interrupt fires without end. [Pull request 130643](https://github.com/zephyrproject-rtos/zephyr/pull/130643) fixes both in 3 of 3 runs at head 8713cc298a06 and was still open on 2026-12-29. Apply it the same way, alone or after the one above:

```sh
curl -L https://github.com/zephyrproject-rtos/zephyr/pull/130643.diff | git apply
```

Without the patch, leave channels enabled and ignore messages in the callback.

### PWM or ADC says "device is not ready", or the ADC test stops at `Synchronous External Abort @ 0x28001040`. What is wrong?

For "device is not ready", name one pad in a default pinctrl state in the board overlay (the PWM test then passes 3 of 3). The ADC abort means the ADC has no power: the driver never asks for its power domain. The fix is a change to `adc_ti_am335x.c`: define the device with `PM_DEVICE_DT_INST_DEFINE` and a PM action, and call `pm_device_runtime_enable()` and `pm_device_runtime_get()` in its init. It also needs `CONFIG_POWER_DOMAIN=y`, `CONFIG_PM_DEVICE=y` and `CONFIG_PM_DEVICE_RUNTIME=y`, and in the overlay `power-domains = <&adc0_pd>` on `&main_adc0` with `&dmsc` and `&secure_proxy_main` set to `okay`. With the change on Zephyr main ccd07d00e190 the board boots and the asynchronous test passes; on top of the driver rework in Zephyr pull request 127405, `adc_api` gives 7 pass and 1 skip (3 of 3, nothing connected to the inputs).

### Zephyr prints nothing after I set `CONFIG_POWER_DOMAIN=y`. Why?

Set `CONFIG_PM_DEVICE=y` and `CONFIG_PM_DEVICE_RUNTIME=y` as well. On its own the option makes Zephyr turn on every power domain before the driver that talks to the device manager has started, and the core faults before the console is up (3 of 3). If the build stops with `undefined reference to tisci_cmd_get_device`, set `&dmsc` and `&secure_proxy_main` to `okay` in the overlay.

### Zephyr's interrupt-driven UART transmit loses most of a long message. Why?

The `ns16550` driver writes a full 64 bytes at every transmit interrupt, but the interrupt arrives when only 8 are free. Until the fix in Zephyr pull request 127279 is merged, build with that change, or send with `uart_poll_out()`, which lost nothing. With 4 KiB sent from the interrupt handler at 115200 baud, 568 bytes arrived on main (5a8ad247450) and all of them with the change (67b91cd595ae), 3 RAM loads each, 2026-12-31, internal loopback on `main_uart1` (`docs/research/forum-queue/evidence/2026-12-31-zephyr-127279/how.md`).

### Zephyr TISCI calls from several threads return `-EINVAL`, or 0 for a request that was refused, or the core stops with a data abort. Why?

Call the TISCI driver from one thread, or apply Zephyr pull request 130644. When the firmware refuses a request, the driver on Zephyr main ccd07d00e190 releases its lock before it has checked the answer, and then once more, so waiting threads get in and take each other's answers. With three threads, 13 of 13 loads failed on main: 3 stopped with `Synchronous External Abort`, and in the other 10 about 1000 of 3000 refused requests returned 0. With the pull request (baae97cd1c66), 13 of 13 loads were right. One thread alone gave no wrong result. Tested 2026-12-31 on the R5F.

### `gpio_basic_api` fails its port suite and `i2c_api` fails with "Fail to write to sensor GY271". Why?

Those tests need hardware the LaunchPad does not carry on its own. The port suite needs two separate pins (3 of 4 suites pass on one pad), and the i2c test talks to a GY-271 magnetometer module. The single-pin GPIO suite (`gpio_api_1pin`) passes.

## Several cores and the SDK examples

### TI's `ipc_notify_echo` ran once and then hangs in `IpcNotify_syncAll` at every later start. What do I do?

Run `am243x/tools/sysreset.js` (the debugger's System Reset) and wait 12 s before each start; no power cycle is needed. Then load the M4F and the three R5F cores first (`AM243X_CORE=Cortex_M4F_0` or `Cortex_R5_0_1`, `Cortex_R5_1_0`, `Cortex_R5_1_1` with `am243x/tools/ram_run.js`), then core 0 with the console open (`am243x/tools/ipc_run.sh`). Without the chip reset, a core reset before each load, emptying the eight hardware mailboxes (`am243x/tools/mbox_drain.js`) and loading core 0 first did not change the hang in `IpcNotify_syncAll`; with it, nine starts in one power-up all echoed (2026-11-08). Which state survives a core reset is not known.

### Which SDK examples write to the board's EEPROM?

`i2c_memory_read`, `i2c_memory_read_interrupt_lld` and `i2c_memory_read_polling_lld` write ten bytes (0 to 9) at offset 0x400 of the I2C EEPROM at address 0x50 and read them back; the FreeRTOS variant printed a failure in the sweep because its EEPROM write returned an error. Skip them unless that EEPROM is scratch for you. `i2c_read` only reads; offset 0 reads 0xFF on this board. The other example families the sweep ran (`am243x/SWEEP.md`) do not write the EEPROM; flash and bootloader examples were not run.

### A core built on its own from a multi-core example stops at the link with "memory range not found: USER_SHM_MEM". How do I build it?

Run the system project's `syscfg` step, then build each core with `SYSTEM_FLAG=true` (`am243x/tools/ipc_build.sh` does this for `ipc_notify_echo` and builds all five cores). The shared-memory ranges are defined by the system project's SysConfig; without that step the core's linker file lacks them. Checked 2026-11-06: 19 of the 194 projects fail this way when built one core at a time.

## Watching the chip run (live chip view)

### Which browsers and boards does the live chip view work on for the LP-AM243?

It does not run in a browser yet, and the boards it works on are the MSPM0 LaunchPad kits. The LP-AM243 view is read by `am243x/tools/live_probe.js`, run from Node with the board's XDS110, and drawn by a page that follows the file it writes. The browser view works on the MSPM0 LaunchPad kits; see the [LP-MSPM0L1306 FAQ](../mspm0l1306/FAQ.md). Details: the [LP-AM243 live chip view experiment](../docs/experiments/2026-11-07-am243x-live-chip-view.md).

### Does the live view halt or slow my program? Does it change a power measurement?

It does not halt the core. Connecting CCStudio's debugger to a core halted it on this board (`AGENTS.md`); other tools were not tried, so the view reads only through the debug port's system view. Reads of the running chip cost the program no instructions. Details: the [LP-AM243 live chip view experiment](../docs/experiments/2026-11-07-am243x-live-chip-view.md).

### Does the debug connection change what the chip does in sleep, so my power measurement is off?

Do not take a power measurement while the debug connection is attached. The connection may change what the chip does in deep sleep. This is suspected: no power was measured.

### On the AM243, why does CPU load need a change to my code?

The Cortex-R5 cores have no program counter sample register, and the chip's sleep status bit reads 0 from the debug port. The log line is `DBGDIDR 0x77040013 (PCSR bit 13 clear), DBGDEVID 0, DBGPCSR 0x084 and 0x0A0 read 0`. Over 22 seconds of a half-asleep program the sleep bit gave `LOAD r5f0-0 samples 11347 awake_pct 100.0`, so it shows awake while the core sleeps (`am243x/bench/logs/chipview-load-2026-11-07.txt`). Replace a bare WFI with `frl_wfi()` from `am243x/bench/chipview/frl_load.h`, which counts time asleep in TCMB where the debug port can read it. Under FreeRTOS use `frl_pmu_load.h`, which stamps the cycle counter from a timer interrupt, because the first method books the time other tasks ran as sleep. Details: the [LP-AM243 live chip view experiment](../docs/experiments/2026-11-07-am243x-live-chip-view.md).

### The idle beacon reads a load near zero under FreeRTOS. Why?

Use `frl_pmu_load.h` instead of `frl_load.h`. `frl_wfi()` books the time between a wake-up and the clock read as sleep. Under an RTOS a task that wakes from WFI on a tick can be preempted before it reads the clock, so the time other tasks ran counts as sleep (note in `am243x/bench/chipview/frl_pmu_load.h`). No log line records the near-zero reading; the cause comes from that note. With the cycle counter method the same busy program logged `LOAD pmu windows 113 mean 30.21 min 29.5 max 31.7` for a designed 30% (`am243x/bench/logs/busy-analysis-2026-11-07.txt`).

### The UART baud estimate from the busy bit changes by several percent between runs. Is it wrong?

Trust it to about 5 percent, and use a decoded console line as the real check. The cause of the scatter is not known. The log line is `UART bursts 172 mean_ms 5.590 bytes_per_line 63.0 -> baud 112701 (setting 48 MHz / 16 / 26 = 115385)`, 2.3% under the setting; runs of 60 s scattered by several percent either side. The Mac decoded the console cleanly at 115,200: `UART console lines decoded at 115200: 188, all well formed` (`am243x/bench/logs/busy-analysis-2026-11-07.txt`).

### I read a variable in OCRAM through the debug port and it never changes. Why?

The R5F is probably holding the value in its data cache (suspected; not tested). Put the variable in TCM, which is not cached, or read it from the core's own view while it is halted.

### Does the live view work with my own AM243 program?

Power, pad settings, pin levels and timer counts read with no change to the program. CPU load, task load and the enabled interrupt lines need the program to copy a counter or mask into TCM, so a program you cannot change shows no load. Details: the [LP-AM243 live chip view experiment](../docs/experiments/2026-11-07-am243x-live-chip-view.md).

### The SDK's lwIP example prints "link_callback==UP" for both netifs, but nothing answers a ping. What do I check?

Read the PHY's extended register 0x32 (RGMIICTL) through the example's MDIO handle: 0x00D0 means the example never configured the PHY. The `link_callback==UP` line comes from lwIP, not from the PHY. On this board both PHYs read ID 0x2000 and 0xA0F3, which is silicon revision 3, and the example's own copy of the DP83869 driver (`enet_lwip_cpsw/extPhyMgmt/dp83869.c`, function `Dp83869_isPhyDevSupported`) matches revision 1 only. The generic driver then binds and writes none of the board's PHY settings. The PHY's power-on 2.0 ns delay on the transmit clock adds to the CPSW's own internal transmit delay, so nothing the board sends is readable at 1 Gb while receive is normal (MAC port 2 counts received frames with no CRC errors and passes them to the host). Accept revision 3 in that function, `(version->revision == DP83869_REV) || (version->revision == 0x03U)`, which the SDK's board-library driver (`source/board/ethphy/enet/rtos_drivers/src/dp83869.c`) already does. With that change the example got a lease 30, 34 and 45 s after the load and answered 3 of 3 pings in each of 3 loads; as shipped it got no address in 60 s (`am243x/bench/logs/enet/eth-sdk-fixed-run1-host.txt` to `-run3`, `eth-sdk-asshipped-control-host.txt`). Turning off either transmit delay has the same effect as the fix (`eth-diag-d1-mac.txt`). To see which ports have link, print `EnetExtPhy_isLinked()` for each of the example's `ghExtPhy[]`.

### The AM243 has link lights and the example says UP, but DHCP never gives it an address. What do I do?

Check the far end of the cable first, then the PHY revision (previous entry). A board-to-board cable gives link lights and `link_callback==UP` and still no lease, because no DHCP server is on the wire; plug into a switch or a mesh node and read the link per port with the example's `EnetExtPhy_isLinked()`. If the port has link on a cable that reaches the network and the board receives frames but never gets a lease, the cause on this board was the PHY driver, not the cable, the speed or the RGMII1 mux: taking 1000BASE-T out of the advertisement, the mux select GPIOs (GPIO0_27 high selects the CPSW on revisions E3 and A; GPIO0_70 on E2) and a second jack changed nothing, and a static address got 0 of 5 pings with the board's MAC absent from the node's client list (`am243x/bench/logs/enet/dhcp-direct-mesh.log`, `static205-port2.log`). MAC port 2 (PHY address 15, the jack without a mux) is the one proven here.

### `am243x/tools/ram_capture.py` stops with "No module named serial". What do I install?

It needs pyserial and the Mac's own `python3` does not ship it. Make a virtual environment once (`python3 -m venv ~/venv-am243 && ~/venv-am243/bin/pip install pyserial`) and run the capture scripts with that interpreter. Seen on 2026-11-09 during the uLisp and post-quantum RAM loads.

### Ethernet worked after one program and fails after the next, with the same image. Why?

Reset the PHY, not only the chip, before you compare. A debugger system reset leaves the DP83869s' registers as the last program wrote them, and the PHY's own soft reset (register 0 bit 15) does not restore its RGMII delay registers either. An image that does not configure the PHY then inherits the last program's delays: TI's unfixed example got a lease right after a fixed one had run (`am243x/bench/logs/enet/eth-sdk-asshipped-phy-left-configured-host.txt`), and failed again once PHY 15's reset line was pulsed (`am243x/bench/logs/enet/eth-diag-d1b-phyreset-board.log`: 0x00D2 and 0x0311 before the pulse, the power-on 0x00D0 and 0x0077 after). PHY 15's reset is GPIO0_20 (pad PRG1_PRU1_GPO18, active low); `am243x/tools/phy2_reset.js` pulses it through the debug port for 50 ms. PHY 3's reset line on revisions E3 and A is GPIO0_28 (pad GPMC0_AD13) by the guide's table A-2 (SPRUJ12F); an R5F program that pulses it puts PHY 3's `0x1DF` back from `0x0060` to `0x0040` (`ports/ethercat-am243/logs/proof-run3.txt`); the SDK's board configuration drives GPIO0_26 as "PHY reset", which that table names FSI/BP_MUX_SEL on E3.

### Which bit turns off the CPSW's internal RGMII transmit delay?

CTRL MMR ENET2_CTRL bit 4 (RGMII_ID_MODE) at 0x43004048 for MAC port 2, ENET1_CTRL at 0x43004044 for MAC port 1: 0 leaves the delay on, 1 turns it off. The register ignores writes until the CTRL MMR partition 1 kick registers are written (0x68EF3490 to 0x43005008, then 0xD172BC5A to 0x4300500C). Tested on PHY 15 with its power-on delays: 0 gave 0 of 2 pings, 1 gave 2 of 2, 0 again 0 of 2 (`am243x/bench/logs/enet/eth-diag-d1-mac.txt`). Fix the PHY side in a real build: the SDK's board settings (PHY register 0x32 = 0x00D2, 0x86 = 0x0311) assume the CPSW's delay is on.

### Which CPSW statistics block is which port?

0x0803A000 is the host port, 0x0803A200 MAC port 1 and 0x0803A400 MAC port 2. `am243x/tools/cpsw_stats.js` read only the first two and labelled them MAC port 1 and 2, so the port counts in answers written before 2026-12-08 used wrong labels; the tool now prints all three, plus the ALE drop, port-mask drop and unknown-unicast counters. The layout is the SDK's `CSL_Xge_cpswRegs` (`networking/enet/hw_include/xge/V4/cslr_xge_cpsw.h`: P0_STATS at CPSW_NU + 0x1A000, then PN_STATS[0] and [1]), and the counts agree: MAC port 2's received broadcast and multicast frames equal what the host port sends to the host. On the host port, "received" means frames from the host.

### My bare-metal image loads and runs but prints nothing on the UART. What is missing?

`Drivers_open()` after `System_init()` and `Board_init()`. `System_init()` does not open the UART driver, so a write that waits for the transmit-empty flag waits for ever. Seen and fixed in `ports/sensor-fusion-bench/boards/am243x/port.c`; the same image then passed 3 of 3 runs (`ports/sensor-fusion-bench/logs/board-am243x-summary.txt`).

## EtherCAT

Terms: **ESC** is the EtherCAT register block a device shows to the master; **PHY** is the Ethernet transceiver chip; **MDIO** is the two-wire bus that reads its registers. More: [vocab](../docs/vocab.md). The port: `ports/ethercat-am243/README.md`.

### What does the EtherCAT hardware layer read on the LP-AM243 with no master?

It reads ESC registers `0x0000` to `0x0009` as `90 06 14 05 08 08 3B 0F 8C 00` and AL status as `0x0000`. That is type `0x90`, revision 6, build `0x0514`, 8 FMMUs, 8 SyncManagers, 59 kB of RAM and port descriptor `0x0F`. TI's PRU firmware images from `ind-comms-sdk` tag `REL.ICSDK.09.02.00.05`, started by `tiescbsp.c`, present them. No frame was sent or received (`ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/README.md`).

### How do I switch the LP-AM243's PHYs to MII?

Set bit 5 of extended register `0x1DF` on each DP83869: read it, OR in `0x0020`, write it. The PHYs start in RGMII from their strap resistors. The value goes from `0x0040` to `0x0060` on PHY 3 and PHY 15. A hardware reset (GPIO0_28 for PHY 3, GPIO0_20 for PHY 15, active low) puts it back: the run ended with `ECAT_RESTORE_ALL equal=1` (`ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/README.md`).

### The EtherCAT build field reads `0x0514`, and TI's register list says `0x0573`. Is that wrong?

The cause is not known. Suspected: the list names another firmware release than the `g_v1.3` images. No other firmware was checked (`ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/EXPECTATION.txt`).

### EtherCAT AL status reads 0, not 1. Why?

The cause is not confirmed. Suspected: the AL state machine belongs to the EtherCAT stack, which the public repository does not contain. Not checked with a stack (`ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/logs/upstream-facts.txt`).

### EtherCAT DL status shows no link while PHY 15 reports link. Why?

The cause is not confirmed. DL status `0x5501` has bits 4 and 5 clear, while PHY 15 reads `bmsr=0x796D`. Suspected: the fast-link path pads are not set up. Not checked (`ports/ethercat-am243/logs/proof-run3.txt`).

### A PHY read over ICSSG1's MDIO block returns the wrong value. What do I do?

Read each register three times and take the value two reads agree on, or drive the bus in manual mode, which is TI's workaround. TI's erratum i2329 (SPRZ457J, silicon 1.0 and 2.0) says the MDIO block of the CPSW and the PRU-ICSSG can return stale data, write wrong data or stop until a reset. The wrong reads below are probably this. Reading three times does not protect writes. In a repeat test one of 60 extended-register reads returned `0x1140`, the value of register 0, instead of `0x0077` (`ports/ethercat-am243/logs/dev-mdio-diag.txt`). In one build, every register of PHY 3 read `0x1140` after the MII write (`ports/ethercat-am243/logs/dev-load-0.txt`). With three reads, 54 register reads had no disagreement (`ports/ethercat-am243/logs/proof-run3.txt`).

### Some MDIO reads take twice as long, or an auto-incrementing PHY register skips. Why?

The MDIO state machine sent the read frame twice, and the PHY executed both. Use manual mode, which is TI's workaround for erratum i2329 (SPRZ457J). On an LP-AM243 (ICSSG1, 2026-12-31), a DP83869 linked at 1 Gbit/s moved its extended address once for every frame it accepted: 688 extra steps in 50,000 state-machine reads, and 0 in 50,000 manual-mode reads taken in turn with them. It happens from the R5F (the SDK's `MDIO_phyRegRead`) and from the PRU, at 200, 250 and 333 MHz core clock, with the `CLKDIV`, `PREAMBLE`, `CORE_SYNC` and polling settings tried. A slow read usually moved the address one extra step, not always. The rate ran from 0 to 54 % of reads between test blocks, so a short clean test proves nothing. With that PHY's link down, or at 100 Mbit/s, none or almost none were seen (2 in 60,000 at 100 Mbit/s), and no write ran slow (repeated writes were not counted); the cause is not known. Only one linked PHY was tested. If you stay on the state machine, do not use post-increment on extended registers (`REGCR` function 10), and treat a clear-on-read value as possibly lost (not tested). Allow at least 300 MDIO clocks per read before a timeout, not 65 (`docs/research/forum-queue/evidence/2026-12-31-am243-mdio-double/how.md`).

### Can I build TI's EtherCAT example from public sources?

No: the public repository has no stack library. At tag `REL.ICSDK.09.02.00.05` the `stack` folder holds only `inc` and `patch`, with no `.lib` or `.a` file (`ports/ethercat-am243/logs/upstream-facts.txt`).

## Mongoose web server

### The first HTTP reply from the Mongoose dashboard comes about 13 s after the load

That is the DHCP address (13.3 s after the load ended), not a hang. Evidence: `ports/mongoose-am243/logs/proof-run1.txt`.
