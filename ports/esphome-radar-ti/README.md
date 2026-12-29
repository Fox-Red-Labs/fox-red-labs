# IWRL6432 people tracker in ESPHome: host replay only

**Host replay only: no radar, no TI board and no Home Assistant took part.** `ti_mmwave_tracker` is an ESPHome external component (an add-on loaded from a folder next to your YAML). It reads the target list that an IWRL6432BOOST people-tracking demo sends over its UART and publishes target count, x, y and distance per target, and occupancy for rectangular zones. On the Mac: 45 of 45 parser checks passed in 3 identical runs, the parser read all 241 complete frames of one real capture, and the compiled ESPHome program published the right count for 328 of 328 replayed frames in each of 3 runs.

**Against the lab's live reader (2026-12-22).** `tools/compare_live.py` runs this parser and `iwrl6432boost/live/radar_live.py` on the same bytes. On six raw captures from the radar the two read the same 2,413 frames and both drop the damaged ones. None of those captures holds a track list. Two of the captures (302 frames) are in `iwrl6432boost/captures/`; the other four (2,111 frames) are untracked files outside the repository. On 2,035 frames rebuilt from 14 saved runs (1,502 targets) they agree on every frame; those bytes are written from what `radar_live.py` decoded, so the byte layout is still untested here (`logs/compare-live-2026-12-22.txt`).

**What the test bytes are.** The replay files are not captures of the track list. `tools/make_replay.py` builds them from two recorded walks, in the 3D track layout (112 bytes per track) read from mmWave L SDK 05.05.04.02 (`source/datapath/dpu/trackerproc/v0/trackerproc.h`, `examples/mmw_demo/mmwave_demo/source/mmwave_demo.h`). The parser was written from the same reading, so a layout mistake common to both passes every replay check. The layout was checked against that SDK source and not against a sensor. The recordings came from the `Presence_Demo` image of SDK 05.04.00.01 and the layout is cited from 05.05.04.02. Nothing shows that the board's people-tracking image is built from that example. The one real capture (the shipped demo, 241 frames) carries TLVs 315 and 319 and no TLV 308: it tests real framing, and the track layout is untested on real bytes.

Terms: [vocab](../../docs/vocab.md). A **TLV** is a type-length-value block in a radar frame; TLV 308 is the target list. A **tracker id** is the number the radar gives each person it follows. A **zone** is a floor rectangle in metres, x to the right and y away from the radar. A **torn frame** is one cut short by lost bytes, so the next frame's start arrives before it ends. A **pseudo-terminal** is a software serial port pair the Mac provides. **Fuzzing** feeds a parser many randomly damaged frames to see whether it crashes. **UBSan** is a compiler check that stops on array overruns at run time. 1 kB = 1,024 bytes.

## What was measured

| What | Number | Conditions | Source |
|---|---|---|---|
| Replay frames parsed | 656 of 656 (2 walks x 328), count, ids, x, y equal the recording | fed 1, 7 and all bytes at a time; bytes built by `make_replay.py` | `logs/test-run1.txt` |
| Real capture | 241 of 241 complete frames parsed; TLV types present 315 and 319, TLV 308 not present; 13 padding bytes per frame | `iwrl6432boost/captures/2026-10-10-shipped-uart-60s.bin`, copied to `tests/data/`; the capture also opens with a fragment and holds one frame torn by lost bytes, both counted and skipped | `logs/test-run1.txt` |
| Host checks | 45 pass, 0 fail, byte-identical in 3 runs | Apple clang 17, `-std=c++11 -O1`, UBSan | `logs/test-run1.txt` to `test-run3.txt` |
| Torn frames | 21 of 328 frames cut at a random byte; 307 parsed; 20 counted as torn and 1 as a bad length (the next frame's first 2 bytes completed a TLV header) | seeded random cuts | `logs/test-run1.txt` |
| Fuzz | 20,000 damaged frames, 5.35 MB, no crash, no UBSan report | seeded | `logs/test-run1.txt` |
| Published count through ESPHome's host UART | 328 of 328 frames in order, 3 runs; 328 of 328 on the second walk | compiled host program, pseudo-terminal at 115,200 8N1, 15 ms between frames | `logs/e2e-host-run1-summary.txt` to `-run3-`, `e2e-host-v2-summary.txt` |
| Slot 1 x, y, distance | 303 frames with a target within the log's 2-decimal rounding (0.006 m; distance 0.05 m); NaN on the 25 empty frames | same | `logs/e2e-host-run1-summary.txt` |
| Stream loss | 6.5 s with no data after the replay: 1 stream-lost line, "Radar occupied" and both zones OFF | same, 5 s timeout | `logs/e2e-host-run1-summary.txt` |
| Parser state | 500 bytes at 8 targets (host `sizeof`) | `sizeof(Parser)` on the Mac | `logs/test-run1.txt` |
| Parser core code | 1.6 kB `__text` | `-Os`, for the Mac's arm64 CPU, not a Cortex-M4F (the radar's CPU) | `logs/core-object-size-host.txt` |
| ESPHome host program | 491.7 kB, same in 3 clean rebuilds of 5, 6 and 5 s | ESPHome 2026.9.1, 3 targets, 2 zones; Mac load average 18 to 26 at the start | `logs/esphome-host-compile-run1.txt` to `-run3.txt` |

