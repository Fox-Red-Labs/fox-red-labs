# Does nanopb (Protocol Buffers in C) run on the LAUNCHXL-F2800137, with its 16-bit char?

Yes. The pinned copy of nanopb 0.4.9.3 (zlib license, in `third-party/nanopb`) runs on the LAUNCHXL-F2800137 with no edit to nanopb: the bytes it encodes on the C28x equal the bytes Google's protobuf library (Python) makes for each test message, it decodes them back to the same field values, and the malformed inputs are refused with the same error text as on a Mac. Two build settings are needed, and one input behaves differently from the Mac (the known difference in the table).

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Self-check result | 167 of 167 pass, in each of 3 resets | stock nanopb source with two build settings | measured | `logs/run1.txt` to `logs/run3.txt` |
| Board output against the Mac's | 243 of 244 comparable lines equal, 0 different, 1 known difference; the `ENC`, `DEC` and `REJECT` lines all equal | each of the 3 runs | measured | `logs/compare-run1.txt` to `logs/compare-run3.txt` |
| The known difference | the board accepts 300 for a field with `int_size IS_8` and stores `0x012C`; the Mac refuses it with `integer too large` | only the input 300 was tried; one `LIMIT` line, not counted in the 167 | measured | `logs/run1.txt`, `logs/host-output.txt` |
| Control: stock source, 8-bit check counted | 167 pass, 1 fail | same source and settings; the 8-bit check (`u8_field_300`) counted as a check (168 checks); 1 reset | measured | `logs/control-stock-run.txt`, `logs/control-stock-compare.txt` |
| Control: stock source, no settings | does not compile, errors in 3 files | built with neither build setting; the log's header names its command, `NOPATCH=1`, and step 6 (`NOCONFIG=1`) stops on the same first error | measured | `logs/stock-build-no-config.txt`, `logs/reader-steps-check.txt` |
| Patch to nanopb | none (0 hunks) | | measured | no `patches/` folder is tracked; `build.sh` applies one only if it exists |
| Flash | 28.0 kB (14.3k words) in all; nanopb runtime code 8.4 kB (4.3k words) | `-O2`, encoder, decoder and common code | measured | `logs/size.txt`, `logs/sections.txt` |
| RAM | 15.8 kB: 11.6 kB data (6.0k words), 4.0 kB stack the linker reserves, 0.2 kB driver code run from RAM; stack use not measured | the test image, with message structs twice over and several buffers | measured | `logs/size.txt`, `logs/sections.txt` |
| Encode, 117-octet message | 38.1k cycles (`encode_cycles=38111`), 317.6 us | mean of 200 calls, CPU timer 1 at the configured 120 MHz (`logs/clock-config.txt`), same in 3 runs | measured | `logs/run1.txt` to `logs/run3.txt` |
| Decode, same message | 41.7k cycles (`decode_cycles=41713`), 347.6 us | mean of 200 calls, same in 3 runs | measured | `logs/run1.txt` to `logs/run3.txt` |

```text
ok   encoded bytes equal Google protobuf: ints_64bit_max
ok   encoded bytes equal Google protobuf: big_300
REJECT u32_value_2_pow_32: integer too large
```

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **Protocol Buffers** (protobuf) is Google's compact binary format for structured messages, described in a `.proto` file; **nanopb** is a C implementation for small chips that turns each message into a C struct plus a table. A **varint** is protobuf's variable-length integer. **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word, and `sizeof` counts 16-bit words. **SCI** is the chip's UART. **Probe serial** is the XDS110 probe's serial number, which `python3 ../../tools/frl/frl.py detect` prints (`frl` is that script, `tools/frl/frl.py`). **cl2000** is TI's C28x compiler. 1 kB = 1,024 bytes; sizes in bytes count 2 per C28x word. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS (`--abi=eabi`, `-ml`), C2000Ware 26.02.00.00, CCStudio 21.0.1, pyserial 3.5, Python protobuf 7.37.0, grpcio-tools 1.86.0, Apple clang 17.0.0 for the Mac build (`logs/tool-versions.txt`, `logs/generator.txt`).

