# What should an assistant know before running Unity (or any 8-bit-char test code) on the LAUNCHXL-F2800137?

Short answer: use `board/unity_config.h` and `patches/unity-c28x.patch`, never a literal byte count, and mask every octet. Unity v2.7.0 compiles with cl2000 unchanged and every assertion family works except the 8-bit ones, which compare 16-bit values. Every line below comes from a run of this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, CCStudio 21.0.1, Unity v2.7.0.

## Do this

- Build with `bash build.sh` (`PATCH=1` for the patched Unity); it copies `third-party/unity/src` into `out/` and leaves the original alone (`logs/size-suite_check.txt`).
- Run `python3 tools/preflight_image.py f2800137 <image.out>` before every write; all builds here got "SAFE" (`logs/preflight-suite_check.txt`).
- Write the main flash with `host/flash.js`, compare the read-back with `cmp`, hold the serial port open, then reset: `flash_run.sh` does all of it (`logs/run1-suite_check.txt`).
- Grade a run with `host/check_run.py` against `EXPECTATION.txt` and the Mac's output (`logs/grade-suite_check.txt`, `logs/grade-suite_traps.txt`).

## Widths and types, as printed by the chip

- `CHAR_BIT` is 16; `sizeof` counts 16-bit chars: int 1, long 2, long long 4, float 2, double 4, long double 4, `void *` 2 (`logs/run1-suite_check.txt`, `#SIZE` lines).
- `UINT_MAX` is 0xFFFF and `ULONG_MAX` 0xFFFFFFFF; Unity's own guess gives the same widths as the three settings in the config (`logs/rung-auto-widths-suite_check.txt`).
- Pointers are 32 bits: a flash constant prints at 0x86505, a RAM variable at 0x885A (`logs/run1-suite_check.txt`). `UNITY_POINTER_WIDTH 16` makes two pointers that differ above bit 15 compare equal (`logs/rung-ptr-width-16-suite_check.txt`).
- `double` is 64 bits under `--abi=eabi` (sizeof 4 chars, 53 mantissa bits). Under `--abi=coffabi` it is 32 bits (`logs/compile-probes.txt`).
- `<stdint.h>` has no `uint8_t`: `identifier "uint8_t" is undefined` (`logs/compile-probes.txt`).
- Plain `char` is signed and 16 bits wide: `CHAR_MAX` is 32767 (`tests/suite_traps.c`, `test_PASS_char_range_naive`, `logs/run1-suite_traps.txt`).

## What Unity does here

- Stock Unity gives 5 wrong answers in 117 tests: the 8-bit macros cast to a 16-bit `unsigned char` and compare 0x1FF with 0xFF as unequal (`logs/stock-run1-suite_check.txt`, `logs/grade-stock-suite_check.txt`). The patch fixes them (`logs/grade-suite_check.txt`).
- Unity masks array elements to 8 bits itself, so `TEST_ASSERT_EQUAL_UINT8_ARRAY` needs no patch (`logs/stock-run1-suite_check.txt`, `test_PASS_uint8_array_elements_above_255_are_cut`).
- `UNITY_INT_WIDTH 32` on this chip stops the run after `test_FAIL_int64` with no summary line, and `test_PASS_within` fails (`logs/rung-int-width-32-suite_check.txt`).
- `UNITY_LONG_WIDTH 64` makes the 64-bit compare ignore the high word (`logs/rung-long-width-64-suite_check.txt`).
- A 32-bit `UNITY_DOUBLE_TYPE` makes a double compare at 2^24 + 1 pass wrongly (`logs/rung-double-float-suite_check.txt`).
- Memory-compare and array failure messages count chars: "Byte 2" is the third 16-bit word (`logs/run1-suite_check.txt`, `test_FAIL_memory_last_word`).

## 16-bit char traps, each asserted on the chip

- `sizeof(uint32_t)` is 2; write 4, or `sizeof * CHAR_BIT / 8` (`tests/suite_traps.c`, `test_PASS_sizeof_naive`, `logs/run1-suite_traps.txt`).
- `memcpy(buf, &v, sizeof v)` puts two 16-bit words in two chars, not four octets; shift and mask (`test_PASS_memcpy_value_naive`).
- A literal `4` as a count copies 4 chars: two `uint32_t`, and four `uint16_t` where two were meant (`test_PASS_memcpy_count_naive`, `test_PASS_memcpy_overrun_naive`).
- `(unsigned char)0x1234` stays 0x1234 and `octet++` goes from 255 to 256; add `& 0xFF` (`test_PASS_cast_uint8_naive`, `test_PASS_octet_wraps_naive`).
- `uint16_t * 1000U` and `uint16_t + uint16_t` are computed in 16 bits; cast one operand to `uint32_t` (`test_PASS_times_1000_naive`, `test_PASS_u16_sum_naive`).
- `snprintf("%d,%d", 70000L, 5)` gives `1,4464`; use `%ld` (`test_PASS_printf_d_naive`).
- A struct of octet, `uint16_t`, `uint32_t` is 4 chars, not the 7-octet wire size; `#pragma pack(1)` is ignored and `__attribute__((packed))` does not compile (`test_PASS_struct_layout_naive`, `test_PASS_struct_pragma_pack_naive`, `logs/compile-probes.txt`).
- `b[0] << 24` on an octet is a shift of a 16-bit unsigned int by 24 and gives 0; widen to `uint32_t` first (`test_PASS_shift24_naive`).
- A CRC over `(const unsigned char *)&u32` sees two chars, and only their low octets reach the CRC (`test_PASS_crc_over_object_naive`).
- `memcmp(&a, &b, 4)` compares four chars, reaching into the next member (`test_PASS_memcmp_count_naive`).

## Board

- The backup of the main flash before the work is `out/bak/main-flash.bin` (sha256 in `logs/backup.txt`); the restore and its read-back are in `logs/restore.txt`.
- No DCSM or OTP address is written: the flash image starts at word address 0x80000 (BEGIN), FLASH_MAIN uses 0x4828 words from 0x82000 and `.TI.ramfunc` loads at 0x867d8 with length 0x58 (`logs/sections.txt`), and preflight checks the never-write ranges (`logs/preflight-suite_check.txt`).
