# libcanard on the LP-MSPM0G3519, in internal loopback

libcanard v5.0.0 (MIT, commit `f822912`, in `third-party/libcanard`) runs on the LP-MSPM0G3519 development kit's CAN FD controller (MCAN) with no library file edited. One 24.9 kB image holds two Cyphal/CAN nodes, a console and the CAN driver. The controller is in internal loopback, so the nodes talk to each other through it. A Mac script passed 38 of 38 checks in each of 3 runs, on classic CAN (8 byte frames) and on CAN FD (64 byte frames). It was never on a real bus: no transceiver, no second node. To use a real bus you need a 3.3 V CAN FD transceiver board on J4 pins 32 and 31 (see Limits).

```text
ok   [fd] 500 multi-frame transfers of 300 bytes, byte for byte (board compare and CRC-32 against this script's own payload): 500 of 500
ok   [classic] raw frames of 2 transfers: SOT/EOT/toggle/ID, transfer CRC-16 recomputed on the Mac: 44 frames, transfer CRC-16 0xD1F6
ok   [fd] corrupted frame rejected (transfer CRC byte flipped in the last frame), next clean transfer accepted
ok   [classic] OOM on the receive buffer while reassembling: transfer lost, counter +1, no leak, next transfer delivered
LIBCANARD CHECK: PASS  (38 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Terms: [vocab](../../docs/vocab.md). **Cyphal/CAN** is a publish-subscribe and request-response protocol on CAN with 29 bit identifiers; a **subject** is a topic, a **service** is a request with a response, and a **transfer** is one message, split over several frames if it does not fit one, with a 16 bit transfer CRC. The **transfer-ID** is a 5 bit counter (0 to 31) that numbers the transfers of one subject. **Heartbeat** is the standard `uavcan.node.Heartbeat.1.0` message on subject 7509. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (once pyserial is installed, `venv/bin/python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, pyserial 3.5.

## What runs

Node A (node-ID 11) publishes the heartbeat once a second and a 300 byte message on subject 1001, and calls service 100. Node B (node-ID 22) subscribes to both, reassembles, and serves service 100; B also calls service 101, which A serves. A call is a 50 byte request and a 100 byte response, compared byte for byte. The heartbeat is serialized by hand, 7 bytes: uptime as a 32 bit counter in seconds, then one byte each for health, mode and the vendor status code. Both instances see every frame the controller returns except frames that carry their own node-ID, which the board layer drops before the library sees them (a real bus does not echo a node's own frames, and the library would read an echo as an ID collision).

## Numbers

| What | Number | Method |
|---|---|---|
| Flash | 24.9 kB | map file, `.text`, `-Os`; `canard.o` alone is 10.6 kB; the rest is the CAN driver, the console and DriverLib. The library's own header states a floor of 32K ROM and RAM |
| RAM | 24.6 kB | map file: 21.6 kB static plus the 3 kB stack reserved; 15 kB of the static part is the block pool the library's allocator draws from |
| Library heap in use | 44 frame objects of 16 B, 2 transfer objects and 5 sessions of 72 B each, 1 receive buffer of 319 B | counts in the allocator, peak during 300 byte transfers on classic CAN. On CAN FD a transfer needs 5 frame objects of 72 B. One `canard_t` is 224 B, one subscription 56 B |
| Heartbeat period | 995.1 ms classic, 994.1 ms CAN FD (mean of 3 runs) | 31 heartbeats over 30 s on the Mac clock. The board's own timestamps give 1000.0 ms: its tick runs about 0.56 % fast against the 32.768 kHz crystal because the internal 32 MHz oscillator, with its frequency correction loop off, runs that fast (inside the data sheet's -2.6 to +1.8 % limit); measurement in `ports/canopennode/tickcheck/`. Single intervals ranged 918 to 1,063 ms across the six 30 s windows, through the USB serial port |
| 300 byte transfer, classic CAN, 1 Mbit/s | 7,983 us (min 7,934, max 8,281) | board's microsecond counter, publish to delivery, 500 per run, 44 frames of 8 bytes |
| 300 byte transfer, CAN FD, 1 Mbit/s and 5 Mbit/s data | 2,003 us (min 2,000, max 2,133) | same, 5 frames of 64 bytes |
| Service call, classic / CAN FD | 4,299 / 1,537 us from A to B; 4,307 / 1,522 us from B to A (means of 3 runs) | same, request to response, 40 calls each way per run |
| Start to ready | 5 ms | board's millisecond counter at the READY line |

