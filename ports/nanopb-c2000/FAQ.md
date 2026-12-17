# nanopb on the LAUNCHXL-F2800137: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the run or log it comes from. Checked 2026-12-13.

### The build stops with `error: identifier "uint8_t" is undefined` in `stress.pb.h`.

cl2000's `<stdint.h>` has no 8-bit types, and nanopb's generator writes `uint8_t` for a field with `int_size IS_8` (`gen/stress.pb.h` line 92). Pre-include a header with `typedef unsigned char uint8_t;` (16 bits wide, holding 0 to 255): `--preinclude=board/nanopb_c28x.h`. Keep that header out of files that include driverlib; a comment in `board/nanopb_c28x.h` says driverlib's `hw_types.h` defines its own `uint8_t`. With it the error and a second one, `error: expression must have a constant value` in `stress.pb.c`, are gone (`logs/stock-build-no-config.txt`, `logs/stock-build-static-assert.txt`).

### The build stops with `static assertion failed with "DOUBLE_MUST_BE_8_BYTES"`.

The generated `stress.pb.c` asserts `sizeof(double) == 8`. On this chip `sizeof` counts 16-bit words, so a 64-bit `double` (`--abi=eabi`) is 4 (`logs/run1.txt`, `READY` line: `sizeof(double)=4`). Define `PB_NO_STATIC_ASSERT=1`, which `pb.h` offers for this (`build.sh`). With the `uint8_t` typedef in, this was the only assert that fired, and with that one line changed in a copy of the generated file every other assert passed (`logs/stock-build-static-assert.txt`, `logs/stock-build-static-assert-fixed-copy.txt`). The setting turns off the asserts for any message you add later: build a new `.proto` once with the asserts on and look at what fires.

### An `int_size IS_8` field accepts 300, and the Mac says `integer too large`.

The image and the Mac print different `LIMIT` lines for this input: both lines are in the README table (the known difference; `logs/run1.txt`, `logs/host-output.txt`). Suspected cause: the decoder compares a field's size with `sizeof` (`pb_decode.c:1544`), and `sizeof` is 1 word for both an 8-bit and a 16-bit field here (`logs/run1.txt`, `READY` line); no patch or test confirmed it. Use `IS_16` or the default width and check the range in your code. `IS_16` is checked: a 16-bit field given 65536 is refused with `integer too large` on the board too (`logs/run1.txt`, `REJECT u16_field_65536`). The comparison script prints the `LIMIT` line as a known difference (`logs/compare-run1.txt`).

### A cut-off packed `fixed32` field is refused with `array overflow`, not `end-of-stream`.

`REJECT packed_fixed32_3_octets: array overflow` is what the Mac prints and what the board prints (`logs/run1.txt`, `logs/host-output.txt`). In the packed-array code the loop ends on the failed read and the next test reports `array overflow` when octets are left in the packed field (`pb_decode.c:501-513`). The message is the library's, the same on both machines.

### `NANOPB CHECK: FAIL` and a line starting `FAIL`.

 Each check prints one line, `ok` or `FAIL`, with its name after the colon (`logs/run1.txt`). Compare with the Mac: `python3 host/compare.py logs/host-output.txt logs/run1.txt` prints each line that differs. The control build with the 8-bit check counted printed a `NANOPB CHECK: FAIL` line for the 8-bit field (README table; `logs/control-stock-run.txt`). After any change to `board/test_core.c`, rebuild the Mac output with `bash host/build_host.sh logs/host-output.txt` first.

### No lines arrive on the serial port.

Open the probe's serial port before the reset; the image starts about 0.2 s after the reset (`logs/run1.txt`, first line). Use `flash_run.sh` or `host/capture.py`, which hold the port open (`logs/run1.txt`).

### `Error: Unable to open file: out/bak/main-flash.bin` from the restore command.

The CCStudio scripting runner does not resolve file names against the folder the command was typed in. Give `host/flash.js` absolute paths, for example `"$PWD/out/bak/main-flash.bin"`; the same command then ends `verifyBinaryProgram: ok` (`logs/reader-steps-check.txt`).

## Mistakes to avoid

- Do not turn off the static asserts without looking at which one fires first: here it was one assert, about `double` (`logs/stock-build-static-assert.txt`).
- Do not trust the range check of an `IS_8` field on this chip (`logs/run1.txt`, `LIMIT` line).
