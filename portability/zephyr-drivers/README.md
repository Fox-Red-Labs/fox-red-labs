# Stock Zephyr samples on the LP-MSPM0G3519 and LP-MSPM33C321A: driver table

**Short answer.** On the LP-MSPM0G3519, Zephyr's own ADC, PWM, NVS and settings samples run, and its DMA tests pass (`dma_mspm0` 13 of 13, `loop_transfer` 2 pass and 1 skip, `chan_blen_transfer` 4 of 4) with patches 0011 and 0012. The samples need one devicetree overlay each plus two open pull requests (I2C and flash, patches 0001 to 0010), and the settings sample needs a three-line config fragment. The I2C sensor sample builds and waits for a BoosterPack. The LP-MSPM33C321A has run the console UART, GPIO and an I2C probe only: no ADC, flash or PWM driver builds for it, and an I2C read with no device on the bus returns an error at once ([m33/README.md](m33/README.md)).

Terms: [docs/vocab.md](../../docs/vocab.md), questions and fixes in [FAQ.md](FAQ.md). 1 kB = 1,024 bytes. A **devicetree overlay** is a file that changes the board's hardware description for one build. A **PR** is a pull request on GitHub. **`kvss/nvs`** is Zephyr's sample that keeps a counter and a key in flash; **settings** is Zephyr's key-value store sample, which needs a backend such as NVS. **MCUboot** is an open-source bootloader. **HSADC** is the fast ADC block of the LP-MSPM33C321A. **twister** is Zephyr's test runner. Samples ran 2026-11-12 and DMA tests 2026-11-13 on an Intel Mac (macOS 15), one LP-MSPM0G3519 on an XDS110 probe (the DMA tests also on an LP-MSPM0L2228), Zephyr `main` at `f8da8ea37`, Zephyr SDK 0.17.4 GCC 12.2 (`cross-compile` variant), flashing with DSLite from UniFlash 9.6.0.

## Driver table

State words: **Bench-proven** (a stock sample ran on the board and its output was read), **Builds** (links, not run or run without its hardware), **Not done**.

