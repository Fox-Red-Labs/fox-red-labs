# Stock Zephyr samples on the LP-MSPM0G3519: questions

Back to [README.md](README.md). Terms: [docs/vocab.md](../../docs/vocab.md).

### `fade_led` fails on the LP-MSPM0G3519 with the upstream 20 ms period. What period works?

Use 500 us. The PWM driver counts a 16-bit timer from the 80 MHz bus clock, so the longest period is 819.2 us (65,536 counts at 80 MHz, computed). The run with a 20 ms period failed on 2026-11-12; the console text was seen and not saved, so it is not quoted here. Setting `ti,clk-prescaler` on TIMA1 was tried once and did not change the result (not saved). With 500 us, `fade_led` stepped 0 to 100 percent with no driver error (`logs/g3519-fade.txt`). A 50 Hz servo needs a different timer or a driver change. Not checked: the pin on an oscilloscope.

### The image flashes and nothing runs

Delete the code-partition choice in the overlay: `/delete-property/ zephyr,code-partition;` (`overlays/g3519_nvs.overlay`). The flash pull request #91500 puts the code partition at 0x8000 for MCUboot, and an image linked there has no bootloader to start it. The failure was seen on 2026-11-12 and not saved; the fix is the overlay the NVS and settings logs were taken with.

### `save <alpha/beta/voltage> key directly: fail (err -2)` in the settings sample

Add `overlays/g3519_board.conf` (`CONFIG_FLASH=y`, `CONFIG_FLASH_MAP=y`, `CONFIG_NVS=y`). The sample selects no settings backend on this board. `logs/g3519-settings.txt` holds both runs: every save prints `fail (err -2)` without the fragment, and `OK` with it.

### `adc_dt` prints `adc@40000000, channel 2: 347 = 0 mV`

The count (347) is the 12-bit ADC reading; the millivolt value is 0. The overlay sets no `vref`, which is the suspected reason. Adding `vref = <&vref0>` was not tried. `logs/g3519-adc.txt`. Read the raw count meanwhile; the pin was unwired, so accuracy is not checked.

### `thermometer` prints `Device hdc2080@40 is not ready`

The sample builds and does not hang without the pack. Suspected cause: no Sensors BoosterPack fitted; a run with the pack has not been done. The overlay holds PA25 low, which is the pack's HDC2080 power switch (low is on). `logs/g3519-thermo-nopack.txt`.

### The DMA test prints `this platform do not support the dma channel`, then `ERROR: unfinished transfer`

Apply patches 0011 and 0012 from `patches/`. In the upstream driver, every `dma_request_channel()` failed because its DMA context was never set up (patch 0011), and memory-to-memory ran in single-transfer mode, which moves one element per trigger (patch 0012). With both patches `dma_mspm0` passes 13 of 13, `loop_transfer` 2 pass and 1 skip, `chan_blen_transfer` 4 of 4, on the LP-MSPM0G3519 and the LP-MSPM0L2228. Logs: `logs/g3519-dma.txt` (before), `logs/g3519-dma-mspm0-test-fixed2.txt`, `logs/g3519-dma-loop-transfer-fixed2.txt`, `logs/g3519-dma-chan-blen-fixed2.txt` and the `l2228-` equivalents. More: [the LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md).

### OpenOCD shows reset values for DMA registers while a Zephyr image runs

Read peripheral registers only from an image halted by its own breakpoint. The suspected cause is that OpenOCD's `init` restarts the image, so the read shows the restarted program's first copy. The reading was seen on 2026-11-13; it is described in the [DMA experiment page](../../docs/experiments/2026-11-13-zephyr-mspm0-dma-and-boards.md) and not saved as a log.
