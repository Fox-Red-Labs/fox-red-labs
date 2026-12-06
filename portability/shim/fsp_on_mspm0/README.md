# Renesas FSP (RA) drivers on the LP-MSPM0G3507

Short answer: a header and one C file answer Renesas's `R_IOPORT_*`, `R_SCI_UART_*`, `R_SCI_SPI_*`, `R_SPI_*`, `R_IIC_MASTER_*`, `R_GPT_*` and `R_BSP_SoftwareDelay` calls with MSPM0 DriverLib, so three of Renesas's own RA example projects build for the LP-MSPM0G3507 with no change to their source (1,433 lines). `sci_uart` answers input; `sci_spi` and `iic_master` run to their own sensor checks (`iic_master`'s run check looks only for its banner). The table of calls, what differs and the runs is [docs/porting/renesas-fsp.md](../../../docs/porting/renesas-fsp.md).

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-13: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507.

| File | What it is |
|---|---|
| `fr_fsp_mspm0.h`, `fr_fsp_mspm0.c`, `fr_fsp_pins.inc` | FSP's type, enum and call names, re-declared (no Renesas function bodies), for IOPORT, SCI UART, SCI SPI, SPI, IIC master, GPT and the BSP delay; the 256 pin names; force-included by `build.sh` |
| `../mspm0_core/` | the tick, delay, pin table and UART0, SPI1, I2C1 set-up this shim and the NXP shim both call |
| `board/` | what the FSP Configurator writes per project: `hal_data.h` and `hal_data.c` in `board/examples/<name>/`, plus the RTT stand-in and `main` (`fsp_support.c`) |
| `examples/` | Renesas's three examples, copied from `renesas/ra-fsp-examples` at `c74f31f` (BSD-3-Clause); `upstream.json` holds each file's git blob hash |
| `build.sh` | build one example from the terminal: `OUT=$PWD/out ./build.sh sci_uart [-DFR_RTT_TO_UART0]` |
| `logs/` | the run of each example and the build sizes |
| `LICENSE-Renesas-examples.txt` | the BSD-3-Clause license file of `renesas/ra-fsp-examples` at that commit, and the copyright line of the three examples |

To rebuild you need the MSPM0 SDK 2.11, SysConfig 1.28 and TI Arm Clang 5.1.1.LTS; `build.sh` finds them as `tools/frl` does (`FRL_MSPM0_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG` override). To run all nine vendor examples on a board, set `FRL_PROBE` to your probe serial and `FRL_PORT` to its backchannel console port, back the board up, and run `../hw_all.sh <outdir>` under the probe lock. Logs go to `<outdir>/logs` (set `LOGDIR=<dir>` to choose); the shipped `logs/` folders are the recorded proof and are not touched.