Eight byte frames with 29 bit identifiers take at least 131 us on the wire at 1 Mbit/s, so 44 of them need at least 5.8 ms; the measured 8.0 ms is 181 us a frame. Five CAN FD frames need about 0.8 ms on the wire; the measured 2.0 ms is not wire time but software (two node instances ingesting every frame, two bit-serial CRCs) and was not profiled. Every row is in `RESULTS-ROWS.csv`. EXPECTATION.txt, written before the counted runs, expected 16 to 26 kB of flash, 5 to 9 ms classic and 1 to 2 ms CAN FD; flash and the classic time held, CAN FD came in at 2.0 ms, on the edge (the build size had been seen before the file was written, and it says so).

## What is checked

The script `host/libcanard_test.py` runs these in each mode:

- Heartbeat period on the Mac clock over 30 s, the uptime field rising by one a second, and the fields (node 11, health 0, mode 0, status 0) with the transfer-ID counting up modulo 32.
- 500 multi-frame transfers of 300 bytes. The board compares each with the payload it sent; the script generates the same payload and checks the CRC-32 the board prints for the received copy.
- Transfer-ID wrap: the received IDs cover 0 to 31 and every step is +1 modulo 32 across 500 transfers.
- The raw frames of two transfers, captured on the receiving side: start, end and toggle bits, identifier, frame length, and the transfer CRC-16 recomputed on the Mac.
- A service call each way, 40 times each (the 5 bit transfer-ID wraps once).
- A frame damaged on its way into node B, three ways: a payload bit, a transfer CRC byte, the toggle bit. The transfer is not delivered, the library's `err.rx_transfer` goes up, and the next clean transfer is accepted. A damaged single frame cannot be detected, because single frames carry no CRC.
- Out of memory, by making the allocator refuse one purpose at a time: a transfer object or a frame object while publishing (the publish call returns false, `err.oom` goes up, nothing is sent), the receive buffer while reassembling (the transfer is lost, the counter goes up), a receive session for a new publisher (same). After each case the next transfer works and no block stays allocated. Last, 20 transfers into the 64 frame queue without servicing the bus: the library accepts all 20 and drops the oldest unsent ones (`err.tx_sacrifice`): 19 on classic CAN, 8 on CAN FD; every transfer that went out arrived whole.
- No frame lost in the controller or the receive ring.

## What is here

- `board/main.c`: the two nodes, subscriptions, the allocator (two block sizes, one purpose per memory resource so each can be made to fail), the frame path, the test commands.
- `board/canard_config.h`: the library's documented configuration header; `CANARD_ASSERT` prints the line and stops instead of calling the C library's `assert`.
- `board/bsp.c`, `board/bsp.h`, `board/can_loopback.syscfg`: the board layer, shared with `ports/isotp-c`. The MCAN driver follows `ports/canopennode/board/CO_driver.c` with 64 byte elements, extended identifiers accepted and a receive ring behind the interrupt.
- `build.sh`, `host/libcanard_test.py`, `host/mapsize.py` (flash and RAM by file from the map), `logs/`, `RESULTS-ROWS.csv`, `EXPECTATION.txt`.

Changes to upstream: none. Build choices: `-DCANARD_IFACE_COUNT=1` and the configuration header above, both documented options. The library's sources are `canard.c` and `canard.h`; `cavl2.h` (its tree header) is kept beside them in `third-party/libcanard/lib/cavl2`. The library is the v5 API (callback based, `canard_t`), which differs from v4 (`canardInit`, `canardRxAccept`).

