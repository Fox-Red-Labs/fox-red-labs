# TI LP-AM243 LaunchPad development kit: notes for an AI coding assistant

Three things to know first: the board stays dark on a USB-C source without a 3 A advertisement, the SDK's bootloaders need one exact SysConfig, and Zephyr's own images expect a bootloader's setup in front of them. Each line below comes from a build on the Mac or from TI's public documents, and says which.

Terms: [vocab](../docs/vocab.md). Errors and fixes: the [LP-AM243 FAQ](FAQ.md) in the Fox Red Labs repo. Terms: **R5F** is the chip's Arm Cortex-R5F real-time core (four of them); **DSLite** is the command-line loader inside CCStudio; **SBL** is TI's secondary bootloader; **OCSRAM** is the on-chip RAM. Checked 2026-11-08 on an Intel Mac with MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and CCStudio 21.0.1, XDS110 probe firmware 3.0.0.15.

**How to use it.** Copy this file into the top folder of your own project as `AGENTS.md`. Paths in backticks starting `am243x/` are in the Fox Red Labs repo, where the evidence for each line lives.

## The board

| Part | Fact |
|---|---|
| Chip | AM2434 (ALX package): four Cortex-R5F up to 800 MHz, one Cortex-M4F, two PRU-ICSSG; 2 MB OCSRAM, no DDR on this package (TI data sheet SPRSP65J, `docs/arrivals/am243x.md`) |
| Flash | 64 MB quad SPI NOR at 0x60000000; the SDK's `sbl_ospi` loads the application from offset 0x80000 (`examples/drivers/boot/sbl_ospi/am243x-lp/r5fss0-0_nortos/example.syscfg`, `am243x/prebuild.sh`) |
| Power | USB-C must advertise 5 V at 3 A on its CC pins (no USB PD). A weaker or shared source lights red LD9 and the SoC stays off while the probe still enumerates (TI user guide SPRUJ12F section 3.1; `docs/arrivals/am243x.md`) |
| Debugger | XDS110 on micro-B J20; plug it in after the USB-C power. Connection file: the scripts in `am243x/tools/` take `FRL_CCXML=<your .ccxml>` or `FRL_PROBE=<probe serial>` (`conn.js` fills `tools/frl/ccxml/am243x_xds110.ccxml`); there is no default probe (drivers: cs_dap, cortexR, cortexM, debugssm, ctset2, pru, etbcs, csstm) |

## Run a program without moving a switch

`FRL_PROBE=<probe serial> /Applications/ti/ccs2101/ccs/scripting/run.sh am243x/tools/ram_run.js <image.out>` halts R5F core 0, resets only that core, stops TIMER8 and closes the interrupt controller (what the last program left on stops the next one in its interrupt handler), writes the ELF segments and starts it, RAM only, about 4 s. `python3 am243x/tools/ram_capture.py <image> <log>` does the same with the console open. It works with SW4 as shipped (QSPI boot: `0x43000030` reads `0x2113`). CCS `memory.loadProgram` and `sciclient_ccs_init` hang in that mode. The console is `/dev/cu.usbmodem<probe serial>1` at 115200; open it before the load. R5F core 0 runs at 799.98 MHz by a 31-point fit against the Mac clock. Debug boot, SW4 1 to 4 ON and 5 to 8 OFF, is TI's documented route (`am243x/tools/init_load.js`, not yet run in that mode). The flash window at `0x60000000` repeats after 32 MB; a backup proves the first 32 MB only (backup 2026-11-05, contents end near 17 MB).

To read the chip while it runs, open a session on `CS_DAP_0` and read `<address>@System_View`, never connecting to a core: 972 samples a second with TI's LED example still passing (`am243x/tools/live_probe.js`, 2026-11-06). Connecting to a core halts it.

## Start here

