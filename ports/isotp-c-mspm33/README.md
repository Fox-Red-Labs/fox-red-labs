# isotp-c (ISO 15765-2) on the LP-MSPM33C321A

Works, with a one-line fix if you use block size 0. 30 of 30 checks pass in each of 3 runs with `block-size-0.patch`; the stock library passes 29. Without the fix a receiver that asks for block size 0 ("send the rest without stopping") still sends a flow-control frame after every 256 data frames. Internal loopback only, from RAM; never on a real bus.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Checks, patched | 30 of 30 in each of 3 runs | frames compared with bytes written out from the standard, frames made by hand, 45 transfers of 1 to 4,095 octets, errors | measured | `logs/run1.txt` to `run3.txt` |
| Checks, stock library | 29 pass, 1 fails: 3 flow-control frames at block size 0, 1 allowed | 4,095 octets, 1 run | measured | `logs/stock-run.txt` |
| Checks, big-endian layout forced (control) | 13 pass, 17 fail | 1 run | measured | `logs/control-run.txt` |
| 4,095 octets | 88.6 ms mean (88.5 to 88.7) | block size 8, 1 Mbit/s, 20 transfers a run | measured | `logs/run1.txt` to `run3.txt`, `transfer_4095_x20` |
| 4,095 octets, block size 0 | 70.2 ms | one transfer a run | measured | `logs/run1.txt` to `run3.txt`, `block_size_0_*` |
| 100 octets | 2.35 ms mean | block size 8 | measured | `logs/run1.txt` to `run3.txt`, `transfer_100_x20` |
| RAM | 34.6 kB, all code and buffers | `-Os`, 4 kB stack included | measured | `logs/size.txt` |

```text
ok   block_size_0_no_more_flow_control: fc=1 us=70191        (logs/run1.txt)
FAIL block_size_0_no_more_flow_control: fc=3 us=70439        (logs/stock-run.txt)
```

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md) (answer on [block size 0](../../mspm33c321a/FAQ.md#why-does-isotp-c-send-extra-flow-control-frames-when-i-set-block-size-0)). **ISO-TP** (ISO 15765-2) carries messages of up to 4,095 octets (bytes) over 8-byte CAN frames, paced by **flow-control** frames that state a **block size**: how many data frames may follow before the next flow control. 1 kB = 1,024 bytes.

## The block size 0 defect

The receiver copies the block size into an 8-bit counter and tests `0 == --link->receive_bs_count` after each data frame. With 0 the counter wraps to 255, reaches 0 again 256 frames later, and a flow control goes out. 585 data frames give 2 extra ones. isotp-c's own sender tolerates them: the transfer still finished, in 70.4 ms. What another stack does with them was not tested. The fix tests for 0 before counting down. The same line is in the library's `master` branch (read 2026-12-20). Reported with the fix: [isotp-c issue 39](https://github.com/lishen2/isotp-c/issues/39), open when read on 2026-12-20.

The [LAUNCHXL-F2800137 port](../isotp-c-c2000/README.md) passes this check with the stock library (`fc=1` in its `logs/run1.txt`). Its `char` is 16 bits (`char_bits=16` in the same log). Suspected: that makes the counter 16 bits wide, so it does not wrap within a message; no log shows the counter width.

## Build and run

Needs TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, TI's OpenOCD fork (0.12.0+dev, built 2026-10-18), pyserial and one LP-MSPM33C321A. Nothing is written to flash. From the repository root:

```bash
bash ports/isotp-c-mspm33/build.sh
python3 ports/libcanard-mspm33/host/ram_run.py run <probe serial> ports/isotp-c-mspm33/out/isotp.out my-run.txt "ISOTP CHECK:"
STOCK=1 bash ports/isotp-c-mspm33/build.sh       # the library without the patch, in out-stock/
```

The build ends with `built` and the path of `out/isotp.out`, after a line with `ram_used=35410` and `warnings=0`. Get `<probe serial>` from `python3 tools/frl/frl.py detect`, which prints each probe's serial number ([setup guide](../../docs/frl.md)). You should see `ISOTP CHECK: PASS (30 checks passed, 0 failed)`. The flash is untouched (flash hashes before and after the runs are equal: `logs/flash-unchanged.txt`).

## What is specific to this chip

- `board/hw.c` drives CANFD0 with classic frames and 11-bit identifiers: 16 receive and 4 transmit elements, 40 MHz CAN clock, no pin configured. The checks are `ports/isotp-c-c2000/board/main.c`; the build changes the board name and the CPU clock in it.
- No byte-order define is needed: TI Arm Clang sets `__BYTE_ORDER__`, and the frame bytes are right. The C2000 compiler does not set it.
- The library's `isotp.c` has CR LF line ends, which `patch` refuses. The build converts its own copy first.

## Limits

- One chip, two links, internal loopback: no second node, no transceiver, no arbitration, no bit errors.
- Not checked against another ISO-TP stack. The bit rate and the 32 MHz CPU clock are configured, not measured.
- Stack use was not measured. One compiler version, `-Os`.

## Where these facts come from

2026-12-19, one LP-MSPM33C321A on its XDS110 probe and a Mac (macOS version not recorded). isotp-c is the pinned copy in `third-party/isotp-c` (MIT, commit `5593428`). `EXPECTATION.txt` was written before the first build; it expected 30 of 30 from the stock library and was wrong. Flash before and after: `logs/flash-unchanged.txt`. Rows: `RESULTS-ROWS.csv`.

## Next step

Build the patched and the stock image (`bash ports/isotp-c-mspm33/build.sh`, then `STOCK=1`) and compare the `block_size_0` line in the two logs. To send CAN messages without ISO-TP on this chip, see [libcanard on the LP-MSPM33C321A](../libcanard-mspm33/README.md).