## Build, flash, run

```bash
python3 -m venv venv && venv/bin/pip install pyserial
bash ports/libcanard/build.sh               # ports/libcanard/out/libcanard.out, about 20 s
python3 tools/preflight_image.py mspm0g3519 ports/libcanard/out/libcanard.out
python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>
python3 tools/frl/frl.py flash --board mspm0g3519 --image ports/libcanard/out/libcanard.out --probe <serial>
venv/bin/python3 ports/libcanard/host/libcanard_test.py --port <port>
```

The console is the probe's serial port at 115200 baud. Commands: `help`, `mode classic|fd`, `log 0|1`, `hb 0|1`, `mf <n> <seed> [dump]`, `svc <n>`, `corrupt 1|2|3`, `oom 1..5`, `stat`, `reboot`. Classic mode runs at 1 Mbit/s; CAN FD at 1 Mbit/s with a 5 Mbit/s data phase.

## The line

The MSPM0 SDK 2.11.00.07 has MCAN examples for this board (`mcan_loopback`, `mcan_single_message_tx`, `mcan_message_rx`); no Cyphal example was found in it. What was done: reused the CAN driver written for CANopenNode (`ports/canopennode`), enlarged it for 64 byte elements and extended identifiers, wrote the library's allocator, clock and transmit callbacks and a test console. Problems met are under "If it does not work".

Verdict: works in loopback; error frames, bus-off, the library's node-ID collision handling with a second real node, and the hardware acceptance filters (the library supports them; the driver accepts every frame) are untested.

## Limits and what a real two-node bus needs

Loopback proves the stack and the driver, not a bus: the controller echoes every frame it sends, so there is no arbitration against another node, no acknowledgement from another node, no transceiver or cable delay, no bit errors, and the 1 Mbit/s and 5 Mbit/s rates were only checked against the controller's own clock. The two nodes share one controller, one clock and one message RAM. The LaunchPad has no CAN transceiver (the user guide SLAU947 lists none; the SDK's MCAN examples say to wire the pins to a TCAN1042DEVM evaluation module). CAN0 TX is PA12 on header J4 pin 32 and CAN0 RX is PA13 on J4 pin 31; no CANH or CANL pin exists on the board. Each node needs a 3.3 V CAN FD transceiver board with TX to J4 pin 32 (PA12) and RX to J4 pin 31 (PA13), 3.3 V and ground, CANH to CANH and CANL to CANL between the two boards, and 120 ohm termination at both ends. Each board would then run one node, and the `lpbkModeEnable` call in `board/bsp.c` would be left out. This was not tried.

## If it does not work

**64 byte CAN FD frames come out with repeating bytes.** Cause: the controller's message RAM is 1,024 bytes (1 kB), addresses wrap at its end, and a layout of 72 byte elements runs past it. Fix: 7 receive and 6 transmit elements, ending at byte 968.

**A Cyphal service request arrives but no response is sent.** Cause: `canard_subscribe_*` initializes the whole subscription struct, so a `user_context` set before the call was gone; the callback then wrote through a null pointer, which does nothing on a Cortex-M0+ and raised no fault. Fix: set `user_context` after subscribing.

**A corrupted-frame test shows no counter change (`err.rx_transfer` stays put).** Cause: the test reused transfer-ID 7 within the library's 2 s transfer-ID timeout, so the library dropped it as a duplicate before any CRC check. That is correct behavior and a trap for tests that restart their counter. Fix: do not reuse an ID inside 2 s.

**On CAN FD a 50 byte request arrives as 63 bytes.** Cause: a frame is padded to a valid length and the receiver cannot tell padding from data. Fix: a server uses the data type's length, not the length it receives.

**Receive timestamps step backwards by 1 ms now and then.** Cause: the CAN interrupt cut into the tick handler between its start and its increment and read the microsecond clock 1 ms early. Fix: give the tick handler and the CAN interrupt the same priority, and read the tick's pending bit instead of the counter's flag.
