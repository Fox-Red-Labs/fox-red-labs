# Do TI's CC1407P Zephyr samples build for the LP-EM-CC2755P10?

Answer: yes, with the overlay in this folder in place of TI's shield. As shipped, `west build --shield ti_bp_cc140xp` for `lp_em_cc2755p10` stops with `undefined node label 'boosterpack_spi'`. With the overlay, four samples from TI's simplelink-zephyr v3.7.0-ti-1.00.01_ga build (rf_diagnostics, genfsk_tx, genfsk_rx, carrier_wave). They were flashed and started on 2026-10-24 with no radio fitted, so nothing has been sent or received over the air.

Terms: [vocab](../../docs/vocab.md). Errors and fixes: [cc2755p10/FAQ.md](../../cc2755p10/FAQ.md). **CC1407P** is TI's sub-1 GHz radio, here on the BP-CC1407P-9-FE BoosterPack. **west** is Zephyr's build command. **Shield** is Zephyr's word for the devicetree file of a plug-on board. An **overlay** is a small devicetree file added on top of the board's own. Board page: [foxredlabs.dev/board-cc2755p10](https://foxredlabs.dev/board-cc2755p10).

## What is here

| File | What it does |
|---|---|
| `boards/lp_em_cc2755p10.overlay` | Declares the radio on the board's own SPI0 and GPIO pins, the same pin map TI's fix-up uses for the LP-EM-CC2745R10-Q1 |
| `boards/rf_diagnostics-8mhz.overlay` | Lowers the SPI clock to 8 MHz for the rf_diagnostics sample, as TI's sample overlay does on the CC2745R10-Q1 |

## Why the shield does not work as shipped

If you see `undefined node label 'boosterpack_spi'` from `west build --shield ti_bp_cc140xp` for `lp_em_cc2755p10`: TI's Zephyr fork (simplelink-zephyr v3.7.0-ti-1.00.01_ga) ships the shield with a board fix-up for the LP-EM-CC2745R10-Q1 only, and the LP-EM-CC2755P10 board file defines `boosterpack_header` but not `boosterpack_spi`.

## Build

Run `west build` for the sample from the top of this repository with no `--shield`, and pass the overlay as an extra build setting:

```
-DEXTRA_DTC_OVERLAY_FILE=ports/cc1407p-zephyr/boards/lp_em_cc2755p10.overlay
```

For rf_diagnostics, pass `boards/rf_diagnostics-8mhz.overlay` in the same setting as well.

On the Intel Mac used here, which builds with a cross-compile toolchain in place of the Zephyr SDK, also add `-DTOOLCHAIN_HAS_NEWLIB=ON -DCONFIG_NEWLIB_LIBC=y`: the samples need `strtok`, `sscanf` and `rand`.

Hardware, when a radio is fitted: take the red LED jumper off, and run one wire from BoosterPack pin 23 to pin 10.

## If it prints nothing

With no BP-CC1407P on the header, TI's host driver waits forever for the radio's first reply. rf_diagnostics prints `RF Diagnostics Example` and stops; the other three print nothing. The full entry is in the [FAQ](../../cc2755p10/FAQ.md).

## Related

- The plain-C host for the same radio on this board: [cc2755p10/host-cc1407p](../../cc2755p10/host-cc1407p/README.md), with its run in [docs/experiments/2026-10-24-cc2755p10-cc1407p-host-on-silicon.md](../../docs/experiments/2026-10-24-cc2755p10-cc1407p-host-on-silicon.md).
- The portable host driver every board shares: [portability/cc1407p-host](../../portability/cc1407p-host/README.md).
- The same radio sending and receiving on an MSPM0 LaunchPad kit: [mspm0g5187/radio](../../mspm0g5187/radio/README.md).

Ran it with a radio fitted? [Show and tell](https://github.com/Fox-Red-Labs/fox-red-labs/discussions/categories/show-and-tell) takes a photo and a line or two, and [a report](https://github.com/Fox-Red-Labs/fox-red-labs/issues/new/choose) takes what broke.