| Step | This board |
|---|---|
| Tools | The SDK installer is Linux and Windows only; it was installed in an amd64 container and copied to the Mac. Use SysConfig 1.27.0: 1.28.0 and 1.28.1 fail every bootloader build (`am243x/prebuild.sh`, `am243x/FAQ.md`) |
| Build everything | `am243x/prebuild.sh` builds 15 SDK examples (blink, CoreMark, Dhrystone, four bootloaders, IPC, PRU); all build (`am243x/prebuild.sh`) |
| Build TI's blink | `make -s all PROFILE=release` in `examples/drivers/gpio/gpio_led_blink/am243x-lp/r5fss0-0_nortos/ti-arm-clang` with the paths in `am243x/prebuild.sh`: 2.2 s after `make clean` (`data/results/am243x.csv` row `blink_build`) |
| Never run | `ospi_flash_diag` erases the first flash block (its source calls `OSPI_norFlashErase`; `am243x/prebuild.sh`). Never run an OTP key writer: it burns fuses (`docs/arrivals/am243x.md`) |
| Zephyr | Upstream `lp_am243/am2434/r5f0_0` builds blinky and hello_world; `lp_am243/am2434/m4` builds hello_world, not blinky (no `led0` alias). Through a TI SBL (not tried here, SW4 moves) the image is converted with the SDK's `elf2rprc.js`, `xipGen.out.mac`, `multicoreImageGen.js` and the signing script (`data/results/am243x.csv` row `zephyr_support`). From RAM with no bootloader: `AM243X_BARE=1 am243x/tools/ram_capture.py <zephyr.elf> <log>` (a stub sets up the MPU and caches first); hello_world prints, blinky toggles on the console (interval not timed) (`am243x/bench/zephyr-*-2026-11-06.log`). `lp_am243` images set up no MPU or cache, so a plain load faults on the first LDREX in OCSRAM. |
| Upstream Zephyr tests | `lp_am243/am2434/r5f0_0` builds `uart_basic_api`, `counter_basic_api`, `spi_loopback`, `kernel/timer` and `kernel/threads` from upstream 4.5 with the CMSIS v5 module (`am243x/tools/zbuild_upstream.sh`; the cmsis_6 module has no Cortex-R support and stops on `cmsis_core.h`). `gpio_basic_api`, `i2c_api`, `pwm_api` and `adc_api` need only a board overlay (the SoC tree has 7 GPIO, 6 I2C, 9 ePWM and 1 ADC nodes); `can/api` and `dma/loop_transfer` have no node or driver at all (`am243x/bench/zephyr-upstream-tests/build-matrix-2026-11-13.txt`; `data/results/am243x.csv` `zephyr_support` rows). None ran: the SoC had no power, DSLite `-1170` twice on 2026-11-13. |
| Zephyr driver faults open upstream | On main (2026-12-29) uptime runs up to 4.2% slow under short sleeps (`ti_dmtimer.c`; pull request 129011 fixes it), and disabling one mailbox channel silences the others (`mbox_ti_omap.c`; pull request 130643 fixes it). Do not time anything with `k_uptime_get()` on an image without 129011 (`docs/research/forum-queue/evidence/2026-12-29-zephyr-129011/how.md`, `docs/research/forum-queue/evidence/2026-12-29-zephyr-130643/how.md`, `data/results/am243x.csv`) |
| Zephyr TISCI calls from threads | On main ccd07d00e190 a refused request releases the driver lock twice: with three threads 13 of 13 loads crash or return wrong results. Use one thread, or pull request 130644 (13 of 13 right) (`docs/research/forum-queue/evidence/2026-12-31-zephyr-130644/how.md`) |
| Zephyr ADC and power domains | The ADC driver aborts at `0x28001040` because it never claims its power domain; `CONFIG_POWER_DOMAIN=y` alone faults before the console. Set `CONFIG_POWER_DOMAIN=y`, `CONFIG_PM_DEVICE=y`, `CONFIG_PM_DEVICE_RUNTIME=y`, set `power-domains = <&adc0_pd>` on `&main_adc0`, set `&dmsc` and `&secure_proxy_main` to `okay`, and patch the driver to claim the domain (`docs/research/forum-queue/evidence/2026-12-30-zephyr-am243-adc-domain/how.md`) |

