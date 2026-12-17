# libcanard on the LAUNCHXL-F2800137: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. Checked 2026-12-13.

### The compiler prints `warning: shift count is too large` for `canard.c`, line 449 or line 1623.

`int` is 16 bits on this chip, so `1U << 22` and `(port_id & 0xFFU) << 16U` shift past the width (`logs/build-warnings.txt`). Build without `NOPATCH=1`: `build.sh` applies `patches/c28x.patch` to a copy under `out/lib` and the two warnings are gone (`logs/build-warnings.txt`, patched section).

### Frames leave with the wrong identifier, for example `id=0x0063E90B` where the Mac prints `id=0x1063E90B`.

The stock source clears identifier bits 23 to 28 (priority, service and request flags) on this chip (`logs/stock-run.txt`, `logs/stock-compare.txt`). Apply the patch; with it the `FRM` lines equal the Mac's (`logs/compare-run1.txt`).

### `CANARD CHECK: FAIL (30 checks passed, 17 failed)`.

This is the stock source on the board (`logs/stock-run.txt`). Build and write the patched image (`PROBE=<probe serial> bash flash_run.sh logs/run1.txt`); it prints `CANARD CHECK: PASS (47 checks passed, 0 failed)` (`logs/run1.txt`).

### A service request is never delivered, and the response check shows `octets=0`.

With the stock source the request identifier loses its service and request flags, so the receiver sees a message, not a request (`logs/stock-run.txt`, `service_request_frames` and `service_request_payload` lines). Same fix: the patch.

### `ASSERT canard.c line N` on the console.

`board/canard_config.h` makes the library's assertion print its line and stop. Look the line up in `third-party/libcanard/libcanard/canard.c`. No assertion fired in any logged run (`logs/run1.txt`).

### No lines arrive on the serial port.

Open the probe's serial port before the reset; the image starts about 0.2 s after it (`logs/run1.txt`, first line). Use `flash_run.sh` or `host/capture.py`, which hold the port open.

### `Error: Unable to open file: out/bak/main-flash.bin` from the restore command.

 Give `host/flash.js` absolute paths, for example `"$PWD/out/bak/main-flash.bin"`, as the run in `logs/reader-steps-check.txt` does. The message with a relative path is logged on the same board and runner in `ports/nanopb-c2000/logs/reader-steps-check.txt`.

### A check line shows `[cpu]` instead of `[link]`.

`[cpu]` means no frame went through the controller in that check (see the README table). Nothing to fix.

## Mistakes to avoid

- Do not read the checks that pass on the stock source as proof the stock build is sound: those checks do not look at identifier bits 23 to 28 (`logs/stock-compare.txt`).
- Do not push a run of frames into the controller without reading them back: it has one transmit mailbox (a controller slot that holds one frame), so `board/main.c` accepts the next frame only after the last one came back.
