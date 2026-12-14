# nanopb (Protocol Buffers) on the LP-MSPM0L1306 and the LP-MSPM0C1104

Yes. nanopb 0.4.9.3 runs on the LP-MSPM0L1306 with no nanopb file edited. The board decodes a length-prefixed Protocol Buffers command from the Mac, acts on it and replies with an encoded report. Google's own Python `protobuf` library, with classes made by `protoc` from the same `.proto`, sent 1,000 random valid messages and 200 malformed frames in each of 3 runs: every reply field matched, and all 600 malformed frames got an error reply with the next valid message still answered.

A trimmed build (arrays of 4, text of 8 bytes) also passed the same 3 runs on the LP-MSPM0C1104 in 9.7 kB of its 16 kB flash and 1,021 of its 1,024 B (1 kB) of RAM, with 48 B of its 768 B stack never used (see "On the LP-MSPM0C1104"). The nanopb runtime (encoder, decoder and common code) is 7.2 kB of flash and the whole image 9.8 kB of 64 kB, with no malloc and a worst stack of 720 bytes.

Upstream: [nanopb/nanopb](https://github.com/nanopb/nanopb) 0.4.9.3 (`NANOPB_VERSION` in `third-party/nanopb/pb.h`), zlib licence (`third-party/nanopb/LICENSE.txt`). Pin: tag `0.4.9.3`, commit `93550bb52a6216a7396d0a168a42b3a88223d811` (`third-party/nanopb/SOURCE.md`). The runtime files and `LICENSE.txt` in `third-party/nanopb/` are byte-identical to that tag (compared 2026-12-06); the generator folder differs only by line endings in two `.bat` files and a generated `nanopb_pb2.py`. Proof logs: `logs/l1306-run1.txt` to `run3.txt` (LP-MSPM0L1306) and `logs/c1104-run1.txt` to `run3.txt` (LP-MSPM0C1104), each with a `.json` beside it; rebuild with `bash build.sh` (and `BOARD=c1104 bash build.sh`).

```text
valid: 1000 messages, checks ok 9682, failed 0
malformed: truncated 34/34, wire type 34/34, long list 33/33, long string 33/33, bad varint 33/33, length prefix 33/33 = 200/200
checks: 12099 ok, 0 failed; decode median 5.06k cycles (max 16586), encode median 13.9k cycles (max 21169), stack peak 720 B
NANOPB CHECK: PASS          (run 1 of 3; logs/l1306-run1.txt, run2, run3)
```

Contents: [What it does](#what-it-does-on-the-board), [Build and run](#build-and-run), [Results](#results), [On the LP-MSPM0C1104](#on-the-lp-mspm0c1104), [If it does not work](#if-it-does-not-work), [Limits](#limits).

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md). **Protocol Buffers** (protobuf) is Google's compact binary format for structured messages, described in a `.proto` file; **nanopb** is a C implementation for small chips that turns each message into a C struct plus a table. A **wire type** is the 3-bit tag in front of each field that says how its bytes are laid out. **Varint** is protobuf's variable-length integer. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 on macOS 26.5 (Apple silicon) with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, and Python protobuf 7.36.2 (`protoc` from the `grpcio-tools` package, version not recorded).

## What it does on the board

Serial: UART0 on PA8 (transmit) and PA9 (receive) at 921,600 baud 8N1, the probe's serial port ending in 1 (`<port>`); jumpers J16 and J17 on XDS as shipped. No wires.

Frame: one length byte N (0 to 80), then N bytes of an encoded `frl.Command`. Reply: one length byte, then an encoded `frl.Report`. The messages are in `proto/sensor.proto`:

| Message | Fields |
|---|---|
| `Command` | `seq`, and a `oneof` of `SetLed {on}`, `Read {what}` (pin, chip temperature code, counter, stack peak) or `Echo {value, text, samples}` |
| `Report` | `seq`, `timestamp_ms`, `reading_milli` (fixed point, 1/1000), `state` (enum), `samples` (repeated, at most 8), `label` (string, at most 12 bytes), `status` (enum), optional nested `detail {counter, pin, echo_value, decode_cycles, encode_cycles}` |

The firmware (`board/main.c`) sets or reads the red LED1 (PA0), reads the pin back, reads the internal temperature sensor (raw 12-bit code times 1000 in `reading_milli`; no calibration applied), reports a count of commands, or echoes `value`, `text` and `samples`. Every reply also carries the CPU cycles the board spent decoding this command and encoding the previous report. A frame that is too long, stops early, or does not decode gets a report with `status` DECODE_ERROR or BAD_FRAME and no `detail`. The receiver then waits for 20 ms of silence so leftover bytes of a bad frame are not read as the next frame.

Memory: no malloc. A command struct, a report struct, an 80-byte receive buffer and a 112-byte transmit buffer, all static (349 bytes in all). The array limits are in `proto/sensor.options` (`max_count:8`, `max_size:13`), so nanopb makes plain C arrays, not callbacks.

## Build and run

```bash
cd ports/nanopb
python3 -m venv venv && venv/bin/pip install protobuf grpcio-tools pyserial     # not the system Python
PYV=$PWD/venv/bin/python3 bash build.sh                  # out/l1306/nanopb.out, about 10 s
BOARD=c1104 PYV=$PWD/venv/bin/python3 STACK=768 bash build.sh    # LP-MSPM0C1104, trimmed: out/c1104/nanopb.out
```

`build.sh` runs nanopb's own generator on the `.proto` (its `protoc` comes from `grpcio-tools`), SysConfig on `board/l1306.syscfg`, and compiles `board/main.c`, the generated `sensor.pb.c`, nanopb's three runtime files and the SDK start-up file at `-Os`. The linker file is the SDK's with the stack set to 1 kB.

Back up the board, then flash and reset (still in `ports/nanopb`):

```bash
python3 ../../tools/frl/frl.py backup --board mspm0l1306 --probe <serial>
python3 ../../tools/frl/frl.py flash --board mspm0l1306 --image out/l1306/nanopb.out --probe <serial>
python3 ../../tools/frl/frl.py verify-image --board mspm0l1306 --image out/l1306/nanopb.out --probe <serial>
# unplug and replug the USB cable so the program starts
venv/bin/python3 host/nanopb_test.py --port <port> --seed 1
```

For the LP-MSPM0C1104 flash the other image and run its test (jumpers and port as on the board's own page):

```bash
python3 ../../tools/frl/frl.py flash --board mspm0c1104 --image out/c1104/nanopb.out --probe <serial>
venv/bin/python3 host/nanopb_test_c1104.py --port <port> --seed 1
```

The test makes `sensor_pb2.py` from `proto/sensor.proto` with `protoc`, checks every field of every reply against what the host sent, and ends `NANOPB CHECK: PASS`. Hold the port open for the whole run.

## What the test checks

- **1,000 valid messages** per run (seeded random: LED on and off, reads of pin, temperature, counter and stack, and echoes with random 32-bit values, 0 to 12 character text and 0 to 8 samples, including the limits). Each reply is checked for `seq`, `status` OK, `state`, `detail.pin`, `detail.counter`, the echoed `value`, `label` and `samples`, a non-decreasing timestamp, and for a temperature read a code between 1 and 4094. Then 20 echoes at full size and 7 more at the end.
- **200 malformed frames** per run, in six kinds in turn, each followed at once by a valid message that must be answered correctly: truncated message (cut at a point that the Python library also refuses), wrong wire type (4 variants), repeated field longer than 8, string longer than 12 bytes, bad varint (never ends, or the message ends inside it), wrong length prefix (above the buffer size, longer than the bytes sent, or shorter so the message is cut off). The reply must be an error report of the expected kind.

Counts per run: 9,682 field checks on the first 1,000 valid messages; 12,099, 12,162 and 12,122 checks in all in the three runs (seeds 1, 2 and 3), 0 failed in each; 200 of 200 malformed rejected in each.

## Results

All numbers are rows in `RESULTS-ROWS.csv` and `RESULTS-ROWS-NEW-IDS.csv`. Chip clock 32 MHz. Sizes come from the linker map (`logs/l1306-size-split.txt`, made by `host/map_sizes.py`).

| What | Number | Conditions |
|---|---|---|
| Flash, whole image | 9.8 kB | `-Os`, includes DriverLib, start-up and the C library |
| Flash, nanopb runtime | 7.2 kB | decoder with common code 4.8 kB, encoder 2.3 kB |
| Flash, generated tables | 328 B | `sensor.pb.c`, 3 oneof messages, 5 more, 4 enums |
| Flash, application | 911 B | `board/main.c` |
| RAM, whole image | 1.3 kB | 349 B static data and a 1 kB stack reservation |
| Worst stack | 720 B | painted-stack check (0xA5), same in 3 runs, full-size messages included |
| Decode of one command | median 5.09k cycles (0.16 ms), largest of three runs 16,590 | SysTick count around `pb_decode`; commands of 2 to 70 bytes; 2-byte commands 4,000, 61 to 70 bytes 15,400 |
| Encode of one report | median 13.9k cycles (0.43 ms), largest of three runs 21,205 | SysTick count around `pb_encode`; reports of 10 to 95 bytes (the cycles come back in the next reply) |
| Round trip at the Mac | median 29.9 ms | pyserial through the probe's USB bridge; the board's share is under 1 ms |

Medians of the three runs' medians; the run medians for decode were 5,058, 5,260 and 5,095, for encode 13,921, 13,922 and 13,971.

### The runtime size against nanopb's documentation

nanopb's `docs/index.md` (the Overview page, "Features and limitations") says: "Small code size (5--20 kB depending on processor and compilation options, plus any message definitions)" and "typically ~1 kB stack, plus any message structs", and "You can use either encoder or decoder alone to cut the code size in half." Here the encoder and decoder together are 7.2 kB on a Cortex-M0+ at `-Os`, inside the stated range and near its low end; the generated tables for this protocol are another 0.3 kB. The stack, 720 B in the whole program, is under the "typically ~1 kB". The decoder alone with common code is 4.8 kB, 67 percent of the pair, not half: the decoder is about twice the encoder here.

### TI's nanopb example on the LP-MSPM0G3507 does not build

`data/results/mspm0g3507.csv` records that TI's `evse_controller_TIDA-010939` SDK example does not build: "generated nanopb file has no rule". The log (`mspm0g3507/example-sweep/data/sdk/failed-build-logs/nortos_LP_MSPM0G3507_demos_evse_controller_TIDA-010939.log`) ends `No rule to make target 'pb_protobuf_tida010939.pb.obj'`. nanopb's own files (`pb_common`, `pb_decode`, `pb_encode`) compiled there; the make file lists a generated `tida010939.pb.c` but nothing makes it, because the example expects the nanopb generator to be run first. Suspected: the example's make expects the nanopb generator to be run first. This port runs the generator in `build.sh` before compiling, so it does not meet that error. This port did not rebuild the TI example.

## On the LP-MSPM0C1104

It runs, with 48 bytes of stack to spare. The trimmed build (arrays of 4 samples and strings of 8 bytes in `proto-c1104/sensor.options`, no temperature read, LED1 on PA22, UART0 on PA27 and PA26, a 768-byte stack) took 3 runs of 1,000 valid messages and 200 malformed frames from Google's Python `protobuf` library, seeds 1 to 3, at 921,600 baud: every reply field matched, 600 of 600 malformed frames got an error reply, and the next valid message was answered each time (12,239, 12,211 and 12,237 checks, 0 failed; `logs/c1104-run1.txt` to `run3.txt`). The test is `host/nanopb_test_c1104.py`, the L1306 test with this build's limits: text up to 8 bytes, 4 samples, a 52-byte receive buffer, and no temperature read.

| | LP-MSPM0C1104 build | Limit | Left |
|---|---|---|---|
| Flash | 9.7 kB | 16 kB | 6.3 kB |
| RAM | 1 kB (253 B static, 768 B stack reservation) | 1 kB | 3 B |
| Worst stack | 720 B of 768 (painted-stack check, same in 3 runs) | 768 B | 48 B |
| Decode of one command | median 4.73k cycles (0.20 ms at 24 MHz), worst 11,020 | | |
| Encode of one report | median 12.6k cycles (0.52 ms), worst 17,046 | | |

How the numbers were taken. The stack is painted with 0xA5 at start and read back with the `stack` command at the end of each run, after full-size echoes and every kind of malformed frame; it reads 720 bytes in all three runs. That figure includes the UART and timer interrupt frames only if one fell at the deepest point, so the real worst case could be a few tens of bytes higher; the reservation holds 48 more. Which call is the deepest was not traced. The L1306 build, with arrays of 8 and strings of 12 bytes, reads the same 720 bytes; the message structs are static, so the call chain may not depend on the array limits, but that was not checked. The chip runs at 24 MHz (the 1 kHz timer reloads at 23,999 counts; board time over 5 s read 5,069 ms against 5,035 ms on the Mac, which includes two serial exchanges, `logs/c1104-clock-check.txt`). The medians are medians of the three run medians (decode 4,727 each; encode 12,569, 12,593, 12,593); decode of a full-size echo (36 to 46 bytes) took about 9,600 to 10.3k cycles.

If the stack ever needs to shrink, drop the encoder for a decode-only build (2.4 kB of flash) or send the report in pieces; neither was tried because nothing overflowed.

Two things differ from the LP-MSPM0L1306:

- **This chip has no SysTick.** The L1306 firmware counts cycles with SysTick; on the C1104 the write of 5 to the SysTick control register reads back 0 and the counter stays at 0, so every decode time came back 0. With `-DNO_SYSTICK` (set by `build.sh` for this board) the cycle count comes from the 1 kHz timer instead, run undivided from the 24 MHz CPU clock, so one count is one cycle: time is whole milliseconds times 24,000 plus the count since the last reload, read twice to avoid a reload in between. The L1306 build is unchanged.
- **Frame length.** This build's receive buffer is 52 bytes, so the test keeps strings for the decode-error case to 9 to 20 characters; longer ones make frames the buffer rejects as bad frames.

The memory map puts the 768-byte stack at the bottom of RAM, above 253 bytes of static data, so an overflow would run into the data below it. That did not happen: 48 bytes of the stack stayed painted in every run.

## On the LP-EM-CC2755P10

The same test passes on the LP-EM-CC2755P10: 3 runs, 0 failed checks, 18.9 kB of flash and 3.3 kB of RAM, decode median 3.5k cycles and encode 9.2k cycles at the configured 96 MHz, stack peak 680 B. No nanopb file is edited. Build files, numbers and what went wrong on the way: [boards/cc2755p10/README.md](boards/cc2755p10/README.md).

## If it does not work

- **`DL_GPIO_readPins` reads 0 for an output pin, so the LED read-back is always 0.** Tag: Our mistake. A pin set up as a plain output has its input buffer off. The firmware sets the input-enable bit of that pin's IOMUX register after SysConfig's setup, and the test then read the pin correctly.
- **The first request gets no reply, or the host script reports a timeout.** Tag: Third-party behavior. pyserial drops the request if the timeout is set after the write. Set it before.
- **Decode times read 0 on the LP-MSPM0C1104.** Tag: Unknown (suspected: Chip limit). SysTick does not count on this chip: writing 5 to its control register reads back 0 (see "This chip has no SysTick" above and `mspm0c1104/FAQ.md`). `build.sh` sets `-DNO_SYSTICK` for it.
- **A cycle count of billions.** Tag: Our mistake. The 24-bit SysTick wraps every 0.52 s; subtract the two counts masked to 24 bits.
- **The LED looks inverted.** Tag: Setup or handling. LED1 on PA0 is on when the pin is low; `-DLED_ACTIVE_LOW` handles it. Nobody watched the LED; the test reads the pin state back.
- **No reply at 921,600 baud.** Tag: Setup or handling. Jumpers J16 and J17 must be on XDS as shipped, and the port is the probe's serial port ending in 1.
- **`make: No rule to make target 'pb_protobuf_tida010939.pb.obj'` in TI's `evse_controller_TIDA-010939` example.** See the TI example section above; not rebuilt here.

## Repeat run, 2026-12-07

The LP-MSPM0L1306 image was rebuilt (10.0 kB of flash, 1.4 kB of RAM, the same as the first build; `logs/l1306-size-2026-12-07.txt`), flashed with a read-back check, and run 3 more times with seeds 1 to 3. The result matched the first runs: 12,099, 12,162 and 12,122 checks, 0 failed, 600 of 600 malformed frames rejected, stack peak 720 B. Decode medians were 5.06k, 5.26k and 5.10k cycles and encode medians 13.9k, 13.9k and 14.0k cycles, within 3 cycles of the first runs. Logs: `logs/l1306-run1-2026-12-07.txt` to `run3`; rows: `RESULTS-ROWS-2026-12-07.csv`. The LP-MSPM0C1104 was not rerun.

## Limits

- One board, one Mac, one cable; the test ran for a few minutes, 1,200 messages a run.
- The link runs at 921,600 baud through the probe's USB bridge. The latency figure is the Mac's view and includes the bridge.
- The cycle counts include a few cycles of the SysTick read itself and are measured inside the board, so they do not depend on the link.
- The temperature code was checked only to be in range, not for accuracy against a thermometer (the chip's own conversion is not in the test; `mspm0l1306/AGENTS.md` records that this chip's factory trim gives wrong temperatures).
- The test does not check the board's reply to a frame sent while an earlier reply is still on the wire; the host always waits for the reply.
- The C1104 run is one board, one Mac, three runs; its cycle counts come from a timer count and carry the 1 kHz timer interrupt when it falls inside a measurement.
- nanopb's `docs/security.md` says nanopb is safe against malformed input only if the message struct sizes and the buffer are set right; the 200 malformed frames here are a test of this one protocol, not a fuzz run.

## Files

`proto/sensor.proto`, `proto/sensor.options`, `proto-c1104/` (trimmed copy), `board/main.c`, `board/l1306.syscfg`, `board/c1104.syscfg`, `build.sh`, `host/nanopb_test.py`, `host/nanopb_test_c1104.py`, `host/map_sizes.py`, `gen/` (generated C, kept so a build without the generator is possible; `build.sh` regenerates it), `logs/`, `EXPECTATION.txt`, `RESULTS-ROWS.csv`, `RESULTS-ROWS-NEW-IDS.csv`. Upstream: `third-party/nanopb/` is nanopb 0.4.9.3 (tag `0.4.9.3`, commit `93550bb`, Zlib licence, runtime files, generator and `LICENSE.txt` only).

## Changes to upstream

None. Only the generator's output (`gen/*/sensor.pb.[ch]`) is ours, made from our `.proto`.
