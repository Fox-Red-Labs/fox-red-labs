# What should an assistant know before porting libcanard to the LAUNCHXL-F2800137?

Short answer: build libcanard 5.0 with `patches/c28x.patch` (2 hunks, identifier shifts), `-DCANARD_IFACE_COUNT=1` and `board/canard_config.h`; the self-checks then pass (README table). Every line below comes from a run of the port in this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13.

## Do this

- Build with `bash build.sh`; it copies `third-party/libcanard` to `out/lib`, applies the patch to the copy and leaves the original alone (`build.sh`; the build output is in `logs/size.txt`). `NOPATCH=1` builds the stock source (`logs/size-stock.txt`).
- Write the image with `host/flash.js`, compare the read-back with `cmp`, and reset before reading serial (`logs/flash-and-backup.txt`, `logs/run1.txt`). `flash_run.sh` does all of it.
- Hold the serial port open before the reset with `host/capture.py` (`logs/run1.txt`).
- Check the board against a Mac build of the same test source: `python3 host/compare.py logs/host-output.txt logs/run1.txt` (`logs/compare-run1.txt`).
- Give `canard_new` a node-ID with `canard_set_node_id` before use: `canard_new` picks a random one (`canard.c` line 1988).

## 16-bit char and int, what broke and the fix

- `1U << 22` in `canard.c` line 449 is undefined with a 16-bit `int`; the stock build cleared identifier bits 23 to 28. Use `UINT32_C(1)` (`logs/build-warnings.txt`, `logs/stock-run.txt`, `patches/c28x.patch`).
- Line 1623 has the same kind of shift in the v0 path; patched, never run (`logs/build-warnings.txt`).
- Octet handling needed no change: `byte_t` is `unsigned char`, 16 bits here, and tail bytes, CRC and payloads equal the Mac's (`logs/stock-compare.txt`, `FRM` lines of the five message sizes equal except the identifier).
- `sizeof(void*)` is 2, `sizeof(canard_t)` is 106 words (`logs/run1.txt`, `INFO` line). The library's `static_assert`s on structure sizes compile (`logs/size-stock.txt`).
- The library cannot send anonymous transfers; an anonymous frame made by hand is received with source 255 (`logs/run1.txt`, `anonymous_single_frame`).
- The DCAN driver needs one transmit mailbox, so the link accepts a frame only after the previous one is read back (`logs/run1.txt`, `no_frame_lost_in_the_link`).
- Reassembly of a 300-octet transfer needs a 320-word receive block here (`board/test_core.c`, `BLK_L`); the largest use was 2 receive buffers (`logs/run1.txt`, `PEAK` line).
- Matching the Mac's output needs a fake clock the checks advance, and a clock step between two repeats when the transfer-ID timeout is 0 (`logs/run1.txt`, `tid_timeout_zero_accepts_repeat`).

## Numbers an assistant may quote

- Every result figure is in the one measured table in `README.md`; quote it from there.
- The board was restored to the flash it held before, read back equal (`logs/restore.txt`).
- Not tested: see the README, Limits.
