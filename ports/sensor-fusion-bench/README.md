# Sensor-fusion update cost on the Cortex-M0+, Cortex-M33, Cortex-R5F and C28x

One 9-axis update of the open-source Fusion library takes 19.8k cycles (248 microseconds at 80 MHz) on the LP-MSPM0G3507, whose Cortex-M0+ has no FPU. On the LP-MSPM33C321A, whose Cortex-M33 has one, it takes 432 cycles (2.7 microseconds at 160 MHz). The LP-AM243 takes 279 (0.35 microseconds at 800 MHz) and the LAUNCHXL-F2800137 1.57k (13.1 microseconds at 120 MHz). **Status: Works,** in 3 of 3 runs on each of the four boards.

| Per update, steady state, `-Os`, code in RAM | LP-AM243, Cortex-R5F, FPU | LAUNCHXL-F2800137, C28x, FPU |
|---|--:|--:|
| 9-axis, measured | 279 cycles, 0.35 microseconds | 1.57k cycles, 13.1 microseconds |
| 6-axis, measured | 211 cycles, 0.26 microseconds | 1.14k cycles, 9.5 microseconds |
| Checksum equal to the Mac's | 9-axis yes, 6-axis yes | 9-axis yes, 6-axis no |

The C28x ran 256 input rows over and over, because the full table does not fit in its RAM.

The two MSP boards ran from flash and were also emulated:

| Per update, steady state, `-Os` | LP-MSPM0G3507, Cortex-M0+, no FPU | LP-MSPM33C321A, Cortex-M33, FPU |
|---|--:|--:|
| 9-axis, measured | 19.8k cycles, 248 microseconds | 432 cycles, 2.70 microseconds |
| 6-axis, measured | 12.7k cycles, 159 microseconds | 343 cycles, 2.14 microseconds |
| 9-axis, emulated | 12.7k instructions | 247 instructions |
| 9-axis result bits equal to the Mac's, emulated | 141 of 1,024 updates | 1,024 of 1,024 updates |
| Image, with a 36.0 kB input table | 50.1 kB flash, 2.2 kB RAM | 43.6 kB flash, 2.1 kB RAM |

A 100 Hz 9-axis filter uses 2.5 percent of the Cortex-M0+ (computed). Logs: `logs/board-*-summary.txt`, `logs/emu-*-Os.json`, `logs/size-*.txt`. Board runs, method and limits: [RESULTS-BOARD.md](RESULTS-BOARD.md). Every variant, size and emulated value: [RESULTS.md](RESULTS.md).

Terms: [vocab](../../docs/vocab.md). Board FAQs: [LP-MSPM0G3507](../../mspm0g3507/FAQ.md), [LP-MSPM33C321A](../../mspm33c321a/FAQ.md). **Fusion** is the attitude library by x-io Technologies. An **update** is one call that takes a sensor sample and moves the orientation estimate. **9-axis** uses gyroscope, accelerometer and magnetometer; **6-axis** leaves the magnetometer out. A **quaternion** is the four numbers that hold the orientation. **Soft float** is floating-point arithmetic done by library routines. A **unit in the last place** is the smallest step a float can take at its size. **Start-up** is the library's first 3 seconds, 300 updates at 100 Hz. 1 kB = 1,024 bytes.

## What to know before you use it

- **The 6-axis call costs more during start-up.** For the first 3 seconds it sets the heading to zero after every update with `atan2f`, `sinf` and `cosf`. That makes an update 3.2 times as long on the Cortex-M33 (1.08k cycles) and 29 percent longer on the Cortex-M0+ (16.3k cycles).
- **The default square root is the cheaper one on the Cortex-M0+.** `FUSION_USE_NORMAL_SQRT` adds 6 percent more instructions (emulated).
- **The Cortex-M33's 6-axis result differs from the Mac's.** Only 572 of 1,024 updates have equal bits, at most 1.2e-7 apart; the cause is the C library's `atan2f`, `sinf` and `cosf` during start-up ([RESULTS-BOARD.md](RESULTS-BOARD.md)).
- **Cortex-M0+ results differ from a PC in the last bits.** The soft-float add and subtract in the image differ from IEEE single arithmetic by one unit in the last place in about 0.4 percent of calls, for operands between 1e-4 and 1e3 (`logs/softfloat-mspm0g3507-Os.txt`). Answering those two routines with IEEE results makes every 9-axis update match the Mac (`logs/emu-mspm0g3507-Os-ieee-addsub.json`). The largest difference seen is 1.2e-7 on a quaternion of length 1.
- **The library is unmodified on all four cores,** the C28x with its 16-bit `char` included.

## How it works

`src/fb_core.c` feeds recorded sensor rows to the update call. It does no I/O and reads no clock, so the same code runs on a board, on the Mac and in the emulator. The input is rows 0 to 1,023 of the library's own `sensor_data.csv`, recorded with the board at rest. A second input, rows 6,144 to 7,167, has the most motion. Every build has fused multiply-add off.

| File | What it does |
|---|---|
| `src/fb_main.c`, `src/fb_port.h` | The timed run on a board, and the four functions a board supplies |
| `boards/` | Board files and `build.sh` for the four boards, and the Mac reference |
| `host/emulate.py` | Runs a Cortex-M image's benchmark code: result bits, instruction counts, the Cortex-M0+ timing model |
| `host/board_run.py` | Resets a flashed board, reads its console and checks the result, 3 times |
| `tests/` | Five host tests, and the soft-float comparison |

On a board the cost is the best of 5 passes minus the best pass of an empty loop.

## What this does not show

- Energy, or cycles for the `-O2`, normal-square-root and moving-input builds on a board.
- More than one board of each type.
- The C28x running from flash, or with the full input table.
- Why the soft-float add and subtract differ from IEEE.