## Run it on the Mac

**Step 4 compiles and starts a program that opens a pseudo-terminal and stops it with SIGINT. If you interrupt the script, stop that program by its process id.** Steps 3 and 4 need the venv from step 2.

1. Parser tests (Apple clang, about a minute):

   ```bash
   cd ports/esphome-radar-ti
   bash tests/run_tests.sh all
   ```

   Expected: three `run N ok` lines, each followed by `SUMMARY pass=45 fail=0`.

2. ESPHome in a Python 3.12 venv outside the repo:

   ```bash
   python3.12 -m venv ~/esphome-venv
   ~/esphome-venv/bin/pip install "cbor2<6" esphome==2026.9.1
   ~/esphome-venv/bin/esphome version
   ```

   Expected: `Version: 2026.9.1`.

3. Compile the example for the ESPHome host platform (a program for the Mac, not a board; the first compile also downloads PlatformIO's native platform):

   ```bash
   ~/esphome-venv/bin/esphome compile examples/radar-host.yaml
   ```

   Expected: `Successfully compiled program`.

4. Replay a walk through the compiled program (about 20 s; `--work` is any scratch folder):

   ```bash
   python3 tests/e2e_pty.py --esphome ~/esphome-venv/bin/esphome --yaml examples/radar-host.yaml \
     --work /tmp/radar-e2e tests/data/walk-v1-tracks.bin tests/data/walk-v1-tracks.csv --out e2e.txt
   ```

   Expected first line: `frames written 328, count lines published 328, expected 328, equal in order: True`.

## What the component publishes

- `target_count` (sensor): valid targets in the last frame; NaN after `timeout` (default 5 s) with no frame.
- `targets:` (sensor): per slot `x`, `y`, `distance` in metres; a slot with no target publishes NaN. Slot 1 is the target with the lowest tracker id. `max_targets` (1 to 8, default 4) is the number of slots; with more targets than slots the slots hold the lowest ids and the others raise only the count. All hubs in one config need the same `max_targets`.
- `frames_dropped`, `stream_lost` (sensors, diagnostic): torn or bad-length frames since start; how many times the stream was lost.
- `has_target` and `zones:` (binary sensors, occupancy class): a zone is lit while a target is inside its box and for `hold` (default 5 s) after the last frame that had one.
- **Stream lost:** when no frame arrives for `timeout` (counted from boot too), the count and all slots go NaN, `has_target` and every zone go OFF at once, and the event is counted.

Wrong input never stops the parser: a frame with a bad length is dropped, a frame is published only when all its bytes arrived, and a target with a non-finite value is skipped. The parser reads exactly the `numTLVs` TLVs the header names and ignores everything after them up to the frame length, because the SDK sends its padding uncleared. A TLV 308 from a 2D tracker build (72 bytes per track) is detected from its length (a multiple of 72 and not of 112), dropped whole and counted; the 2D layout is in the SDK source but is not parsed. A length that fits both layouts is read as 3D.

## What this does not show

- No radar: the replay bytes are built (see the top), header version, platform and subframe values are made up, and the walks have no z velocity, acceleration or covariance (written as 0).
- No TI board runs ESPHome. `esphome config` with a `uart:` block stops with `NotImplementedError` on `cc27xx`, `cc23xx` and `cc35xx` alike (`logs/config-checks.txt`), so the component cannot be built for them until one has a UART.
- No Home Assistant: no instance was touched, no API session opened, and the example has no `api:` block.
- AddressSanitizer is not run: an empty program built with it never exits on this Mac (`logs/asan-empty-program.txt`), so only UBSan ran.
- The pseudo-terminal has no baud timing, so UART loss on a real port is untested.
- A radar that stops mid-detection is tested only as a replay that ends (stream-lost line, everything OFF).

## FAQ

Cause tags as in [iwrl6432boost/FAQ.md](../../iwrl6432boost/FAQ.md). Board-side problems (silent ports, resets) are in that file.

### `Port must be a valid device path.` What now?
On the host platform `port:` must start with `/dev/`. `logs/config-checks.txt` shows the message for `port: ttyRADAR`.

### `N target entries but the ti_mmwave_tracker hub has max_targets: M`. What now?
Raise `max_targets` (up to 8) or remove target entries. `logs/config-refusals.txt`.

### `ti_mmwave_tracker hubs have different max_targets values [3, 4]`. What now?
Give every hub the same `max_targets`: the limit is one compile-time setting for the whole program. `logs/config-checks.txt`.

### `NotImplementedError` from `esphome/components/uart/__init__.py` on a TI platform. What now?
ESPHome has no UART for `cc27xx`, `cc23xx` and `cc35xx`; use the host platform or a chip ESPHome supports. All three were run through `esphome config`: `logs/config-checks.txt`.

### Every sensor reads NaN. What now?
No frame arrived for 5 s. Check that the port is the radar's application port (the XDS110 port that ends in 1), that the baud rate is 115,200 and that the config was sent. Not seen on a radar; the NaN after loss is shown only on a replay (`logs/e2e-host-run1-summary.txt`). Board-side silence: [iwrl6432boost/FAQ.md](../../iwrl6432boost/FAQ.md).

### The target count stays 0 while the radar sees people. What now?
Suspected: a 2D tracker build, whose 72-byte tracks this component drops. Checked only in a unit test (`logs/test-run1.txt`); no sensor shows the dropped count.

### A test build with `-fsanitize=address` never finishes. What now?
Use UBSan only. `logs/asan-empty-program.txt`.

## Where these facts come from

Checked 2026-12-14 on macOS (Apple silicon, Apple clang 17.0.0), ESPHome 2026.9.1 in a Python 3.12 venv (`logs/tool-versions.txt`). Data: `RESULTS-ROWS.csv`, `PORT-ENTRY.json`, `logs/`. The parser's streaming design follows `am13e230/radar-parser/tlv_parser.c` (no code copied; that file handles TLV 1, not the target list). The recorded walks are `iwrl6432boost/live/runs/2026-11-03-walk-v1.json` and `-v2.json`. Our files carry `SPDX-License-Identifier: BSD-3-Clause`; ESPHome is used to build, not copied. `EXPECTATION.txt` was written before the first build. Proposed lines for the board's notes: `BOARD-DOC-LINES.md`.

## Next step

Connect an IWRL6432BOOST running the people-tracking demo, send it `iwrl6432boost/live/cfg/people-count-250ms.cfg`, copy `examples/radar-host.yaml`, set `port:` to the radar's application port, add an `api:` block and set `logger: level: VERBOSE`, then run `esphome run` on it. Record the TLV types and the track layout of that stream first: that is the check that turns the 112-byte layout from read-from-source into confirmed on a sensor. A TI board cannot run the component until `cc27xx`, `cc23xx` or `cc35xx` gets a UART.
