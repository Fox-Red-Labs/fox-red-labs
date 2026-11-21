# Stock Zephyr samples on the MSPM0 and MSPM33: driver table

**Short answer.** Zephyr's own ADC, PWM, NVS and settings samples run on the LP-MSPM0G3519 with only a board overlay. An I2C sensor sample is built and waits for a BoosterPack. DMA memory-to-memory fails. The LP-MSPM33C321A has not been taken past UART and GPIO: it has no ADC, flash or working I2C read driver. Nothing here is sent upstream.

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Run 2026-11-12 on an Intel Mac (macOS 15), one LP-MSPM0G3519 on an XDS110 probe, Zephyr `main` `f8da8ea37` (4.5.99, 2026-11-12), `hal_ti` `73657146a`, Zephyr SDK 0.17.4 GCC 12.2 (`cross-compile` variant), DSLite from UniFlash 9.6.0.

## Driver table

State words: **Bench-proven** (a stock sample ran on the board and its output was read), **Builds** (links, not run or run without its hardware), **Not done**.

| Driver | LP-MSPM0G3519 | LP-MSPM33C321A | Zephyr source |
|---|---|---|---|
| ADC | Bench-proven, `adc_dt`, 12-bit counts read; accuracy not checked (pin unwired) | Not done: no HSADC driver | MSPM0 ADC12 is upstream; nothing for the M33 |
| PWM | Bench-proven for the driver call (`fade_led`, 0 to 100 percent, no error); pin not measured | Not done: PR #119487 conflicts with the GPIO and I2C PRs | MSPM0 PWM is upstream |
| I2C | Builds (`thermometer` with an HDC2080); reads proven earlier with a touch controller ([portability/zephyr-mspm0](../zephyr-mspm0/README.md)); sample run waits for the Sensors BoosterPack | Not done: writes return, reads hang (MicroPython port) | MSPM0: open PR #117311; M33: open PR #110526 |
| DMA | Bench-proven with patches 0011 and 0012: stock `loop_transfer` and `chan_blen_transfer` pass, memory to memory only | Not done | MSPM0 DMA is upstream |
| Flash | Bench-proven (the NVS sample's data lives in it) | Not done: no flash driver | MSPM0: open PR #91500; M33: none |
| NVS and settings | Bench-proven, `kvss/nvs` and `settings` (NVS backend) | Not done | Zephyr core, needs the flash driver |

Dates and commits: every row above ran or built on 2026-11-12 against `f8da8ea37`, plus I2C PR head `87cf66cb0` and flash PR head `f1972733f`.

## What is in this folder

| Path | What |
|---|---|
| `overlays/g3519_*.overlay`, `g3519_board.conf` | One overlay per sample, passed as `-DEXTRA_DTC_OVERLAY_FILE`; the config fragment selects NVS for the settings sample |
| `build.sh` | Builds one sample (`adc`, `fade_led`, `nvs`, `settings`, `thermometer`) |
| `patches/` | The two open pull requests as applied to `f8da8ea37` (`git format-patch`; the PR authors' work, with one hand-resolved devicetree conflict set); the DMA test overlay builds the same way by hand |
| `patches/0011-*.patch` | DMA driver fix (channel request, size units, memory-to-memory start), RTC and DMA enabled on the G3519, G3507 and L2228, MCUboot slot no longer the default code partition. Ran 2026-11-13 (E340): channel granted. Zephyr branch `frl/zephyr-gap-2026-11-13` on the Seagate checkout |
| `patches/0012-*.patch` | DMA memory-to-memory in block mode (single mode moved one element per trigger) and the destination width no longer shifted twice; `chan_release` stops the channel. With it `dma_mspm0` 13 of 13, `loop_transfer` 2 pass 1 skip, `chan_blen_transfer` 4 of 4 on the G3519 and L2228 (E340) |
| `tests/dma_mspm0/` | 13-case DMA test (normal, boundaries, faults) for three MSPM0 boards: `twister -T <path> -p lp_mspm0g3519 --force-toolchain` |
| `logs/` | Console captures from the runs |

Flash and capture use the same scripts as [portability/zephyr-mspm0](../zephyr-mspm0/README.md) (`run.sh`, `flash.sh`: nRST pulse, DSLite write of a `.bin` padded to 8 bytes, nRST pulse). Back up first with `python3 tools/benchmark/backup.py save mspm0g3519 --probe <serial>`.

## Set up and build

```bash
git clone --depth 1 https://github.com/zephyrproject-rtos/zephyr.git $ZW/zephyr && cd $ZW/zephyr
git checkout f8da8ea37; git am <this folder>/patches/*.patch
# modules at the revisions in west.yml: hal_ti 73657146a, cmsis_6 1c1840af7, picolibc 01254932e
ZW=<workspace> TC=<toolchain folder> <this folder>/build.sh fade_led
```

Images: ADC 17.8 kB flash, 4.1 kB RAM; `fade_led` 26.1 kB, 6.1 kB; `nvs` 28.3 kB, 5.2 kB; `settings` 25.8 kB, 4.5 kB (linker summaries).

## Gotchas

| What you see | Cause | Do this |
|---|---|---|
| `pwm_mspm0: period cycles exceeds 16-bit timer limit`, error -134 | The PWM driver counts a 16-bit timer from the 80 MHz clock: 819 us is the longest period. Changing `ti,clk-prescaler` on TIMA1 did not help | Use a period of 500 us in the overlay; a 50 Hz servo needs a different timer or a driver change |
| The image flashes and nothing runs | Pull request #91500 links code at 0x8000 for MCUboot | Overlay `/delete-property/ zephyr,code-partition;` |
| `settings` sample: every save fails with -2 | No settings backend selected on this board | `CONFIG_FLASH=y CONFIG_FLASH_MAP=y CONFIG_NVS=y` |
| `adc_dt` prints `= 0 mV` | No `vref` property on `adc0` | Read the raw count, or add `vref = <&vref0>` |
| `thermometer` prints `Device hdc2080@40 is not ready` | No Sensors BoosterPack fitted (or PA25 high: the pack's HDC2080 power switch is low = on) | Fit the pack; the overlay hogs PA25 low |
| `dma loop_transfer`: "this platform do not support the dma channel", then "unfinished transfer" | Driver never set up its DMA context; memory-to-memory ran in single-transfer mode | Patches 0011 and 0012 (E340) |
| OpenOCD shows reset values while a Zephyr image runs | `init` resets the core | Read peripheral registers only from an image halted by its own breakpoint |

## Upstreamable pieces (no pull request opened)

TI's contribution policy is checked before anything is sent.

- The `thermometer`, `adc_dt` and `fade_led` overlays as `boards/` overlays for `lp_mspm0g3519`, and `adc0`/`pwma1` enabled in the board file with the 500 us note (a board change on top of #123497, already open).
- `CONFIG_FLASH`, `CONFIG_FLASH_MAP` and `CONFIG_NVS` in the G3519 board defconfig so the settings sample gets a backend.
- The `zephyr,code-partition` choice: boards without a bootloader should not link at the MCUboot slot (review comment on #91500).
- A PWM driver change for periods above 819 us (use the timer prescaler where the timer has one).
- Not ours to send: the I2C (#117311) and flash (#91500) drivers belong to their authors.

## Not checked

The ADC against a known voltage, PWM on a pin, the HDC2080 reading, DMA peripheral transfers, anything on the LP-MSPM33C321A, 400 kHz I2C, and the first-boot behavior of the NVS sample after a power cycle (only software resets).

## License

Zephyr is Apache-2.0. The patches are other authors' pull requests; the overlays, `build.sh` and logs are this repo's.