## Reproduce

Run from the repository root. Only the last block touches a board. `fetch.sh` and the `pip` line need a network.

```bash
cd ports/sensor-fusion-bench
./fetch.sh
bash host/build_host.sh out-work/host
out-work/host/fb_host out-work/host/trace.bin
```

You should see `"sum9": "b00c3c8d"`, the checksum of the Mac's 9-axis result.

```bash
python3 -m venv out-work/venv && out-work/venv/bin/pip install numpy unicorn pyelftools ./out-work/fusion
out-work/venv/bin/python tests/test_host.py out-work/test-host
```

You should see `Ran 5 tests` and `OK`.

```bash
boards/mspm0g3507/build.sh Os
boards/mspm33c321a/build.sh Os
```

You should see one size line per build.

```bash
out-work/venv/bin/python host/emulate.py out-work/mspm0g3507-Os/fb.out --cpu m0plus --ref out-work/host/trace.bin --selfcheck
out-work/venv/bin/python host/emulate.py out-work/mspm33c321a-Os/fb.out --cpu m33 --ref out-work/host/trace.bin --selfcheck
```

You should see `"sum9": "06e9a223"` for the Cortex-M0+, `"updates_equal_bits_9axis": 1024` for the Cortex-M33, and `"selfcheck_ok": true` for both.

```bash
out-work/venv/bin/python host/emulate.py out-work/mspm0g3507-Os/fb.out --cpu m0plus --ref out-work/host/trace.bin --ieee-addsub
out-work/venv/bin/python tests/softfloat_vs_ieee.py out-work/mspm0g3507-Os/fb.out 50000
```

You should see `"updates_equal_bits_9axis": 1024`, then `"different": 179` for `__aeabi_fadd` and 203 for `__aeabi_fsub`.

Other builds: `boards/mspm0g3507/build.sh O2`, `boards/mspm0g3507/build.sh Os normal-sqrt`, `boards/am243x/build.sh Os`, and `FB_RAM=1 boards/f2800137/build.sh Os` for the C28x RAM image. A normal-square-root image needs a reference built the same way: `bash host/build_host.sh out-work/host-sqrt -DFUSION_USE_NORMAL_SQRT`.

## FAQ

**`updates_equal_bits_9axis` is 141 on the Cortex-M0+, not 1024.** Expected. Compare within a tolerance, not bit for bit. With `--ieee-addsub` all 1,024 match.

**The result is 1.2e-4 away from the author's Python package.** That package's `setup.py` sets `FUSION_USE_NORMAL_SQRT`. Build with the same setting and the largest difference is 1.4e-9 (`logs/host-imufusion-default-build.txt`, `logs/host-test.txt`).

**6-axis updates are slow for the first 3 seconds.** The library is in its start-up phase. Call `FusionAhrsSkipStartup()` if the first orientation is known.

**`Mac busy (load N): not compiling`.** The MSP build scripts wait for a quiet machine. Run again later, or set `FB_IGNORE_LOAD=1`.

**`gen_table: ... is not the pinned file`.** The recorded data is not the copy from Fusion 1.3.4. Run `./fetch.sh`.

## Run it on a board

Needs CCStudio on a Mac. Back up the board, then flash `out-work/<board>-Os/fb.out` the way that board's guide says: [LP-MSPM0G3507](../../mspm0g3507/AGENTS.md), [LP-MSPM33C321A](../../mspm33c321a/AGENTS.md). `/Applications/ti/ccs*/ccs/ccs_base/common/uscif/xds110/xdsdfu -e` prints the probe serial after `Serial Num`. Run the line for your board; the script refuses to write into `logs/`, which holds the kept runs:

```bash
mkdir -p out-work/board-logs
python3 host/board_run.py --serial <probe serial> --board mspm0g3507 --sum9 06e9a223 --out out-work/board-logs
python3 host/board_run.py --serial <probe serial> --board mspm33c321a --sum9 b00c3c8d --out out-work/board-logs
```

You should see `run 1: PASS` with the checksum and the cycle counts, the same for runs 2 and 3, then `3 of 3 runs passed`. The script resets the board through its probe before each run.

The LP-AM243 and the C28x run from RAM, so nothing is written to flash. `--load` is the command that loads and starts the image. From the repository root:

```bash
RUN=$(python3 tools/frl/toolpath.py ccs_scripting); export FRL_PROBE=<probe serial>; P=$PWD/ports/sensor-fusion-bench
mkdir -p $P/out-work/board-logs
python3 $P/host/board_run.py --serial $FRL_PROBE --board am243x --sum9 b00c3c8d --out $P/out-work/board-logs --load "$RUN $PWD/am243x/tools/ram_run.js $P/out-work/am243x-Os/fb.out"
python3 $P/host/board_run.py --serial $FRL_PROBE --board f2800137 --sum9 47c74182 --out $P/out-work/board-logs --load "$RUN $PWD/ports/stream-scope-f2800137/host/load.js $P/out-work/f2800137-Os-ram/fb.out"
```

## Versions and license

Fusion 1.3.4 at commit `1c688c3`, unmodified. TI Arm Clang 5.1.1.LTS (Cortex-R5F: 4.0.4), TI C2000 compiler 25.11.1.LTS, MSPM0 SDK 2.11.00.07, MSPM33 SDK 1.04.00.00, C2000Ware 26.02.00.00, MCU+ SDK for AM243x 12.01.00.33, SysConfig 1.28.0, Unicorn 2.1.4 (`logs/tool-versions.txt`). Checked 2026-12-14 on a Mac (Apple silicon, macOS 26). Files here are BSD-3-Clause. Fusion is MIT and is fetched, not copied in.