## Booting from flash

`sbl_ospi` at flash offset 0x0, the signed application at 0x80000, LP-AM243 as shipped. Run 2026-12-31 with MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and CCStudio 21.0.1 on an Intel Mac; every boot a debugger System Reset. Switch settings, power cycles and images the boot ROM rejects were not run.

| Topic | Fact |
|---|---|
| Console at 115200 | `PHY enabling failed` and `ASSERT`: no PHY tuning data (6 of 6). `Some tests have failed!!`: nothing at 0x80000, the application at 0x100000, or a raw binary (3 of 3 each). DMSC lines and then nothing for 20 s: `.out` or unsigned `.mcelf` at 0x80000 (3 of 3 each). `Starting NULL Bootloader`: `sbl_null` at 0x0 (3 of 3). Only `C`: `sbl_uart` at 0x0 (3 of 3). Working control: `Hello World!` (6 of 6) (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/`) |
| PHY tuning data | `sbl_ospi` needs `--operation=flash-phy-tuning-data` (TI's `default_sbl_ospi.cfg` has it). The driver writes it in the last 256 KiB block, 0x3FC0000 (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/p2-erase-phy.txt`, `p2-no-phy-data-boot1.txt`) |
| Test boot without moving SW4 | In QSPI boot, `am243x/tools/sysreset.js` re-runs the boot ROM and the flash image (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/logs/r0-asfound.txt`, `k1-control-boot1.txt`) |
| After a silent boot | A RAM load did not run. `am243x/tools/halt_in_sbl.js` (System Reset, halt attempt at `Bootloader_parseAndLoadMultiCoreELF`) got loads working both times; the breakpoint mostly timed out (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/how.md`, `logs/c-recover.txt`) |
| Flash window after a System Reset | The window at 0x60000000 can read one value throughout (suspected: nothing has mapped it), and `am243x/tools/flash_backup.sh` refuses it. Sector CRC-32s from the flash driver compare contents but are not a backup (seen 2026-12-31, the window read not saved; `docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/how.md`) |
| TI's `am243x-evm` SBL | Do not flash it to the LaunchPad: its flash setup can write the nonvolatile CFR3 register (`Flash_quirkSpansionUNHYSADisable` in `flash_nor_ospi.c`). Read in the source, not run (`docs/research/forum-queue/evidence/2026-12-31-am243-ospi-silent/expectations.md`) |

## Ethernet traps (CPSW, MAC port 2 proven)

