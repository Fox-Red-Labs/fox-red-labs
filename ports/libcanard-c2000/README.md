# Does libcanard (Cyphal/CAN) run on the LAUNCHXL-F2800137, with its 16-bit char?

Works, with a 2-hunk patch. libcanard 5.0 (MIT, the pinned copy in `third-party/libcanard`) runs on the LAUNCHXL-F2800137's classic CAN controller (DCAN) in internal loopback and passes 47 of 47 self-checks in each of 3 resets, with output equal to the Mac's line by line. The stock source builds but sends wrong identifiers on this chip, because it shifts a 16-bit `int` by 22 (compiler warning in `logs/build-warnings.txt`, details under "What upstream says"; the compiled code was not inspected). It was never on a real bus.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Self-check result | 47 of 47 pass, in each of 3 resets | patched source; one line per check | measured | `logs/run1.txt` to `logs/run3.txt` |
| Board output against the Mac's | 98 of 98 compared lines equal, 0 different; 47 of 47 check lines equal | each of the 3 runs, Mac built from the stock source | measured | `logs/compare-run1.txt` to `logs/compare-run3.txt` |
| Checks through the CAN block | 41 of 47; 317 frames sent and read back, 0 lost | frames go out through the DCAN mailboxes and come back through its receive mailboxes before reassembly | measured | `logs/run1.txt`, `LINKSUM` and `no_frame_lost_in_the_link` lines |
| Checks on the CPU only | 6 of 47: `oom_tx_frame_publish_refused`, `oom_tx_transfer_publish_refused`, `tx_transfer_larger_than_queue_refused`, `node_id_range`, `no_blocks_left_after_destroy`, `no_frame_lost_in_the_link` | no frame leaves the library in these | measured | `logs/run1.txt`, lines marked `[cpu]` |
| Stock source on the board | builds with 4 warnings; 30 of 47 pass, 17 fail; 43 of 98 compared lines equal the Mac's | same checks, no patch; 1 reset | measured | `logs/stock-run.txt`, `logs/stock-compare.txt`, `logs/build-warnings.txt` |
| Patch | 2 hunks in `canard.c`, 2 lines changed | `patches/c28x.patch`; the Mac output is the same with and without it | measured | `patches/c28x.patch`, `logs/host-patched-compare.txt` |
| Flash | 39.1 kB (`flash_used_words=20004`) in all; libcanard code and constants 13.3 kB | `-O2`, whole test image | measured | `logs/size.txt`, `logs/sections.txt` |
| RAM | 20.9 kB (`ram_used_words=10726`): 16.8 kB data, 4.0 kB stack the linker reserves, 0.2 kB driver code run from RAM; stack use not measured | the test image, with its block pools and buffers | measured | `logs/size.txt`, `logs/sections.txt` |
| 300-octet transfer, published and reassembled | 9,455 us mean (1.13M cycles; min 9,439 us, max 9,493 us) | 44 frames, 1 Mbit/s configured, 100 transfers, CPU timer 1 at the configured 120 MHz (`logs/clock-config.txt`), same in 3 runs | measured | `logs/run1.txt` to `logs/run3.txt`, `TIME transfer_300_octets` line |
| One 8-octet frame through the controller | 151.4 us (18.2k cycles) | 200 frames, driver only, no library | measured | `logs/run1.txt`, `TIME link_only` line |

```text
ok   frames_1 [link]: octets=1 frames=1 id=0x1063E90B tid=0 tail_first=0xE0 tail_last=0xE0 crc16=none
FAIL frames_1 [link]: octets=1 frames=1 id=0x0063E90B tid=0 tail_first=0xE0 tail_last=0xE0 crc16=none
```

