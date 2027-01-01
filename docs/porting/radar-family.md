# Moving radar code between TI's IWRL6432, IWRL6432AOP, IWRL1432, AWRL6432 and AWRL1432

> **Not in this repository:** `tools/port/tricks.py`. The steps on this page that use it will not run from a clone.

The presence and people-tracking demo in TI's mmWave L SDK builds for all five chips with no change to its C source. Moving to another chip takes at most 36 changed lines in the project's makefile and SysConfig file, up to 5 changed lines in the radar's cfg file, and no change to host code. Everything below was built on a Mac on 2026-11-13. Nothing was flashed to a radar, so every row is Should work, not Works.

Terms: [vocab](../vocab.md). AOP means antenna on package. A variant is one of the SDK's per-chip project folders. 1 kB = 1,024 bytes. Checked with MMWAVE-L-SDK 05.05.04.02, TI Arm Clang, SysConfig 1.28.0 on macOS.

| | IWRL6432, AWRL6432 | IWRL6432AOP | IWRL1432, AWRL1432 |
|---|---|---|---|
| SDK variant | `xwrL64xx-evm` | `xwrL64xx-aop` | `xwrL14xx-evm` |
| Device define | `-DSOC_XWRL64XX` | `-DSOC_XWRL64XX` | `-DSOC_XWRL14XX` |
| SysConfig | `--device XWRL64XX --package FCCSP` | `--device XWRL64XX --package AOP` | `--device XWRL14XX --package FCCSP` |
| RF patch in the boot image | `xWRL6432` | `xWRL6432_AOP` | `xWRL1432` |
| `main.c`, linker file | reference | unchanged | unchanged |
| Project lines changed | 0 | 9 | 36 |
| cfg lines changed | 1 | 5 | 2 |
| Host parser | unchanged | unchanged | unchanged |
| Build, code and data | 249.5 kB | 249.5 kB | 248.6 kB |
| Band | 57 to 64 GHz | 57 to 63.5 GHz | 76 to 81 GHz |
| Status | Should work | Should work | Should work |

The AWRL parts are the automotive grades of the same chips. They build from their IWRL twin's variant; the SDK has no separate AWRL project. The WCSP package part (`xwrL64xx-wcsp`) takes 10 changed lines and adds `-DSOC_64XXWCSP`.

## Move the firmware

1. Pick the variant folder for the chip from the table. Copy TI's `motion_and_presence_detection` folder and build that variant's makefile, as `portability/radar-family/build/build.sh` does.
2. If you start from one variant and edit it, change four things: the `-DSOC_*` define, the `xwrL64xx` or `xwrL14xx` name in the library lines, the SysConfig `--device` and `--package`, and the RF patch path `rfsfirmware/<patch>/mmwave_rfs_patch_rprc.bin`. Nothing else is needed. 28 of the 36 changed lines on the 1432 are that library name.
3. Leave `main.c` and `linker.cmd` alone. They are byte-identical in all four variants.

The 1432 SysConfig file also drops the flash-size line, keeps a wider RAM retention mask for low-power deep sleep (nine clusters against seven) and drops the timer callback.

## Memory

All five chips have 1 MB of RAM, split into application RAM and radar-cube RAM as 768 and 256, 640 and 384, or 512 and 512 kB (datasheets SWRS298, SWRS323, SWRS296; reference manual SWRU599). The demo's linker file uses the 512 and 512 split in every variant: a 512 kB window for the M4F at address 0x00400000 and 512 kB of radar-cube memory at 0x60000000. The demo's build fills the first two regions of the M4F window and leaves part of the third:

| Variant | Last M4F region used (of 128 kB) | Radar-cube memory used (of 512 kB) |
|---|---|---|
| `xwrL64xx-evm` | 31.8 kB | 377 kB |
| `xwrL64xx-aop` | 31.8 kB | 377 kB |
| `xwrL64xx-wcsp` | 31.6 kB | 377 kB |
| `xwrL14xx-evm` | 30.8 kB | 377 kB |

## Move the cfg file

`python3 portability/radar-family/port_cfg.py <in.cfg> <device> <out.cfg>` makes these changes; `cli_check.py` then checks the result against the SDK source.

- **Every chip on SDK 05.05: `trackingCfg` keeps four values.** `trackingCfg 1 2 100 3 61.4 191.8 250` becomes `trackingCfg 1 2 100 3`. On 05.05 the fifth value is the boresight-filter switch, so `61.4` turns it on, with no error.
- **AOP:** the chip drives one transmitter at a time (datasheet SWRS323), so MIMO moves from BPM to TDM (`chirpComnCfg` value 4 becomes 1). The antenna map becomes TI's AOP map at 2.5 mm: `antGeometryCfg 1 1 1 0 0 1 1 3 1 2 0 3 2.5 2.5`. All six receive phases become +1, and `steerVecCorr 1 1 1` is added.
- **1432:** the chirp starts 17 GHz higher (`chirpTimingCfg ... 60.5` becomes `77.5`). The sweep is 1.12 GHz, so it stays inside 76 to 81 GHz.

If you see odd speeds, or no effect from the boresight filter, after a cfg that worked on SDK 05.04, check the `trackingCfg` line first.

**Not checked: angle on a 1432.** TI's own 1432 profile keeps the 6432 antenna spacing of 2.418 mm. Half a wavelength at 78 GHz is 1.92 mm. Range and speed do not depend on spacing, but angle and position do, so measure a known target before you trust them on a 1432 board.

## Move the host code

One parser reads all five chips. The demo writes platform word `0xA6432` and the same TLV ids (1, 7, 301, 308, 309, 315) on every chip, so the stream names the family and not the chip. The parser `iwrl6432boost/tools/tlv_parse.py` decodes the frame header, the SDK version in it, both point layouts (TLV 1 floats with TLV 7 side info, and compressed TLV 301), tracks, the track index and the presence zones:

```
python3 iwrl6432boost/tools/tlv_parse.py --summary capture.bin
python3 iwrl6432boost/tools/tlv_parse.py --selftest
```

The self-test builds one frame in each point layout for each of the five chips and checks the decode. It ran on 2026-11-13, and so did `--summary` on three recordings from the IWRL6432BOOST (328, 62 and 242 frames). No recording from another chip exists, so reading the other four chips' streams rests on the SDK source, which writes the same header on all of them.

## Table for tools

The same facts are in `data/porting/apis/mmwave-l-family.json`, in the format the porting table uses. Each define, SysConfig device, RF patch and cfg command maps to an idiom with the replacement per chip, and `python3 tools/port/tricks.py --check` validates the file.

## Where these facts come from

- TI datasheets: IWRL6432 (SWRS298), AWRL6432 (SWRS295), IWRL6432AOP (SWRS323), IWRL1432 (SWRS313), AWRL1432 (SWRS296); technical reference manual SWRU599; board user guide SWRU596. All on ti.com.
- MMWAVE-L-SDK 05.05.04.02 sources and makefiles, diffed across the four variant folders.
- Numbers: `data/results/iwrl6432boost.csv`, tests `port_lines_changed`, `port_flash_bytes` and `port_ram_bytes`; log `portability/radar-family/logs/build-2026-11-13.txt`. Earlier boot-image sizes: [radar family README](../../portability/radar-family/README.md).