| Trap | Fact | Evidence |
|---|---|---|
| PHY revision | Both DP83869 PHYs read ID 0x2000 / 0xA0F3, silicon revision 3. TI's lwIP CPSW example binds its own DP83869 driver to revision 1 only, so the generic driver runs and nothing the board sends is readable: accept revision 3 in `Dp83869_isPhyDevSupported`. As shipped: no lease in 60 s. Fixed: lease in 30 to 45 s and 3 of 3 pings, 3 of 3 loads | `am243x/bench/logs/enet/eth-sdk-asshipped-control-host.txt`, `eth-sdk-fixed-run1-host.txt` to `-run3` |
| Delay polarity | PHY power-on values RGMIICTL (reg 0x32) 0x00D0 and RGMIIDCTL (0x86) 0x0077 plus the CPSW's internal transmit delay (CTRL MMR ENET2_CTRL bit 4 = 0) delay the transmit clock twice: 0 of 2 pings. Either delay off: 2 of 2 and 3 of 3. Bit 4 = 1 turns the CPSW's delay off; the register needs the partition 1 kick (0x68EF3490 to 0x43005008, 0xD172BC5A to 0x4300500C) first | `am243x/bench/logs/enet/eth-diag-d1-mac.txt` |
| PHY reset | A debugger system reset and the PHY's soft reset do not restore the RGMII registers. Pulse PHY 15's reset line GPIO0_20 (active low) with `am243x/tools/phy2_reset.js` before every comparison load; PHY 3 on E3 and A is GPIO0_28 (pad GPMC0_AD13). Both lines work from an R5F program: after the pulse both PHYs read `0x1DF`, `0x32` and `0x86` as before | `am243x/bench/logs/enet/eth-diag-d1b-phyreset-board.log`, `eth-sdk-asshipped-phy-left-configured-host.txt`, `ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/board/example.syscfg` |
| Statistics blocks | 0x0803A000 host port, 0x0803A200 MAC port 1, 0x0803A400 MAC port 2 (`am243x/tools/cpsw_stats.js` prints all three with ALE drop counters) | SDK `cslr_xge_cpsw.h`; `am243x/bench/logs/enet/eth-diag-d1-board.log` |
| Netif to MAC port | In the SDK's lwIP port a netif is bound to a MAC port by the order in which the netifs are opened (the first opened is MAC port 1), not by its index | `Lwip2Enet_open` in `lwipif/src/lwip2enet.c` |
| ReadData and shutdown | `HAL_ETH_ReadData` returns `HAL_ERROR` and leaves the frame queued when ST's pool cannot give every buffer the frame needs (it used to hand lwIP a frame cut short with `HAL_OK`); `Stop`, `DeInit` and `Init` free queued frames under the receive hook's critical section; the MAC, DMA, filter and hash setters return `HAL_ERROR` for what the CPSW does not apply (promiscuous, hash, changed DMA) | `portability/shim/stm32hal_on_am243x/stm32_hal_eth_cpsw_am243x.c`; built from the merged tree 2026-12-08, not loaded that night (SoC without power, DSLite -1170, `am243x/FAQ.md`) |
| PHY 3 | Behind the RGMII1 mux (GPIO0_27 high selects the CPSW on E3 and A); not run with the fix, one cable | `am243x/bench/logs/enet/link-per-port.log` |

## EtherCAT hardware layer and the PHYs on ICSSG1

No EtherCAT master or stack was used: no frame was sent or received.

| Trap | Fact | Evidence |
|---|---|---|
| ESC registers | The EtherCAT registers sit in ICSSG1 shared RAM, at the ICSSG1 base plus `0x10000` (`PRUICSS_SHARED_RAM`) plus the ESC address. Read them as bytes, as `bsp_read_byte` in `tiescbsp.c` does | `ports/ethercat-am243/board/main.c`, `ports/ethercat-am243/logs/proof-run3.txt` |
| PHY access | ICSSG1's MDIO block reaches both PHYs with pads PRG1_MDIO0_MDC and PRG1_MDIO0_MDIO in mode 0. Read each register three times and take the value two reads agree on | `ports/ethercat-am243/board/main.c`, `ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/logs/dev-mdio-diag.txt` |
| MDIO timing | A read takes 65 MDIO clocks whatever `PREAMBLE` says, but some go out twice and the PHY executes both (0 to 54 % by test block with a gigabit link; 200, 250 and 333 MHz core). Manual mode: 0 in 50,000. Poll `GO` with a limit of 300 clocks; the first read after `ENABLE` took up to 258. TI's erratum i2329 (SPRZ457J) recommends manual mode | `docs/research/forum-queue/evidence/2026-12-31-am243-mdio-double/how.md`, `docs/research/forum-queue/evidence/2026-12-31-pru-simulator-158/how.md` |
| Link bit | With a cable in its jack, PHY 15 reported link up in `bmsr` (`0x796D`), also after the MII write; PHY 3 read `0x7949`, no link | `ports/ethercat-am243/logs/proof-run3.txt`, `ports/ethercat-am243/README.md` |
| Delay registers left over | One load read PHY 15's `0x32` as `0x00D2` and `0x86` as `0x0311`; later loads read `0x00D0` and `0x0077` after a reset pulse. Why the first values were there is not shown (suspected: an earlier program wrote the SDK's board settings, which are these two values) | `ports/ethercat-am243/logs/dev-load-0.txt`, `ports/ethercat-am243/logs/proof-run3.txt`, `am243x/bench/logs/enet/eth-diag-d2-fixed-host.txt` |

