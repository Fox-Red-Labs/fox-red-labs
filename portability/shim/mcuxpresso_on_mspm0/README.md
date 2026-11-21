# NXP MCUXpresso SDK drivers on the LP-MSPM0G3507

Short answer: a header and one C file answer NXP's `fsl_gpio`, `fsl_lpuart`, `fsl_lpspi` and `fsl_lpi2c` calls with MSPM0 DriverLib, so six of NXP's own SDK examples build for the LP-MSPM0G3507 with no change to their source (922 lines) and pass their run checks. The table of calls, what differs and the runs is [docs/porting/nxp-mcuxpresso.md](../../../docs/porting/nxp-mcuxpresso.md).

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-13: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507.

| File | What it is |
|---|---|
| `fr_mcux_mspm0.h`, `fr_mcux_mspm0.c` | NXP's types, enums and call names for GPIO, LPUART, LPSPI and LPI2C (controller), `SDK_DelayAtLeastUs`, `EnableIRQ` and `PRINTF`; force-included by `build.sh` |
| `../mspm0_core/` | the tick, delay, pin table and UART0, SPI1, I2C1 set-up this shim and the Renesas shim both call |
| `include/` | header-name forwarders (`fsl_gpio.h`, `fsl_lpuart.h`, and the rest) |
| `board/` | what NXP keeps per board: `board.h`, `pin_mux.h`, `clock_config.h`, and an `app.h` per example in `board/examples/` |
| `examples/` | NXP's six examples, copied from `nxp-mcuxpresso/mcuxsdk-examples` at `7f27ca7` (BSD-3-Clause); `upstream.json` holds each file's git blob hash |
| `build.sh` | build one example from the terminal: `OUT=$PWD/out ./build.sh lpuart_polling [-DFR_SPI_LOOPBACK]` |
| `logs/` | the run of each example, the build sizes and the LED pin read-back |

Run all nine vendor examples on the board with `../hw_all.sh <outdir>` under the probe lock (back the board up first).