Contents: [The board](#the-board), [Ten-minute path](#ten-minute-path), [What the image checks](#what-the-image-checks), [What upstream says, and what the port changes](#what-upstream-says-and-what-the-port-changes), [If you see this](#if-you-see-this), [Limits](#limits), [Where these facts come from](#where-these-facts-come-from), [Next step](#next-step).

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at a configured 120 MHz with an FPU (configured, not measured: the build sets SYSCLK = 20 MHz * 48 / (2 * 4 * 1), `logs/clock-config.txt`; the `IDLE` lines in `logs/run1.txt` arrive about 1 s apart and `board/main.c` counts 120,000,000 timer ticks per line); 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's serial port (`board/hw.c`, `flash_run.sh`) |
| Types | `CHAR_BIT` 16, `sizeof(int)` 1, `sizeof(uint32_t)` 2, `sizeof(uint64_t)` 4, `sizeof(double)` 4, `sizeof(pb_byte_t)` 1 (`logs/run1.txt`, `READY` line) |

## Ten-minute path

Needs CCStudio 21.0.1 (its scripting runner) installed in `/Applications/ti/ccs2101` (for step 7, use your own `ccs` folder if the version or place differs), cl2000 25.11.1.LTS and C2000Ware 26.02.00.00 under `/Applications/ti` (or `FRL_C2000_CGT` and `FRL_C2000WARE` naming their folders), pyserial for `/usr/bin/python3` (install it with `/usr/bin/python3 -m pip install pyserial`; step 4 uses it), and one LAUNCHXL-F2800137. Run every command from `ports/nanopb-c2000`. The generated files `gen/stress.pb.c`, `gen/stress.pb.h` and `board/vectors.h` are in the folder, so no generator is needed to build.

1. Back up the flash: `python3 ../../tools/frl/frl.py backup --board f2800137 --probe <probe serial>`. You should see `main flash: 262144 bytes, read twice, identical, sha256 338feba16c599500` and `OK: backed up`. Then copy the backup into this folder, with the path printed after `Backup:` in place of `<backup folder>`: `mkdir -p out/bak && cp "<backup folder>/main-flash.bin" out/bak/` (`logs/flash-and-backup.txt`).
2. Build: `bash build.sh`. You should see `compiler warnings: 0` and a `flash_used_words=14320` line.
3. Run the same checks on the Mac, with the stock nanopb source (needs a C compiler, `cc`): `bash host/build_host.sh logs/my-host-output.txt`. You should see `NANOPB CHECK: PASS (167 checks passed, 0 failed)` in `logs/my-host-output.txt` and `LIMIT int_size IS_8 field given 300: refused: integer too large` on the screen (`logs/reader-steps-check.txt`).
4. Check the image, write it, reset and capture: `PROBE=<probe serial> bash flash_run.sh logs/my-run1.txt`. You should see `SAFE: no check fired`, `verifyBinaryProgram: ok`, `readback equal to image` and `NANOPB CHECK: PASS (167 checks passed, 0 failed)`.
5. Compare the board with the Mac: `python3 host/compare.py logs/my-host-output.txt logs/my-run1.txt`. You should see `0 different, 1 known difference` and three `equal: True` lines.
6. To see the stock failure, build without the two settings: `NOCONFIG=1 OUT=$PWD/out/noconfig bash build.sh`. You should see `BUILD FAILED` and `error: identifier "uint8_t" is undefined`.
7. Restore the board: `FRL_PROBE=<probe serial> /Applications/ti/ccs2101/ccs/scripting/run.sh host/flash.js "$PWD/out/bak/main-flash.bin" "$PWD/out/bak/restore-readback.bin" && cmp out/bak/main-flash.bin out/bak/restore-readback.bin`. The two file paths must be absolute. You should see `verifyBinaryProgram: ok` and no output from `cmp` (`logs/restore.txt`, `logs/reader-steps-check.txt`).

To change the messages, make a Python environment with `python3 -m venv out/venv && out/venv/bin/pip install protobuf grpcio-tools pyserial`, edit `proto/stress.proto` and `proto/stress.options`, then run `cd proto && ../out/venv/bin/python3 ../../../third-party/nanopb/generator/nanopb_generator.py -I . -D ../gen stress.proto && cd ..` and `out/venv/bin/python3 host/gen_vectors.py > board/vectors.h` (`logs/generator.txt` shows the same generator command with another output folder, and that its files are byte-identical to the committed ones). The test messages in `board/test_core.c` must then be changed to match.

## What the image checks

`board/test_core.c` is one source file for the Mac and the board. For each of 25 messages it builds the message in C, encodes it, compares the bytes with the bytes Google's protobuf library made for the same values (`board/vectors.h`, made by `host/gen_vectors.py`), decodes the reference bytes, compares every field with the source values, and encodes the decoded struct again. That is 6 checks per message, 150 in all. The text it prints uses no `printf`: 64-bit values are written as hex by hand, so the two compilers cannot format them differently.

| Group | Messages or inputs | Checks |
|---|---|---|
| Varints | 9 messages: values 0, 1, 255, 256, 65535, 65536, 32-bit maximum, 64-bit maximum and minimum, `int32`, `int64`, `sint32`, `sint64`, bool, an enum with values 300 and -2 | 54 |
| Fixed-width and floating point | 4 messages: `fixed32`, `sfixed32`, `fixed64`, `sfixed64`, `float` (1.5, 3.14159274, 1e-30), `double` (pi, 0.1, 1e300) | 24 |
| Strings and bytes | 3 messages: one with a 3-character string, a 6-octet `bytes` holding 0x00 and 0xFF and a 5-character note; one with a 31-octet string, a 20-octet `bytes` and a note with UTF-8 characters of 2 and 3 octets; one empty | 18 |
| Repeated fields | 2 messages: packed `uint32`, `sint32`, `fixed32`, `double`, repeated strings, 3 repeated submessages (one empty); and an empty one | 12 |
| Nested, `oneof`, `optional` | 5 messages: each `oneof` member, a nested `Fixeds`, `optional` set to 0 and to -1, a `oneof` number set to 0 | 30 |
| Long message | 1 message of 592 octets (a 300-octet `bytes` and a 280-character string, so two-octet lengths) | 6 |
| `int_size` options | 1 message: an `IS_8` field and an `IS_16` field at their largest values | 6 |
| Malformed input | 16 inputs, each refused with nanopb's error text compared with the Mac's: cut-off varint, 11-octet varint, length past the end, string and `bytes` too long, wrong wire type, cut-off `fixed32` and `fixed64`, array too long, value above 2^32 - 1, zero tag, cut-off submessage, `IS_16` field given 65536, `bytes` 301 into 300, 3-octet packed `fixed32`, length 2^32 - 1 | 16 |
| Unknown fields | an unknown varint and an unknown length-delimited field are skipped, the known field kept | 1 |

Total 150 + 16 + 1 = 167. After the summary line the image prints one `LIMIT` line, which is not counted (see Limits). It then prints `IDLE` once a second.

## What upstream says, and what the port changes

Upstream (`third-party/nanopb`, 0.4.9.3) has three provisions that matter here:

- `pb.h:51-52` and `pb.h:140-152`: the fast little-endian path `PB_LITTLE_ENDIAN_8BIT` is set only when `CHAR_BIT == 8`. With `CHAR_BIT` 16 the fixed-width encode and decode (`pb_encode.c` from line 646, `pb_decode.c` from line 1474) use shifts and masks. The `READY` line shows `PB_LITTLE_ENDIAN_8BIT=undefined`, and every fixed-width value matched.
- `pb.h:233-242`: `pb_byte_t` is `uint8_t` if `UINT8_MAX` is defined, else `uint_least8_t`, "to support platforms where uint8_t does not exist". cl2000's `stdint.h` does not define `UINT8_MAX` for this chip, so `pb_byte_t` is a 16-bit type holding 0 to 255 (`logs/run1.txt`, `UINT8_MAX=undefined`, `sizeof(pb_byte_t)=1`).
- `pb.h:19`, `PB_NO_PACKED_STRUCTS`: not defined here; the build and the run work without it, and defining it was not tried.

What stopped the stock build, and the two settings (`build.sh`, `NPCFG`):

1. **`uint8_t` is undefined.** The generator writes `uint8_t` and `int8_t` for fields with `int_size IS_8` (`third-party/nanopb/generator/nanopb_generator.py`, lines 98 to 122), and `gen/stress.pb.h` line 92 uses it. cl2000 has none. `--preinclude=board/nanopb_c28x.h` supplies `typedef unsigned char uint8_t;` (16 bits wide).
2. **`DOUBLE_MUST_BE_8_BYTES`.** The generated `gen/stress.pb.c` (generator line 2354) asserts `sizeof(double) == 8`. On this chip `double` is 64 bits with `--abi=eabi` but `sizeof` counts 16-bit words, so it is 4 (`logs/run1.txt`, `sizeof(double)=4`). `--define=PB_NO_STATIC_ASSERT=1` (`pb.h:57-58`, `pb.h:175`) switches the static asserts off. With the typedef in, this was the only assert that fired (`logs/stock-build-static-assert.txt`), and with that one line changed in a copy of the generated file every other assert passed (`logs/stock-build-static-assert-fixed-copy.txt`). The setting switches off the asserts for every message you add; check a new `.proto` with the asserts on.

Nothing else needed a change: the library compiles with no warning, and the encoder and decoder are used as upstream has them. The board layer is `board/hw.c` (SCI-A console, timer) and `board/main.c`.

## If you see this

- `error: identifier "uint8_t" is undefined` in `stress.pb.h`: pre-include `board/nanopb_c28x.h` (`logs/stock-build-no-config.txt`).
- `static assertion failed with "DOUBLE_MUST_BE_8_BYTES"`: define `PB_NO_STATIC_ASSERT=1` (`logs/stock-build-static-assert.txt`).
- A field with `int_size IS_8` accepts a value the Mac refuses (the known difference in the table): use `IS_16` or the default and check the range in your code (`logs/run1.txt`, `LIMIT` line).
- No lines on the serial port: the port must be open before the reset; use `flash_run.sh`.

More in `FAQ.md`.

## Limits

The messages are built and decoded on the chip; nothing was exchanged with a second device, and no UART stream was fed to the decoder. Not tried: callbacks, `malloc` (`PB_ENABLE_MALLOC`) and pointer fields, extensions, `proto2` required fields, `PB_FIELD_32BIT`, `PB_NO_PACKED_STRUCTS`, `PB_VALIDATE_UTF8`, `PB_CONVERT_DOUBLE_FLOAT`, other compiler versions, `-O0`, `-O3` and the default `double` size without `--abi=eabi`. An input buffer holding a word above 0xFF was not tried. The `int_size IS_8` difference, cause suspected: nanopb's decoder (`pb_decode.c:1544`) finds an unsigned field's width by comparing `data_size` with `sizeof(uint_least16_t)` and then `sizeof(uint_least8_t)`, and both sizes are 1 word here (`sizeof(pb_size_t)=1`, `sizeof(pb_byte_t)=1`, `logs/run1.txt`), so the 8-bit branch cannot be told from the 16-bit one by size. Whether the field descriptor carries another width was not checked beyond `pb_decode.c` lines 1529 to 1553, so no patch was written. The two outputs for the input 300 are in the table. The timing was not compared with the Arm port and the cause of the encode and decode cycle counts in the table was not investigated. The image was written with `host/flash.js`; the stock-source control is a separate build of the same source with the 8-bit check counted.

## Where these facts come from

Machine: a Mac, CCStudio 21.0.1 scripting runner, one LAUNCHXL-F2800137 on one XDS110 probe, 2026-12-13. Expectation: `EXPECTATION.txt`. Data: `RESULTS-ROWS.csv`, `logs/`. Backup and restore: `logs/flash-and-backup.txt`, `logs/restore.txt`.

## Next step

Put your own message in `proto/stress.proto`, regenerate and run steps 2 to 5 again (the paragraph after step 7 gives the generator commands). For the Arm port of nanopb, read [`../nanopb/README.md`](../nanopb/README.md).