## Several cores, a newer compiler, the PRU

| Topic | Fact |
|---|---|
| All four R5F cores | CoreMark on all four at once from one image per core, each in its own 256 kB of OCSRAM (0x70080000, 0x700C0000, 0x70100000, 0x70140000): 2,931 to 2,933 per core, 11,730 in all, within 0.1% of one core alone, from OCSRAM and from TCM (`data/results/am243x.csv` rows `coremark` `ticlang-bare-o3-ocsram-all4-sum`, `ticlang-bare-o3-tcm-all4-sum`; `am243x/tools/all4.sh`). Cores 1 to 3 must skip `System_init`: it talks to the device manager through core 0's message thread (`am243x/bench/all4/main_all4.c`). The result table in OCSRAM at 0x70060000 is cached: write back and invalidate by hand. |
| Compiler | TI Arm Clang 5.1.1 is already inside CCStudio 21.0.1 (`ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS`). Same CoreMark source, -O3: 3,151 per second against 2,931 with 4.0.4 (+7.5%); TCM still gives nothing over OCSRAM (3,154). `CG=<compiler folder> am243x/tools/build_bench.sh ...` selects it; the SDK libraries built with 4.0.4 link unchanged (`coremark` `ticlang-bare-o3-ocsram-cgt511`, `-tcm-cgt511`) |
| Mailbox IPC | TI's `ipc_notify_echo` loads one image per core with `ram_run.js` (M4F: `AM243X_CORE=Cortex_M4F_0`). Run `am243x/tools/sysreset.js` and wait 12 s before every start: nine starts in one power-up passed, 3.19 us per partner with four, 2.08 with three, 1.61 with one (`ipc_roundtrip_us`, `am243x/bench/logs/ipc/warm-*.txt`; `am243x/tools/ipc_build.sh`, `ipc_run.sh`). Without the chip reset a second start hangs in `IpcNotify_syncAll` on core 0, also after core resets, a drained mailbox and a changed load order (`am243x/bench/logs/ipc/all-hang-second-start.txt`) |
| PRU | A PRU0 firmware loaded and started from an R5F FreeRTOS image (`am243x/tools/pru_build.sh`) runs at 200.000 MHz by the R5F's clock; a write to R30 takes 1 cycle unrolled (5.3 ns with the loop) and 2 cycles in a four-instruction loop (10 ns); the pad was not routed and its rate not seen (`pru_toggle_ns`, `pru_clock_mhz`). The PRU's own counter is C11 offset 0xC with COUNTER_ENABLE (bit 3) in C11 offset 0 |
| TX_PRU constant table | C10 and C11 on TX_PRU0/1 point at PRU0/1's task manager and control blocks (`0x2A000`/`0x2A200`, `0x22000`/`0x24000`), so a write through C11 changes the PRU core. Use the TX_PRU's own blocks by address: control `0x25000`/`0x25800`, task manager `0x2A400`/`0x2A500` (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-157/how.md`) |
| PRU spinlock and SUM32 | A spinlock stays held when its core is disabled or reset, and another core can release it (`XOUT 0x90`): free stale locks before a run. Put 3 NOPs before `XIN 2` (TRM); with 0 or 1 it reads 0 and loses the sum (`docs/research/forum-queue/evidence/2026-12-29-other-pru-simulator-152/how.md`) |
| PRU sleep and events | `slp 1` wakes on R31 bits enabled in `PRU_WAKEUP_EN`; `slp 0` never wakes by itself (clear `CONTROL` bit 2 from another core). Re-check the event after `slp 1`: bit 31 alone woke with no event. IEP event 7 stays set until `CMP_STATUS` is cleared. R31 bit 30 follows an R31 event write by the 6th instruction and an INTC set or clear by the 3rd. IEP `COUNT` clears by writing all ones (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-135/how.md`) |
| PRU load and store cost | PRU RAMs: read 2 + bytes/4 cycles, write 1 + bytes/4, rounded up. IEP read 11 cycles on its async clock at 200 MHz (13 to 15 at 333 MHz), 3 with `IEPCLK` = 1. PRU1's 124-byte bursts on shared RAM take a 4-byte read from 3 to a median of 16, maximum 33; PRU1's 4-byte reads do not (`docs/research/forum-queue/evidence/2026-12-31-pru-simulator-97/simulator/compare.txt`) |

