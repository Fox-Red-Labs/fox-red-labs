# isotp-c on the LP-MSPM0G3519, in internal loopback

isotp-c (MIT, commit `5593428` of 2022-01-30, in `third-party/isotp-c`) runs on the LP-MSPM0G3519 development kit's CAN FD controller (MCAN) with no library file edited. One 14.7 kB image holds two ISO 15765-2 links, a console and the CAN driver. The controller is in internal loopback, so the two links talk to each other through it. A Mac script passed 27 of 27 checks in each of 3 runs. It was never on a real bus: no transceiver, no second node.

```text
ok   4,095 byte multi-frame transfer (the maximum), 20 transfers, byte for byte: mean 94688 us (min 94630, max 94744); 585 consecutive frames
ok   block size 4 honoured on 4,095 bytes (4 kB): 147 flow-control frames, every block 4 frames, no violations
ok   separation time 5 ms honoured: no gap inside a block shorter than 5 ms, measured on the board: 511 gaps: min 5987, mean 5999, max 6008 us
ok   receiver told to stay silent: the sender gives up with timeout N_Bs (-2) after about 100 ms, then the next transfer is fine
ISOTP CHECK: PASS  (27 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Terms: [vocab](../../docs/vocab.md). **ISO-TP** (ISO 15765-2) carries messages of up to 4,095 bytes (4 kB) over CAN frames of 8 bytes: a single frame for 7 bytes or fewer, otherwise a first frame, then **consecutive frames** numbered 0 to 15 and repeating. The receiver paces the sender with **flow-control frames** that carry a **block size** (how many consecutive frames, then wait for the next flow-control frame) and an **STmin** (the least time between two consecutive frames). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, pyserial 3.5.

## Numbers

| What | Number | Method |
|---|---|---|
| Flash | 14.7 kB | map file, `.text`, `-Os`; the library itself is 1.6 kB (code and its debug strings), plus about 790 B of C library that its one `sprintf` call pulls in |
| RAM | 27 kB | map file: 24 kB static plus the 3 kB stack reserved. Of the static part 8.2 kB are the library's send and receive buffers (4 kB each on the sending side of link A and the receiving side of link B, 128 B for the other two) and 128 B its two link structures (64 B each); the rest is the driver, the console and the test buffers |
| Single frame, 1 and 7 bytes | 238 us / 235 us | board's microsecond counter, send call to delivery, 50 transfers per run, identical in 3 runs |
| 100 bytes (15 frames) | 2,575 us | same, block size 8, STmin 0, 1 Mbit/s; 4,570 us at 500 kbit/s |
| 4 kB (586 frames) | 94,681 us | same, 20 transfers per run, 1 Mbit/s (means of 94,663 to 94,693 over the three runs); 171,865 us at 500 kbit/s |
| Frame gap inside a block, STmin 0 | 116 us mean (min 113) | controller receive timestamps of 511 consecutive-frame pairs per run; a stuffed 8 byte standard frame takes 111 to 120 us on the wire at 1 Mbit/s |
| First frame of a block after its flow control | 458 us mean | same, 73 per run |
| Gap inside a block, STmin 2 ms / 5 ms | 3,000 / 5,999 us mean; shortest seen 2,587 / 5,611 us | same; never below STmin, but one millisecond longer than asked (see "What the library does") |
| Sender waits for flow control that never comes (N_Bs) | 100,592 us (100,131 to 101,093) | library constant of 100 ms |
| Receiver waits for a frame the sender never sends (N_Cr) | 101,649 us (101,445 to 101,760) | same constant |
| Start to ready | 4 ms | board's millisecond counter at the READY line |

Where the 94.7 ms for 4,095 bytes (4 kB) goes: 586 data frames and 74 flow-control frames at about 111 us each need 73 ms on the wire at 1 Mbit/s. Block size 16 and block size 1 gave the same 458 us per round trip. The library publishes no timing of its own to compare with. Every row is in `RESULTS-ROWS.csv`. EXPECTATION.txt, written before the counted runs, expected 10 to 16 kB of flash, 90 to 140 ms for 4,095 bytes (4 kB), a gap of STmin + 1 ms and timeouts of 100 to 102 ms; all four held (the flash and RAM size had already been seen when it was written, and it says so).

## What is here

- `board/main.c`: the two links (A sends on 0x7A0 and listens on 0x7B0, B the other way round), the three functions the library asks for (`isotp_user_send_can`, `isotp_user_get_ms`, `isotp_user_debug`), the test commands and the console.
- `board/isotp_config.h`: this port's configuration. Upstream's `isotp_config.h` fixes block size and STmin at compile time, so `build.sh` copies the library's sources to `out/src/` next to this file, which makes the library's quoted include find it. Block size and STmin become two variables, `cfg <bs> <ms>` sets them at run time. Upstream's copy in `third-party/isotp-c` is untouched.
- The MCAN driver, the console, the time base and the SysConfig file are shared with `ports/libcanard/board/` (`bsp.c`, `bsp.h`, `can_loopback.syscfg`); `build.sh` here compiles them from there.
- `build.sh`, `host/isotp_test.py`, `logs/`, `RESULTS-ROWS.csv`, `EXPECTATION.txt`.

Changes to upstream: none. Build choices: `-DNDEBUG` for `isotp.c` (its `assert()` would pull the C library's stdio into the image) and the replaced configuration header above.

## Build, flash, run

```bash
cd ports/isotp-c && bash build.sh            # out/isotp.out, about 20 s
python3 tools/preflight_image.py mspm0g3519 ports/isotp-c/out/isotp.out
python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>
python3 tools/frl/frl.py flash --board mspm0g3519 --image ports/isotp-c/out/isotp.out --probe <serial>
python3 -m venv venv && venv/bin/pip install pyserial
venv/bin/python3 host/isotp_test.py --port <port>
```

The console is the probe's serial port at 115200 baud. Commands: `help`, `cfg <block size> <STmin ms>`, `rate <kbit/s>`, `xfer <bytes> <seed> [n] [gaps]`, `back <bytes> <seed>`, `silent 1|2`, `wrongsn 1|2`, `overflow`, `stat`, `reboot`. `xfer` generates the payload from the seed, sends it from link A, and compares what link B received with it; the script generates the same payload and checks the CRC-32 the board prints.

## What the library does, as measured

- **STmin is in whole milliseconds and the gap comes out one millisecond longer.** The library sends a frame when its millisecond clock is strictly past the timer, so STmin 2 gave 3.000 ms and STmin 5 gave 6.000 ms between frames. It never went below STmin. STmin codes 0xF1 to 0xF9 (100 to 900 us) are turned into 1 ms and values above 0x7F are treated as 0, so separation below a millisecond is not available.
- **The library treats a refused frame as a fatal send error.** The controller's transmit FIFO is 6 frames deep and a block of 8 goes out back to back, so `isotp_user_send_can` here waits for room (up to 20 ms) instead of returning an error. It waited 3,172 times in one run.
- **A wrong sequence number drops the transfer.** The receiver goes idle with result -4 and ignores the rest of the frames; the sender is not told and runs on until its timer (the sender was not tested in that case).
- **Block size 0 sends extra flow controls in long messages.** One goes out after every 256 data frames. Found later on the [LP-MSPM33C321A](../isotp-c-mspm33/README.md), with a one-line patch; not measured on this board.
- **Timeouts are one constant**, 100 ms, for both directions, set in `isotp_config.h`.
- **Classic CAN only:** the first frame must be 8 bytes long, padding is always on, and the identifiers are the application's (one per direction); no extended addressing.
- **The overflow case works:** a 1,000 byte message into a 500 byte buffer is answered by a flow-control frame with the overflow status and the sender stops with result -8 after 0.42 ms.

## The line

The MSPM0 SDK 2.11.00.07 has MCAN examples for this board (`mcan_loopback`, `mcan_single_message_tx`, `mcan_message_rx`); no ISO-TP example was found in it. What was done: reused the CAN driver written for CANopenNode (`ports/canopennode`), enlarged it for 64 byte elements and extended identifiers, wrote the library's three callbacks and a test console. Problems met and their fixes: (1) the controller's message RAM is 1,024 bytes (1 kB) and addresses wrap at its end, so a layout of 72 byte elements that runs past it sends 64 byte frames with repeating bytes. Fix: 7 receive and 6 transmit elements, ending at byte 968. (2) The microsecond clock, read in the CAN interrupt, was 1 ms behind when that interrupt cut into the tick handler between its start and its increment, which gave an occasional negative gap. Fix: the tick handler and the CAN interrupt now have the same priority, and the clock reads the tick's pending bit instead of the counter's flag. Verdict: works in loopback; error frames, bus-off and a second node on a wire are untested.

## What a real two-node bus needs

Loopback proves the library and the driver, not a bus: the controller echoes every frame it sends, so there is no arbitration against another node, no acknowledgement from another node, no transceiver or cable delay and no bit errors. The LaunchPad has no CAN transceiver (the user guide SLAU947 lists none; the SDK's MCAN examples say to wire the pins to a TCAN1042DEVM evaluation module). CAN0 TX is PA12 on header J4 pin 32 and CAN0 RX is PA13 on J4 pin 31; no CANH or CANL pin exists on the board. Each node needs a 3.3 V CAN FD transceiver board with TX to J4 pin 32 (PA12) and RX to J4 pin 31 (PA13), 3.3 V and ground, CANH to CANH and CANL to CANL between the two boards, and 120 ohm termination at both ends. Each node would run one link, with its send and receive identifiers swapped (0x7A0 and 0x7B0 here), and the controller's `lpbkModeEnable` call in `ports/libcanard/board/bsp.c` would be left out. This was not tried.
