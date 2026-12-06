# NXP MCUXpresso SDK drivers on the LP-MSPM0G3507

Short answer: a header and one C file answer NXP's `fsl_gpio`, `fsl_lpuart`, `fsl_lpspi` and `fsl_lpi2c` calls with MSPM0 DriverLib, so six of NXP's own SDK examples build for the LP-MSPM0G3507 with no change to their source (922 lines), and each prints the text its run check looks for, which is a banner or message match, not a check of the data behind it (the S2 interrupt, the SPI pads and the I2C data path were not exercised). The table of calls, what differs and the runs is [docs/porting/nxp-mcuxpresso.md](../../../docs/porting/nxp-mcuxpresso.md).

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-13: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507.

| File | What it is |
|---|---|
| `fr_mcux_mspm0.h`, `fr_mcux_mspm0.c` | NXP's type, enum and call names, re-declared (no NXP function bodies), for GPIO, LPUART, LPSPI and LPI2C (controller), `SDK_DelayAtLeastUs`, `EnableIRQ` and `PRINTF`; force-included by `build.sh` |
| `../mspm0_core/` | the tick, delay, pin table and UART0, SPI1, I2C1 set-up this shim and the Renesas shim both call |
| `include/` | header-name forwarders (`fsl_gpio.h`, `fsl_lpuart.h`, and the rest) |
| `board/` | what NXP keeps per board: `board.h`, `pin_mux.h`, `clock_config.h`, and an `app.h` per example in `board/examples/` |
| `examples/` | NXP's six examples, copied from `nxp-mcuxpresso/mcuxsdk-examples` at `7f27ca7` (BSD-3-Clause); `upstream.json` holds each file's git blob hash |
| `build.sh` | build one example from the terminal: `OUT=$PWD/out ./build.sh lpuart_polling [-DFR_SPI_LOOPBACK]` |
| `logs/` | the run of each example, the build sizes and the LED pin read-back |
| `LICENSE-NXP-examples.txt` | BSD-3-Clause text and the copyright lines of NXP's six example files |

To rebuild you need the MSPM0 SDK 2.11, SysConfig 1.28 and TI Arm Clang 5.1.1.LTS; `build.sh` finds them as `tools/frl` does (`FRL_MSPM0_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG` override). To run all nine vendor examples on a board, set `FRL_PROBE` to your probe serial and `FRL_PORT` to its backchannel console port, back the board up, and run `../hw_all.sh <outdir>` under the probe lock. Logs go to `<outdir>/logs` (set `LOGDIR=<dir>` to choose); the shipped `logs/` folders are the recorded proof and are not touched.