## What ran here

- TI's two EtherCAT PRU firmware images from the public `ind-comms-sdk` repository start from an R5F RAM load and present the ESC registers: 13 of 13 checks in each of 3 loads. This is a hardware proof, not a working EtherCAT subdevice (`ports/ethercat-am243/README.md`, `ports/ethercat-am243/logs/proof-run3.txt`).
- A no-RTOS image must call `Drivers_open()` after `Board_init()`, or the first UART character waits for ever (`ports/sensor-fusion-bench/boards/am243x/port.c`).
- One 9-axis update of the Fusion 1.3.4 attitude library takes 279 cycles at `-Os`, 0.35 us at 800 MHz (`ports/sensor-fusion-bench/logs/board-am243x-summary.txt`).
- Ascon-AEAD128 reference C: 57.0k cycles to encrypt 1,024 bytes at `-O2` (`ports/ascon/logs/run-am243x-O2-1.txt`).
- LMS signature check (RFC 8554, height 10, W=4, SHA-256 in C): 2.71 million cycles for 1 kB at `-O2`, from RAM; W=8 takes 23.5 million (`portability/lms-verify/logs/am243x-O2/run-am243x-1.txt`).
- Mongoose 7.24 runs unchanged on one R5F core over the SDK's lwIP sockets and FreeRTOS (`MG_ENABLE_LWIP=1`, `MG_ENABLE_FREERTOS=1`) inside the `enet_lwip_cpsw` example with the revision-3 PHY match: 20 of 20 host checks in each of 3 RAM loads (`ports/mongoose-am243/logs/proof-run3.txt`).
- The Mongoose image is 370.0 kB of load size and 912.1 kB of RAM, 390.6 kB of it C heap; a 146.5 kB heap also passed 20 of 20 (`ports/mongoose-am243/logs/size.txt`, `heap150k-run.txt`).
- The SDK's iperf server receives at 93.1 Mbit/s with and without Mongoose; the cause of that ceiling was not found (`ports/mongoose-am243/logs/baseline-iperf.txt`, `proof-run1.txt`).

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

<!-- ports:start (tools/render_ports.py) -->
## Ports that ran here

Code written for other chips and tools, brought to this board. The files to copy, the command and what you see for each are in `docs/ports.md`; the method and a prompt to port your own are there too. Works ran and did what it should; Runs in part names the part that ran.