The first line is from the patched image (`logs/run1.txt`), the second from the stock one (`logs/stock-run.txt`): the identifier is `0x0063E90B` instead of `0x1063E90B`, so the priority bits are gone.

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **Cyphal/CAN** (formerly UAVCAN) is a publish-subscribe and request-response protocol on CAN with 29-bit identifiers. A **subject** is a topic, a **service** is a request with a response, and a **transfer** is one message, split into several frames if it does not fit one, with a 16-bit transfer CRC. The **transfer-ID** is a 5-bit counter (0 to 31) that numbers the transfers of one subject. The **tail byte** is the last octet of each frame: start, end and toggle bits and the transfer-ID. **DCAN** is the chip's classic CAN controller (8-octet frames); C2000Ware 26.02.00.00 ships no CAN FD (MCAN) driver for this chip, so the port uses DCAN, and whether the chip's MCAN block works was not checked. **Internal loopback** means the controller receives its own frames and drives no pin. **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word, and `sizeof` counts 16-bit words. **Probe serial** is the XDS110 probe's serial number, which `python3 ../../tools/frl/frl.py detect` prints (`frl` is `tools/frl/frl.py`). **cl2000** is TI's C28x compiler. 1 kB = 1,024 bytes; sizes in bytes count 2 per C28x word. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS (`--abi=eabi`, `-ml`), C2000Ware 26.02.00.00, CCStudio 21.0.1, pyserial 3.5, Apple clang 17.0.0 for the Mac build (`logs/tool-versions.txt`).

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [What the image checks](#what-the-image-checks), [What upstream says, and what the port changes](#what-upstream-says-and-what-the-port-changes), [If you see this](#if-you-see-this), [Limits](#limits), [Where these facts come from](#where-these-facts-come-from), [Next step](#next-step).

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at a configured 120 MHz with an FPU (configured, not measured: `logs/clock-config.txt`); 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| CAN | DCAN (`CANA_BASE`), classic CAN, extended identifiers, internal loopback with silent mode, no pin muxed (`board/hw.c`); C2000Ware ships no MCAN (CAN FD) driver for this chip, and whether its MCAN block works was not checked (`../canopennode-c2000/README.md`, "Which CAN block") |
| Console | SCI-A (the chip's first UART) on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's serial port (`board/hw.c`, `flash_run.sh`) |
| Types | `CHAR_BIT` 16, `sizeof(int)` 1, `sizeof(void*)` 2, `sizeof(uint_least8_t)` 1, `sizeof(canard_us_t)` 4, `sizeof(canard_t)` 106 (`logs/run1.txt`, `INFO` line) |

## Ten-minute path

Needs CCStudio 21.0.1 (its scripting runner) installed in `/Applications/ti/ccs2101`, cl2000 25.11.1.LTS and C2000Ware 26.02.00.00 under `/Applications/ti` (or `FRL_C2000_CGT` and `FRL_C2000WARE` naming their folders), pyserial for `/usr/bin/python3` (install it with `/usr/bin/python3 -m pip install pyserial`; step 4 uses it), a C compiler (`cc`) for the Mac steps, and one LAUNCHXL-F2800137. Run every command from `ports/libcanard-c2000`.

1. Back up the flash: `python3 ../../tools/frl/frl.py backup --board f2800137 --probe <probe serial>`. You should see `main flash: 262144 bytes, read twice, identical, sha256 338feba16c599500` and `OK: backed up`. Then copy the backup into this folder, with the path printed after `Backup:` in place of `<backup folder>`: `mkdir -p out/bak && cp "<backup folder>/main-flash.bin" out/bak/` (`logs/flash-and-backup.txt`).
2. Build the patched image: `bash build.sh`. You should see `compiler warnings: 2` and a `flash_used_words=20004` line.
3. Run the same checks on the Mac, with the stock libcanard source: `bash host/build_host.sh logs/my-host-output.txt`. You should see `CANARD CHECK: PASS (47 checks passed, 0 failed)`.
4. Check the image, write it, reset and capture: `PROBE=<probe serial> bash flash_run.sh logs/my-run1.txt`. You should see `SAFE: no check fired`, `verifyBinaryProgram: ok`, `readback equal to image` and `CANARD CHECK: PASS (47 checks passed, 0 failed)`.
5. Compare the board with the Mac: `python3 host/compare.py logs/my-host-output.txt logs/my-run1.txt`. You should see `98 equal, 0 different` and `FRM lines equal: True`.
6. To see the stock failure on the board, build, write and run the unpatched library: `NOPATCH=1 PROBE=<probe serial> bash flash_run.sh logs/my-stock-run.txt`, then `python3 host/compare.py logs/my-host-output.txt logs/my-stock-run.txt`. You should see `CANARD CHECK: FAIL (30 checks passed, 17 failed)` and `43 equal, 55 different`.
7. Restore the board: `FRL_PROBE=<probe serial> /Applications/ti/ccs2101/ccs/scripting/run.sh host/flash.js "$PWD/out/bak/main-flash.bin" "$PWD/out/bak/restore-readback.bin" && cmp out/bak/main-flash.bin out/bak/restore-readback.bin`. The two file paths must be absolute. You should see `verifyBinaryProgram: ok` and no output from `cmp` (`logs/restore.txt`).

## What the image checks

`board/test_core.c` is one source file for the Mac and the board. Three Cyphal/CAN nodes (node-IDs 11, 22 and 33) share one frame link; a node never gets its own frames back, as on a real bus. On the Mac the link is a variable (`host/host_main.c`). On the board it is the DCAN controller: each frame is written into the transmit mailbox, sent at 1 Mbit/s, received by a receive mailbox and read back, one at a time, before the next frame (`board/main.c`, `board/hw.c`). Time is a counter the checks advance, so both machines print the same text. Test payloads come from a fixed pseudo-random generator, and each frame and payload is checked against the Cyphal/CAN rules written out in the test (tail byte, toggle bit, transfer-ID, identifier layout, CRC-16 computed bit by bit), not against the library's own output.

| Group | Checks | Count |
|---|---|---|
| Messages of 1, 7, 8, 63 and 300 octets (13-bit subject 1001) | frames (identifier, count, tail bytes, transfer CRC) and reassembled payload for each size; the 300-octet stream of 44 frames and 346 octets | 11 |
| 16-bit subject 40000, 10 octets | frames and payload | 2 |
| Service 100, request of 20 octets and response of 30 octets | frames and payload of each | 4 |
| Anonymous transfer (made by hand: the library cannot send one) | a single frame is delivered with source 255; a start frame without end is refused | 2 |
| Subscription filtering | unsubscribed subject, unserved service and other destination, message against service, unsubscribe and resubscribe | 4 |
| Transfer-ID timeout of 1 s, and of 0 | first transfer, repeat after 100 ms refused, repeat after 1.5 s accepted, timeout 0 accepts a repeat | 4 |
| Bad frames (3 frames of a 15-octet transfer, replayed through the link) | out of order, in order after the error, duplicate middle frame, duplicate start frame, flipped bit (CRC error), frames without start, clean transfer after the errors | 7 |
| Transmit queue | priority order of 6 transfers (priorities 6, 3, 4, 0, 4, 2); full 64-frame queue drops the oldest transfer; a 500-octet transfer is refused | 3 |
| Several publishers, transfer-ID wrap | two nodes send 63 octets at once, frames alternate; 40 transfers, transfer-ID 31 followed by 0 | 2 |
| Out of memory | a failing `tx_frame`, `tx_transfer`, `rx_session` or `rx_payload` allocation, and a pool that holds one receive buffer | 5 |
| Housekeeping | `canard_set_node_id` range; no block left after `canard_destroy`; no frame lost in the link | 3 |

Total 47. The allocator is the port's own: three pools of fixed blocks in `board/test_core.c`, because o1heap, the allocator upstream suggests, is not in `third-party`. The image then runs 100 timed 300-octet transfers and 200 timed driver-only frames (`TIME` lines, board only), prints the `BOARD` line and repeats `IDLE` once a second. The Mac prints no `TIME` or `BOARD` line.

## What upstream says, and what the port changes

libcanard 5.0 is written for odd platforms: `canard.c` line 46 defines its octet as `typedef unsigned char byte_t;`, the public API uses `uint_least8_t`, the CRC code masks each octet with `BYTE_MAX` (line 195) and payload copies use `memcpy`, which counts in chars. On this chip all of that works unchanged: tail bytes, transfer CRC and payload bytes of the stock build equal the Mac's (`logs/stock-compare.txt`: the 18 `FRM` lines of the five message sizes differ from the Mac's only in the identifier; the `DIFF` lines 4 to 29 show it).

What does not work is 16-bit `int` arithmetic on a 32-bit identifier. The build log of the stock source names it (`logs/build-warnings.txt`), and the patch (`patches/c28x.patch`, 2 hunks) changes two lines:

1. **`canard.c` line 449, `((1U << CAN_ID_MSb_BITS) - 1U)` with `CAN_ID_MSb_BITS` 22.** `1U` is 16 bits here, so the shift is undefined (`warning: shift count is too large`, `logs/build-warnings.txt`). Every frame of the stock image left with identifier bits 23 to 28 cleared (`logs/stock-run.txt`: `id=0x0063E90B` for `0x1063E90B`): priority (bits 26 to 28, `PRIO_SHIFT` on line 52), the service flag (bit 25), the request flag (bit 24) and bit 23, which the 16-bit subject sets. That is what a mask of 16 bits instead of 22 would do; the compiled code was not inspected, and the patched image sends the right identifiers. The 17 failing checks all trace to this: frames and payload of the five message sizes (priority 0 instead of 4), the 16-bit subject (bit 23 lost, so the subject differs and the transfer is not delivered), the service request (flags lost, so not delivered, so the response went to node 0), and the priority order (all six frames priority 0). The patch writes `UINT32_C(1) << CAN_ID_MSb_BITS`.
2. **`canard.c` line 1623, `((port_id & 0xFFU) << 16U)` in the legacy v0 service path.** Same kind of shift, flagged by the same warning. No check runs the v0 path, so this hunk was compiled but never run on the board.

The other two stock warnings (line 2080, `enumerated type mixed with another type`) stay in both builds and had no effect on a check. The three `static_assert`s on structure sizes (`canard.c` lines 349 to 352, 427, 1286) compile and pass. The board layer is `board/hw.c` (SCI-A console, timer, DCAN with 29-bit identifiers, from the CANopenNode driver in `../canopennode-c2000/board/hw.c`) and `board/main.c`.

## If you see this

- `warning: shift count is too large` at `canard.c` line 449 and wrong identifiers on the wire: apply `patches/c28x.patch` (`logs/build-warnings.txt`, `logs/stock-run.txt`).
- `CANARD CHECK: FAIL` with `id=0x0063E90B`: the stock library is in the image; build without `NOPATCH=1` (`logs/stock-run.txt`).
- No lines on the serial port: the port must be open before the reset; use `flash_run.sh`.
- `Error: Unable to open file: out/bak/main-flash.bin` in step 7 (logged in `ports/nanopb-c2000/logs/reader-steps-check.txt`, same board and runner): give `host/flash.js` absolute paths.

More in `FAQ.md`.

## Limits

Everything stays on the chip: the frames go through the DCAN controller in internal loopback, so there was no second device, no arbitration against another node, no acknowledgement from another node and no transceiver. The bit rate of 1 Mbit/s is configured (`logs/clock-config.txt`); the per-frame time in the table is consistent with it but is not a measurement of the rate. Not tried: a real CAN bus, CAN FD (C2000Ware has no MCAN driver for this chip; the MCAN block was not checked), the receive acceptance filter hook (`filter_count` 0), two interfaces (`CANARD_IFACE_COUNT` is 1), the legacy v0 (DroneCAN) API, redundant-interface duplicate handling, node-ID collision handling, deadlines expiring in the transmit queue (`tx_expiration`), other compiler versions, `-O0`, `-O3`, upstream's o1heap, and any use of the library from an interrupt. Stack use was not measured. The cause of the first patch hunk is the compiler's own warning together with the identifier bits in the log; the compiled code was not inspected. The timing was not compared with the Arm port (`../libcanard`), whose controller is a CAN FD one.

## Where these facts come from

Machine: a Mac, CCStudio 21.0.1 scripting runner, one LAUNCHXL-F2800137 on one XDS110 probe, 2026-12-13. Expectation: `EXPECTATION.txt` (written before the build; its addendum compares it with the logs). Data: `RESULTS-ROWS.csv`, `logs/`. Backup and restore: `logs/flash-and-backup.txt`, `logs/restore.txt`. Reader steps run as written: `logs/reader-steps-check.txt`.

## Next step

Send your own message through the library: add a `canard_publish_13b` call and a subscription in `board/test_core.c`, then run steps 2 to 5 again. For the Arm port of libcanard on a CAN FD controller, read [`../libcanard/README.md`](../libcanard/README.md).
