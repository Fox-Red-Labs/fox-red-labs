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

Checked 2026-11-08. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- DSLite -1170 at CS_DAP_0 with a silent console: the SoC had no power (supply and replug); not yet resolved (`am243x/FAQ.md`, `am243x/AGENTS.md`, 2026-12-08)

<!-- recovery:end -->

## Console, flash and SDK

### The console stays empty after a load. Which port is it, and when do I open it?

Open `/dev/cu.usbmodem<serial>1` (list them with `ls /dev/cu.usbmodem*`; the XDS110's second port, 115200 baud) before the load, or use `am243x/tools/ram_capture.py <image.out> <log>`, which does both in order. A program that prints its result once at start is missed by a reader that opens the port later (`am243x/tools/capload.py` exists for this reason). In the SDK sweep, 7 of 121 loaded examples printed nothing in 30 s (`am243x/SWEEP.md`); most examples there need wires, a BoosterPack or a network, so silence usually means that, not a fault.

### Which SDK examples erase flash or burn fuses?

`ospi_flash_diag` erases the first flash block: its source calls `OSPI_norFlashErase`. Do not run it on a board whose flash matters. Do not run any OTP key writer: it burns fuses and cannot be undone (TI user guide SPRUJ12F section 2.6). Neither was run here. A RAM load with `am243x/tools/ram_run.js` writes no flash.

### Why does the flash backup repeat every 16 MiB?

The debugger's window onto the flash at `0x60000000` repeats every 16 MiB, so a backup read through it proves the first 16 MiB of the 64 MiB part only. In the backup of 2026-12-05 (read twice, both reads equal) the slices at 16, 32 and 48 MiB equal each other and equal the first slice except its first four bytes, which read 0xFF; a read of the flash itself at 16 MiB through the flash controller returned only 0xFF (`am243x/bench/logs/backup-window-repeat-2026-12-08.txt`). The erase and program test of the ST QSPI layer touched only the SDK's example block at offset 0x200000, which read 0xFF again afterwards.

### How do I get the SDK on a Mac?

TI ships MCU+ SDK for AM243x 12.01.00.33 as a Linux `.run` and a Windows `.exe`, with no Mac installer. Run the Linux installer in an amd64 Linux container, then copy the folder to `~/ti`; the result builds with CCStudio 21.0.1 and TI Arm Clang 4.0.4.LTS on an Intel Mac (673 MB installed, 777 MB after a build). An Apple Silicon Mac was not tried.

### How do I make my program survive a power cycle?

This page's route does not: a RAM load is gone after a power cycle, which returns the board to the firmware in its flash. TI's route is a bootloader (`sbl_ospi`) in the flash with the application at offset 0x80000, or debug boot with SW4 switches 1 to 4 ON and 5 to 8 OFF. Both build (`am243x/prebuild.sh`); no flash write and no switch move has been run on this board.

### Why is a pin I toggle from C slow, and does the AM243 run Linux?

A GPIO store takes 147 cycles (0.184 us) on an R5F core here against 10.02 cycles on the AM263P (`gpio_toggle` rows). A PRU core writes its output register in 5.3 ns (`pru_toggle_ns`), by its own cycle counter; no scope has seen the pin. The AM2434 in this ALX package has no DDR (SPRSP65J Table 4-1), so there is no room for Linux here; the R5F cores run bare-metal, FreeRTOS or Zephyr.

### Why is CoreMark 2,931 here when TI's page lists 3,015.63?

Our number is TI's own example, -O3, code in OCSRAM, three runs, with the clock checked against the Mac's at 799.98 MHz (`data/results/am243x.csv` row `coremark` `ti-port-o3-ocsram`). The cause of the 2.8% gap is not isolated. TI Arm Clang 5.1.1, the copy inside CCStudio, scores 3,151 on the same source.

### Does an RTOS other than the SDK's run on the AM243?

NuttX 13.1.1 reaches its shell and runs all 30 `ostest` sections in 3 of 3 runs on one R5F core, loaded into RAM. NuttX had no AM243x support, so the port is an overlay on the AM67 layer; build errors on a Mac (`kconfig-tweak: command not found`, `flock: command not found`) and the other questions are answered in `ports/nuttx-am243/README.md`, section Questions.

## PRU edge capture and upstream Zephyr tests

### The PRU capture logs 0 events, or the generator stops after two rows with the pin high. What is wrong?

For 0 events, set the pad PRG0_PRU0_GPO16 to mux mode 0 with its input buffer on; for a generator that stops, keep the status words above 0x10100 in shared RAM. With the pad in GPIO mode or the input buffer off the capture sees 0 events (control runs); GPM_BIDI is not needed. A status word at 0x10020 sat inside the pulse table and stopped the generator after two rows (`docs/experiments/2026-12-20-am243-pru-edgecap.md`).

### Every period reads 1 cycle short, or widths read 2 cycles short now and then. Why?

Add K+1 in the falling-edge handler, and keep the host from reading PRU shared RAM during a capture. The falling handler has one more instruction (`qba lo`) than the rising one, so a period read -1 cycle at every width until `add r5, r5, K+1` (9000 of 9000 intervals then within -1 to +1). Widths of 98 and 9,998 came from R5F reads of shared RAM during the capture: 0 of 70,000 widths off with the host asleep, 13 with a read every 10 us, 17 reading back to back.

### Zephyr's `uart_basic_api` fails `test_poll_out_blocking` and `counter_basic_api` fails its first assert. Is the board broken?

No. `uart_poll_out` returns in 1 us once the byte is in the FIFO, where the test wants 60 us or more. The board has no counter device, so the counter test fails its first assert (it only seemed to build earlier because it compiled empty). Logs in `am243x/bench/zephyr-upstream-tests/2026-12-20/`.

### PWM or ADC says "device is not ready", or the ADC test stops at `Synchronous External Abort @ 0x28001040`. What is wrong?

For "device is not ready", name one pad in a default pinctrl state in the board overlay (the PWM test then passes 3 of 3). The ADC abort is not fixed by an overlay: pinctrl alone and with the TISCI power domain both abort at the first register write; a get_device call (v4) gets past the abort, but the samples read 0x8000, the test's invalid value. Suspected: the driver does not request the block's power or clock.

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

Read each register three times and take the value two reads agree on. In a repeat test one of 60 extended-register reads returned `0x1140`, the value of register 0, instead of `0x0077` (`ports/ethercat-am243/logs/dev-mdio-diag.txt`). In one build, every register of PHY 3 read `0x1140` after the MII write (`ports/ethercat-am243/logs/dev-load-0.txt`). With three reads, 54 register reads had no disagreement (`ports/ethercat-am243/logs/proof-run3.txt`).

### Can I build TI's EtherCAT example from public sources?

No: the public repository has no stack library. At tag `REL.ICSDK.09.02.00.05` the `stack` folder holds only `inc` and `patch`, with no `.lib` or `.a` file (`ports/ethercat-am243/logs/upstream-facts.txt`).

## Mongoose web server

### The first HTTP reply from the Mongoose dashboard comes about 13 s after the load

That is the DHCP address (13.3 s after the load ended), not a hang. Evidence: `ports/mongoose-am243/logs/proof-run1.txt`.