| Driver | LP-MSPM0G3519 | LP-MSPM33C321A | Zephyr source |
|---|---|---|---|
| ADC | Bench-proven, `adc_dt`, 12-bit counts read; accuracy not checked (pin unwired) | Not done: no HSADC driver | MSPM0 ADC12 driver is upstream; nothing for the M33 |
| PWM | Bench-proven for the driver call (`fade_led`, 0 to 100 percent, 500 us period, no error); pin not measured | Not done: PR #119487 adds devicetree nodes only, and `pwm_mspm0.c` does not build for this chip | MSPM0 PWM driver is upstream |
| I2C | Builds (`thermometer` with an HDC2080); reads proven earlier with a touch controller ([portability/zephyr-mspm0](../zephyr-mspm0/README.md)); the sample run waits for the Sensors BoosterPack | Builds: the probe app ran on two boards; a read with no device returns -5 at once; a read that returns data is not shown ([m33/README.md](m33/README.md)) | MSPM0: PR #117311; M33: PR #110526; both open on 2026-11-12 |
| DMA | Bench-proven with patches 0011 and 0012: stock `loop_transfer` and `chan_blen_transfer` pass, memory to memory only | Not done | MSPM0 DMA driver is upstream; the two patches fix it and no PR is open |
| Flash | Bench-proven (the NVS sample's data lives in it) | Not done: no flash driver | MSPM0: PR #91500; M33: none |
| NVS and settings | Bench-proven, `kvss/nvs` and `settings` (NVS backend) | Not done | Zephyr core, needs the flash driver |

Dates and trees: the ADC, PWM, I2C, flash, NVS and settings rows ran 2026-11-12 on `f8da8ea37` plus I2C PR head `87cf66cb0` and flash PR head `f1972733f`. The DMA rows ran 2026-11-13 on a local branch of that tree with patches 0011 and 0012 added (boot line `2084046e2366`).

## What is in this folder

| Path | What |
|---|---|
| `overlays/g3519_*.overlay`, `g3519_board.conf` | One overlay per sample, passed as `-DEXTRA_DTC_OVERLAY_FILE`; the config fragment selects NVS for the settings sample |
| `build.sh` | Builds one sample (`adc`, `fade_led`, `nvs`, `settings`, `thermometer`) |
| `patches/0001` to `0004` | The I2C pull request, re-applied to `f8da8ea37` (`git format-patch`) |
| `patches/0005` to `0010` | The flash pull request, re-applied to `f8da8ea37`, with one devicetree conflict resolved by keeping both sides |
| `patches/0011-*.patch` | DMA driver: channel request, size units, memory-to-memory start; RTC and DMA enabled in the G3519, G3507 and L2228 board files; MCUboot slot no longer the default code partition |
| `patches/0012-*.patch` | DMA memory-to-memory in block mode, destination width no longer shifted twice, and `chan_release` stops the channel |
| `tests/dma_mspm0/` | 13-case DMA test (normal, boundaries, faults) with overlays for the G3519, G3507 and L2228; run on the G3519 and L2228 |
| `m33/` | LP-MSPM33C321A scripts, I2C fix and logs ([m33/README.md](m33/README.md)) |
| `logs/` | Console captures from the runs |

## Set up and build

Set two folders. `ZW` is an empty folder with about 1.5 GB free; `TC` is your Zephyr SDK 0.17.4 folder, which holds `arm-zephyr-eabi`.

```bash
export ZW=$HOME/zephyr-drivers-ws TC=$HOME/zephyr-sdk-0.17.4
```

Clone Zephyr (a blobless clone; the first checkout takes several minutes):

```bash
git clone --filter=blob:none https://github.com/zephyrproject-rtos/zephyr.git "$ZW/zephyr"
```

Pin it:

```bash
cd "$ZW/zephyr" && git checkout f8da8ea37
```

Git reports `HEAD is now at f8da8ea37`. Apply the patches from this folder:

```bash
git am <path to this folder>/patches/*.patch
```

Git prints one `Applying:` line per patch, 12 in all. Create the Python environment:

```bash
python3 -m venv "$ZW/.venv" && . "$ZW/.venv/bin/activate" && pip install west -r scripts/requirements.txt
```

Fetch the modules that `west.yml` pins:

```bash
west init -l . && west update hal_ti cmsis_6 picolibc --narrow -o=--depth=1
```

Build one sample from the repo root:

```bash
portability/zephyr-drivers/build.sh fade_led
```

`west` ends with a memory table (flash and RAM used) and writes `zephyr/zephyr.hex` under `$OUT`, which defaults to `${TMPDIR:-/tmp}/zephyr-drivers/fade_led`. The DMA tests build the same way by hand with `overlays/g3519_dma_loop.overlay`.

Back up the board first, because flashing erases its program:

```bash
python3 tools/benchmark/backup.py save mspm0g3519 --probe <probe serial>
```

Flash and capture with the scripts of [portability/zephyr-mspm0](../zephyr-mspm0/README.md) (`run.sh` and `flash.sh`: nRST pulse, DSLite write of a `.bin` padded to 8 bytes, nRST pulse; set them up as that page says):

```bash
PROBE=<probe serial> portability/zephyr-mspm0/run.sh "$OUT/zephyr/zephyr.hex" run.log
```

For `fade_led`, `run.log` holds `PWM-based LED fade. Found 1 LEDs` and then `LED 0: Using pulse width 0%`, rising to 100% and back (`logs/g3519-fade.txt`). For `adc`, it holds lines like `adc@40000000, channel 2: 347 = 0 mV` (`logs/g3519-adc.txt`). For `nvs`, `Reboot_counter` counts up to 5 and the sample prints `Reboot counter reached max value` (`logs/g3519-nvs-boot1.txt`).

## Gotchas

Each row has a FAQ entry with the facts and the cause tag.

| What you see | Cause | Do this |
|---|---|---|
| `fade_led` fails with the upstream 20 ms period | A 16-bit timer at 80 MHz counts at most 819.2 us (computed). The driver's own error text was seen on the console and not saved. | Use a period of 500 us in the overlay; a 50 Hz servo needs a different timer or a driver change |
| The image flashes and nothing runs | An image linked at 0x8000 for MCUboot has no bootloader to start it (seen, not saved). | Overlay `/delete-property/ zephyr,code-partition;` |
| `save <alpha/beta/voltage> key directly: fail (err -2)` in the `settings` sample | The sample selects no settings backend on this board. | Add `g3519_board.conf` (`CONFIG_FLASH=y CONFIG_FLASH_MAP=y CONFIG_NVS=y`) |
| `adc_dt` prints `= 0 mV` | Suspected: the overlay sets no `vref`; adding one was not tried. | Read the raw count |
| `Device hdc2080@40 is not ready` | Suspected: no Sensors BoosterPack fitted. | Fit the pack; the overlay holds PA25 low, the pack's HDC2080 power switch |
| DMA test: `this platform do not support the dma channel`, then `ERROR: unfinished transfer` | The upstream driver never set up its DMA context and ran memory-to-memory one element per trigger. | Apply patches 0011 and 0012 |
| OpenOCD shows reset values for DMA registers while a Zephyr image runs | Suspected: OpenOCD's `init` restarts the image. | Read peripheral registers only from an image halted by its own breakpoint |

## Not checked

The ADC against a known voltage, PWM on a pin, the HDC2080 reading, DMA peripheral transfers, `dma_mspm0` on the LP-MSPM0G3507, anything beyond the console, GPIO and I2C probe on the LP-MSPM33C321A, 400 kHz I2C, and the first-boot behavior of the NVS sample after a power cycle (only software resets).

## License

Zephyr is Apache-2.0. Patches 0001 to 0010 are other authors' pull requests; the overlays, `build.sh`, patches 0011 and 0012 and logs are this repo's.

## Next step

To get an HDC2080 temperature, fit the Sensors BoosterPack on the LP-MSPM0G3519, run `portability/zephyr-drivers/build.sh thermometer`, flash the image as above and read the console. Changes that could go upstream are listed in upstream-candidates.md.
