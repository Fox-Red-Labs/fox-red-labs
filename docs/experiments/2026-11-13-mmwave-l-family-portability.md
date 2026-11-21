<!-- experiment
id: E348
board: IWRL6432BOOST
date: 2026-11-13
status: in progress
reached: link
line: TI's presence and tracking demo builds unchanged for all five mmWave L chips (IWRL6432, IWRL6432AOP, IWRL1432, AWRL6432, AWRL1432) with at most 36 changed project lines and 5 changed cfg lines, and one host parser reads every chip's stream, but no chip other than the IWRL6432 has run it, so the angle on a 1432 and every other-chip run stay unchecked.
stop: unknown
-->
# How many lines change to move the radar presence demo and its host code across TI's five mmWave L chips?

**Short answer.** At most 36 project lines, 5 cfg lines and no C source. Built on a Mac for four SDK variants; not run on any radar.

Terms: [vocab](../vocab.md). AOP means antenna on package. 1 kB = 1,024 bytes. Guide: [Moving radar code between TI's mmWave L chips](../porting/radar-family.md).

**Question.** Can code written for one chip of TI's mmWave L family (IWRL6432, IWRL6432AOP, IWRL1432, AWRL6432, AWRL1432) run on another with a translation table and a few lines, the way the repo's other ports work?

**Vendor position.** TI's SDK ships one project folder per variant of the presence demo (`xwrL64xx-evm`, `-aop`, `-wcsp`, `xwrL14xx-evm`) and TI's datasheets give all five chips the same core, accelerator and 1 MB of RAM. TI does not state how many lines separate the variants.

**What was tried.**

- **Build.** MMWAVE-L-SDK 05.05.04.02, TI Arm Clang, SysConfig 1.28.0, `portability/radar-family/build/build.sh`, ELF only (no boot image this time). All four variants link.
- **Lines changed.** A diff of the SDK's variant folders against `xwrL64xx-evm`, and `port_cfg.py` on `people-count-250ms.cfg` (27 lines).
- **Memory.** The linker map of each build.
- **Host.** `iwrl6432boost/tools/tlv_parse.py` extended with `decode_frame`, SDK-version decoding and a `--summary` mode, then run on three recordings.

**Results.**

| Move | Project lines changed | cfg lines changed | Code and data | Last M4F region used (of 128 kB) |
|---|---|---|---|---|
| IWRL6432 (reference) | 0 | 1 | 249.5 kB | 31.8 kB |
| IWRL6432AOP | 9 | 5 | 249.5 kB | 31.8 kB |
| IWRL6432 WCSP | 10 | 1 | 249.4 kB | 31.6 kB |
| IWRL1432 | 36 | 2 | 248.6 kB | 30.8 kB |

- `main.c` and `linker.cmd` are identical in all four variants. On the 1432, 28 of the 36 lines are the library and echo names (`xwrL64xx` to `xwrL14xx`).
- AWRL6432 builds as the IWRL6432 and AWRL1432 as the IWRL1432. The AWRL parts have no variant of their own in the SDK.
- The radar-cube region is 377 of 512 kB on all four.
- Datasheets confirm 1 MB on all five chips and a 512 kB application plus 512 kB radar-cube split that matches the linker file. The IWRL6432AOP runs one transmitter at a time (SWRS323), which is why its cfg moves to TDM.
- The first make pass stopped at the link on every variant with `obj/release/ti_*.obj` missing, and a second pass finished it. `build.sh` now runs it twice.
- Host: every build writes platform `0xA6432`, so the stream names the family and not the chip. The self-test (one frame in each point layout, for each of the five chips) passes; `--summary` read 328, 62 and 242 frames from three IWRL6432BOOST recordings. The old output of the parser is byte-identical (checked on one recording).

**The line.** Nothing above ran on a radar. A flash of the 1432 or AOP build needs those boards, and the radar flash on the IWRL6432BOOST cannot be read back (see [E323](2026-11-10-iwrl6432boost-cc1407p-radio.md)). Unknown: angle accuracy on a 1432, because TI's 1432 profile keeps a 2.418 mm antenna spacing and half a wavelength at 78 GHz is 1.92 mm.

**Things that went wrong on the way, with the fix.**

- `tiarmclang: error: no such file or directory: 'obj/release/ti_dpl_config.obj'` at the link. Run `make` a second time; the generated sources are compiled by then. `build.sh` does this.

**What happens next.** Flash the AOP and 1432 builds when those boards are on USB, then turn each Should work row into Works or a recorded failure, and measure a known target's angle on a 1432.

Rows: `port_lines_changed`, `port_flash_bytes`, `port_ram_bytes` in `data/results/iwrl6432boost.csv`. Table: `data/porting/apis/mmwave-l-family.json`. Log: `portability/radar-family/logs/build-2026-11-13.txt`.
