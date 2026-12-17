# What should an assistant know before porting nanopb to the LAUNCHXL-F2800137?

Short answer: build the stock nanopb 0.4.9.3 source with `--preinclude=board/nanopb_c28x.h` (a `uint8_t` typedef) and `--define=PB_NO_STATIC_ASSERT=1`; no hunk is needed, and the self-checks pass (README table). Every line below comes from a run of the port in this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, CCStudio 21.0.1 (`logs/tool-versions.txt`).

## Do this

- Build with `bash build.sh`; it copies `third-party/nanopb` to `out/lib` and leaves the original alone (`logs/size.txt`, `logs/host-build-warnings.txt`). `NOCONFIG=1` builds without the two settings and stops (`logs/reader-steps-check.txt`, step 6).
- Write the image with `host/flash.js`, compare the read-back with `cmp`, and reset before reading serial (`logs/flash-and-backup.txt`, `logs/run1.txt`). `flash_run.sh` does all of it.
- Hold the serial port open before the reset with `host/capture.py` (`logs/run1.txt`).
- Keep the generated files (`gen/stress.pb.c`, `gen/stress.pb.h`) in the folder: the generator output is byte-identical to them (`logs/generator.txt`).
- Check the board against a Mac build of the same test source: `python3 host/compare.py logs/host-output.txt logs/run1.txt` (`logs/compare-run1.txt`).

## 16-bit char, what broke and the fix

- `uint8_t` is undefined: the generator writes it for `int_size IS_8` fields. Pre-include `typedef unsigned char uint8_t;` (`logs/stock-build-no-config.txt`).
- The generated code asserts `sizeof(double) == 8`; `sizeof(double)` is 4 on this chip because `sizeof` counts 16-bit words. Define `PB_NO_STATIC_ASSERT=1` (`logs/stock-build-static-assert.txt`, `logs/run1.txt`, `READY` line).
- With that assert changed in a copy, every other static assert passed (`logs/stock-build-static-assert-fixed-copy.txt`).
- `UINT8_MAX` is undefined, so `pb_byte_t` is `uint_least8_t`, 16 bits wide (`logs/run1.txt`, `READY` line).
- `PB_LITTLE_ENDIAN_8BIT` is undefined because `CHAR_BIT` is 16, so fixed32 and fixed64 use the shift path, and all of them matched Google's protobuf bytes (`logs/run1.txt`, `READY` line, `ENC fixeds_b` line, `logs/compare-run1.txt`).
- Varints above 255 and above 65535, 64-bit values, negative `sint`, packed lists, nested messages, `oneof`, `optional` and a 592-octet message all encode and decode right with no patch (`logs/run1.txt`, `ENC` and `DEC` lines; `logs/compare-run1.txt`).
- A field with `int_size IS_8` accepts an input the Mac refuses (the known difference in the README table); cause suspected, no patch written (`logs/run1.txt`, `LIMIT` line).
- A cut-off packed `fixed32` field gives `array overflow` on both machines (`logs/run1.txt`, `REJECT packed_fixed32_3_octets`).
- Print 64-bit values by hand as hex in a test: the same source then prints the same text on both compilers (`logs/compare-run1.txt`).

## Numbers an assistant may quote

- Every result figure (checks, Mac comparison, sizes, timings, the known difference) is in the one measured table in `README.md`; quote it from there.
- The board was restored to the flash it held before, read back equal (`logs/restore.txt`).
- Not tested: callbacks, malloc and pointer fields, extensions, `proto2` required fields, a UART stream into the decoder, other compiler versions, `-O0` (README, Limits).
