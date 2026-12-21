# isotp-c (ISO 15765-2) on the LAUNCHXL-F2800137, with its 16-bit char

Works, with no library file edited, if the build defines `ISOTP_BYTE_ORDER_LITTLE_ENDIAN`. Without it the library compiles without a warning and puts wrong bytes on the wire: a 7-byte message starts with `70` where the standard says `07`. Two such links still understand each other, so a loopback transfer does not show the fault. With the define, 30 of 30 checks pass in each of 3 runs. Internal loopback only; it was never on a real bus.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Checks, with the define | 30 of 30 in each of 3 runs | frames compared with bytes written out from the standard, frames made by hand, 45 transfers of 1 to 4,095 octets, errors | measured | `logs/run1.txt` to `logs/run3.txt` |
| Checks, stock build (control) | 13 pass, 17 fail | same image without the define, 1 run | measured | `logs/stock-run.txt` |
| 4,095 octets | 81.2 ms mean (81.18 to 81.28) | 585 data frames, 74 flow-control frames, block size 8, 1 Mbit/s, 20 transfers a run | measured | `logs/run1.txt`, `transfer_4095_x20` |
| 100 octets | 2.11 ms mean | same | measured | `logs/run1.txt`, `transfer_100_x20` |
| Gap between frames, STmin 2 ms and 5 ms | 3.0 and 6.0 ms mean; never below the setting | 124 gaps each | measured | `logs/run1.txt`, `separation_*` |
| Give up when the other side is silent | 100 ms (sender), 101 ms (receiver) | library constant of 100 ms | measured | `logs/run1.txt`, `*_times_out` |
| Library size | 2.5 kB: 1.6 kB code, 0.8 kB constants | `isotp.obj`, `-O2`, without `sprintf` | measured | `logs/size.txt` |

```text
ok   wire_single_frame_7: 07 1B 1D F3 9A DB 50 E4        (logs/run1.txt)
FAIL wire_single_frame_7: 70 1B 1D F3 9A DB 50 E4        (logs/stock-run.txt)
ok   single_frame_7_delivered: got=7                     (logs/stock-run.txt: the same wrong frame, accepted)
```

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md) (answers on [byte order](../../c2000-launchpad/FAQ.md#why-does-my-can-or-protocol-library-work-in-loopback-on-the-c28x-and-not-with-another-device), [bits above bit 7](../../c2000-launchpad/FAQ.md#why-do-can-frames-from-a-ported-library-carry-bytes-above-255-on-the-c28x), [RAM](../../c2000-launchpad/FAQ.md#what-do-i-drop-from-isotp-c-to-fit-it-in-the-f2800137s-ram) and [`uint8_t`](../../c2000-launchpad/FAQ.md#why-does-a-library-written-for-arm-fail-on-the-c28x-with-error-20-identifier-uint8_t-is-undefined)). **ISO-TP** (ISO 15765-2) carries messages of up to 4 kB over 8-byte CAN frames: a single frame, or a first frame and numbered consecutive frames, paced by flow-control frames with a block size and a least gap (**STmin**). **Octet** is an 8-bit value; a C `char` is 16 bits on this chip, so each octet takes one 16-bit word. **DCAN** is the chip's classic CAN controller. 1 kB = 1,024 bytes; a C28x word is 2 bytes.

## What to change in your own project

1. **Define the byte order.** Add `--define=ISOTP_BYTE_ORDER_LITTLE_ENDIAN`. `isotp_defines.h` sets it only under `__GNUC__`; TI's C2000 compiler (`cl2000`) 25.11.1 defines neither `__GNUC__` nor `__BYTE_ORDER__` (`logs/compiler-macros.txt`), so the big-endian frame layout is used and the two halves of byte 0 swap places.
2. **Supply `uint8_t`.** cl2000's `stdint.h` has no 8-bit types. `board/c28x_types.h` adds one, with `--preinclude`.
3. **Mask every octet to 8 bits in `isotp_user_send_can`.** The library's words carry leftover bits above bit 7: its bit-fields fill 8 of 16 bits, and a cast to `uint8_t` removes nothing. `hw_can_send` in `board/hw.c` does `data[i] & 0xFFU`. The runs counted 21.4k such words in 21.3k frames (exact counts, 21361 and 21334: `logs/run1.txt`).
4. **Leave room for `sprintf`, or replace it.** `isotp.c` formats one error text it never uses. `board/main.c` has an empty one; its comment records that the real `sprintf` did not fit beside the buffers in the chip's 36 kB of RAM.

## Build and run

Needs CCStudio, cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, pyserial, and one LAUNCHXL-F2800137. The image runs from RAM; nothing is written to flash. From the repository root:

```bash
bash ports/isotp-c-c2000/build.sh
python3 ports/isotp-c-c2000/host/run.py <probe serial> ports/isotp-c-c2000/out/isotp.out my-run.txt
STOCK=1 bash ports/isotp-c-c2000/build.sh      # the control, in out-stock/
```

The build prints a line like `ram_used_words=17341 ram_used_bytes=34682 (code, data and stack; nothing in flash)` and ends with a line that starts `built ` and gives the full path of `out/isotp.out`. Get `<probe serial>` from `python3 tools/frl/frl.py detect`, which prints each probe's serial number ([setup guide](../../docs/frl.md)). You should see `ISOTP CHECK: PASS (30 checks passed, 0 failed)`. A reset brings back the program in flash.

## Limits

- One chip, two links, internal loopback: no second node, no transceiver, no arbitration, no bit errors.
- The frame bytes were checked against the standard's layout as written in `board/main.c`, not against another vendor's ISO-TP stack.
- The bit rate and the 120 MHz clock are configured, not measured.
- Stack use was not measured. One compiler version, `-O2`.
- The 4,095-octet transfer is faster than the 94.7 ms on the [LP-MSPM0G3519](../isotp-c/README.md) at the same bit rate and block size. The gap inside a block is the same 116 us; why the rest differs was not looked into. `EXPECTATION.txt` said 90 to 110 ms and was wrong.

## Where these facts come from

2026-12-19 (compiler check 2026-12-20), one LAUNCHXL-F2800137 on its XDS110 probe, a Mac with CCStudio 21.0.1 and cl2000 25.11.1.LTS. The macOS version and the Mac's chip were not recorded for these runs. isotp-c is the pinned copy in `third-party/isotp-c` (MIT, commit `5593428`). `EXPECTATION.txt` was written before the first build. Flash after the runs equals the backup (`logs/flash-unchanged.txt`). Rows: `RESULTS-ROWS.csv`.

## Next step

Run `bash ports/isotp-c-c2000/build.sh` and the host script above to see `ISOTP CHECK: PASS`. For the same library on an Arm chip, see [isotp-c on the LP-MSPM0G3519](../isotp-c/README.md).