| Port | Status | Result | Evidence |
|---|---|---|---|
| Apache NuttX 13.1.1 on the LP-AM243 | Works | Apache NuttX 13.1.1 reaches the NuttShell prompt on one Cortex-R5F core of the LP-AM243, 0.20 s after the RAM load, and upstream's ostest runs 30 test sections and exits with status 0 in each of 3 runs (14 of 14 host checks each time). NuttX had no AM64x or AM243x support; the port adapts its AM67 layer. Load size 216,228 bytes; a thread switch takes 330.8 cycles (0.413 us) yielding and 422.2 cycles (0.528 us) through a semaphore, against 202.5 and 360.1 for ThreadX on the same core. | `ports/nuttx-am243/README.md` |
| Audio DSP and codec blocks on one Cortex-R5F of the LP-AM243 | Works | Opus, SpeexDSP, libebur128, RNNoise, CMSIS-DSP biquads, FIRs and FFTs, and own channel mixes, limiter gain law, compressor, delay line, crossover, long FIR convolution and NLMS echo canceller ran on one Cortex-R5F core at 800 MHz, each block alone with its output checked against a reference: a host reference for the filter, FFT, codec, resampler, echo canceller, noise suppression, loudness and crossover blocks, and a plain reference in the same image for the mixes, gain law, compressor, delay, convolution and NLMS blocks; the largest is RNNoise with int8 weights at 69.1 percent of one core, every other block is 42.2 percent or less. | `ports/audio-dsp-r5f/README.md` |
| Eclipse ThreadX 6.5.2 on the LP-AM243 | Works | Eclipse ThreadX 6.5.2, unmodified, runs on one Cortex-R5F core of the LP-AM243: upstream's eight-thread sample passes 26 of 26 host checks in each of 3 runs, including an exact queue check on 3,000,000 snapshots; a thread switch takes 202.5 cycles (0.253 us), interrupt to thread has a median of 1.69 us; 92.5 kB of load size. With the same flags and timing, FreeRTOS's semaphore switch is 5.5 times slower with TI's configuration and 2.3 times slower with its latency option on. | `ports/threadx-am243/README.md` |
| Mongoose 7.24 device dashboard, REST and MQTT on the LP-AM243 | Works | Mongoose 7.24, unmodified, serves a device dashboard, a REST endpoint with live board values and a 1 MiB download from the LP-AM243's R5F over the SDK's lwIP sockets, and publishes to a Mosquitto broker twice a second: 20 of 20 host checks pass in each of 3 fresh RAM loads, the first HTTP reply comes 13.5 s after the load (median) (the DHCP address), and a 1 MiB download runs at 9.9 MB/s. | `ports/mongoose-am243/README.md` |
| Post-quantum key exchange and signatures on seven boards: LP-CC1354P10-1, LP-EM-CC2340R5, LP-AM243, LP-MSPM0G3519, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-MSPM0G5187 | Works | ML-KEM-768 key exchange passes NIST's known-answer vectors on seven boards and ML-DSA-44 signatures on six, from a 36 kB Cortex-M0+ to an 800 MHz Cortex-R5F; the LP-CC1354P10-1 also agrees a key with a Mac. | `cc1354p10/pqc-join/README.md` |
| RunCPM (CP/M 2.2 and a Z80) on the LP-AM243 | Works | RunCPM, unchanged, boots a CP/M 2.2 prompt in 2.2 s on one Cortex-R5F core of the LP-AM243 with a 640 kB RAM disk; its Z80 passes all 67 ZEXDOC groups in each of 3 runs in 331 s (46.7 billion T-states, 141 MHz of Z80, 35 times a 4 MHz Z80); 147.6 kB image, 782.6 kB RAM; flash not written. | `ports/runcpm/README.md` |
| SQLite 3.54.1 on the LP-AM243 | Works | SQLite 3.54.1, unmodified, runs bare metal on one Cortex-R5F core of the LP-AM243 with an in-memory database and a SQL prompt on the serial port: 525 kB image, 672 kB heap, 10,000 inserts in 95 ms (105,800 a second), 55 of 55 statements equal the Mac's sqlite3 in each of 3 runs, and an out-of-memory statement returns an error with the prompt still alive. | `ports/sqlite/README.md` |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | `ports/ulisp/README.md` |
| WAMR 2.4.6 (WebAssembly Micro Runtime) on the LP-AM243 | Works | WAMR 2.4.6, unmodified, runs WebAssembly bare metal on one Cortex-R5F core of the LP-AM243 in a classic and a fast interpreter build (135.4 kB and 142.1 kB images, 640 kB pool): fib(20) takes 11.9 ms classic and 8.6 ms fast against 0.25 ms in C on the same core (47 and 34 times), 98 of 98 checks against the same .wasm in node pass in each of 3 runs per interpreter, including 17 traps with the prompt still alive and a 6,400 kB module refused cleanly. | `ports/wamr/README.md` |
<!-- ports:end -->
