# Unity on the LAUNCHXL-F2800137: if you see this, do that

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS](AGENTS.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md). An **octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word. 1 kB = 1,024 bytes. Checked 2026-12-13 with cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, Unity v2.7.0.

## Why does TEST_ASSERT_EQUAL_UINT8(0x1FF, 0xFF) fail with "Expected 511 Was 255"?

Unity's 8-bit assertions cast both values to a 16-bit `unsigned char`, which does not cut to 8 bits. Five tests of `tests/suite_check.c` that pass on the Mac fail with stock Unity (`logs/stock-run1-suite_check.txt`, line `test_PASS_uint8_value_above_255_is_cut:FAIL: Expected 511 Was 255`). Apply `patches/unity-c28x.patch` (4 hunks in `unity_internals.h` and `unity.c`: 53 casts replaced by two macros): all 117 tests then give the Mac's result in 3 runs (`logs/grade-suite_check.txt`). Or mask the value yourself (`w & 0xFF`) before the assertion.

## Why does the run stop with no Unity summary line after I set UNITY_INT_WIDTH to 32?

The chip's `int` is 16 bits, but with 32 Unity types `UNITY_INT32` as `int`, so 32-bit values are cut to 16 bits. With `UNITY_INT_WIDTH 32` the log ends after `test_FAIL_int64` with no summary and no `#FRL END` (the cause of the stop was not isolated), and `test_PASS_within` fails (`logs/rung-int-width-32-suite_check.txt`). Use 16 (`board/unity_config.h`); Unity's own guess is also right (`logs/rung-auto-widths-suite_check.txt`).

## Why does Unity say two different pointers are equal?

`UNITY_POINTER_WIDTH` is 16, so only the low 16 bits of a 22-bit address are compared. `test_FAIL_ptr_above_16_bits` passes wrongly with 16 (`logs/rung-ptr-width-16-suite_check.txt`); pointers are 32 bits wide on this chip (`#SIZE sizeof_void_ptr=2` chars, `logs/run1-suite_check.txt`), so the config says 32.

## Why does a 64-bit assertion ignore the high word?

`UNITY_LONG_WIDTH` is 64, so Unity types its 64-bit integer as `unsigned long`, which is 32 bits here. `test_FAIL_int64_high_word` passes wrongly (`logs/rung-long-width-64-suite_check.txt`). Long is 32 bits and `long long` 64; leave `UNITY_LONG_WIDTH 32` and define `UNITY_SUPPORT_64`.

## Why does TEST_ASSERT_EQUAL_DOUBLE miss a difference of 1 at 2^24?

Unity's double type is 32 bits: under `--abi=coffabi`, or with `UNITY_DOUBLE_TYPE float`. Under `--abi=eabi`, the default, `double` is 64 bits and the test passes as meant. Under `--abi=coffabi` `sizeof(double)` is 2 chars (`logs/compile-probes.txt`), and `UNITY_DOUBLE_TYPE float` shows the result: `test_FAIL_double_needs_64_bits` passes wrongly (`logs/rung-double-float-suite_check.txt`). For a coffabi build set `UNITY_DOUBLE_TYPE long double` (64 bits there, not run).

## Why is the Unity failure "Memory Mismatch. Byte 2" not the byte I expected?

Unity counts `unsigned char` elements, which are 16-bit words here. Byte 2 is the third word of a `uint16_t` array; the Mac says Byte 4 for the same data (`logs/run1-suite_check.txt` and `logs/mac-suite_check.txt`, `test_FAIL_memory_last_word`). Memory lengths must be `sizeof`, never a literal octet count.

## Why do bit masks print 16 characters and 40000 in an int array come out as -25536?

`int` is 16 bits, so Unity prints a bit mask with 16 characters where the Mac prints 32, and the `int` array element 40000 wraps to -25536. The pass or fail result is the same as the Mac's; only the message text differs, in 7 tests (the eighth is the Byte 2 test above) (`logs/grade-suite_check.txt`: `test_FAIL_bits` shows `Expected 01010101XXXXXXXX` on the chip, and `test_FAIL_int_array` shows `Expected -25536 Was -25535` where the Mac shows `Expected 40000 Was 40001`). Keep expected values within 16 bits for `int` arrays, or use `int32_t` arrays.

## Why does error: invalid attribute for "struct" appear on __attribute__((packed))?

cl2000 does not accept `packed` on a struct. The line is `error: invalid attribute for "struct a"` (`logs/compile-probes.txt`). `#pragma pack(1)` compiles with `warning: unrecognized #pragma` and does nothing: the struct keeps its natural layout (`test_PASS_struct_pragma_pack_naive`, `logs/run1-suite_traps.txt`). A packed wire format is built octet by octet (`test_PASS_struct_layout_portable`).

## Why does error: identifier "uint8_t" is undefined appear?

cl2000's `<stdint.h>` has no 8-bit types. Define `typedef unsigned char octet;`; it is 16 bits wide and holds 0 to 65535, so mask where a value is made (`logs/compile-probes.txt`; `test_PASS_uint8_max_naive`).

## Why is my memcpy of "4 bytes" copying two uint32_t, or overwriting the neighbor?

`memcpy` and `memmove` count chars. `memcpy(&s, src, 4)` copies 4 words: two `uint32_t` (`test_PASS_memcpy_count_naive`), and for `uint16_t` it overwrites the two guard elements after a 2-element array (`test_PASS_memcpy_overrun_naive`, `logs/run1-suite_traps.txt`). Use `n * sizeof(element)`. Copying a `uint32_t` into an octet buffer with `memcpy` puts two 16-bit words in the first two chars; shift and mask instead (`test_PASS_memcpy_value_portable`).

## Why does a uint8_t sum or counter not wrap at 256?

The 8-bit type is 16 bits wide. `octet o = 255; o++` gives 256, and a checksum sum of 0xF0 and 0x20 gives 0x110, not 0x10 (`test_PASS_octet_wraps_naive`, `test_PASS_sum8_naive`, `logs/run1-suite_traps.txt`). Mask with `& 0xFF` after each add. The same applies to a `(uint8_t)` cast, which stays 0x1234 for 0x1234 (`test_PASS_cast_uint8_naive`).

## Why does a CRC over a uint32_t give the wrong value?

`(const unsigned char *)&u32` with `sizeof u32` is two chars, and the CRC loop shifts each char left by 8 inside a 16-bit value, so only its low octet counts. For 0x12345678 the chip gives 0xEA28 (the CRC of the octets 0x78, 0x34) and the Mac 0x543A (`test_PASS_crc_over_object_naive`, `logs/run1-suite_traps.txt`). Split the value into 4 octets first (`test_PASS_crc_over_object_portable`). A CRC over an octet array is right: 0x29B1 for "123456789" (`test_PASS_crc_over_octets_works`).

## Why do x * 1000U and a + b give small wrong numbers?

`int` and `unsigned int` are 16 bits. `uint16_t x = 100; x * 1000U` is 34464, and 60000 + 60000 is 54464 (`test_PASS_times_1000_naive`, `test_PASS_u16_sum_naive`, `logs/run1-suite_traps.txt`). Cast one operand to `uint32_t` first.

## Why does snprintf print "1,4464" for 70000L?

`%d` reads one 16-bit word and a `long` argument is two. `snprintf(out, n, "%d,%d", 70000L, 5)` printed `1,4464`; the long goes on the stack high word first, so the first `%d` takes the high word (`test_PASS_printf_d_naive`, `logs/run1-suite_traps.txt`). Use `%ld` and `%lu` for 32-bit values and cast every argument.

## Why is b[0] << 24 zero?

An octet is promoted to a 16-bit `unsigned int`, and a shift by 16 or more is undefined in C. In this build `b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]` for AA BB CC DD gives 0x0000CCDD (`test_PASS_shift24_naive`, `logs/run1-suite_traps.txt`). Cast the first operand to `uint32_t`. A 2-octet value, `b[0] << 8 | b[1]`, is fine (`test_PASS_shift8_u16_works`).

## Why is sizeof my wire struct 4, and offsetof wrong?

`sizeof` counts 16-bit chars and members are word aligned. A struct of octet, `uint16_t` and `uint32_t` is 4 chars (8 octets) with `seq` at char 2, where the wire format is 7 octets (`test_PASS_struct_layout_naive`, `logs/run1-suite_traps.txt`). Serialize each field; do not `memcpy` the struct.

## Why do bit-fields differ from the Mac?

A bit-field container is a 16-bit `unsigned int`. `struct { unsigned a:4; unsigned b:12; }` is 2 octets here and 4 on the Mac (`test_PASS_bitfield_size_naive`); a 32-bit container is 4 octets on both, and the first field is the low bits on both (`test_PASS_bitfield_size_32_works`, `test_PASS_bitfield_order_works`).

## Why does (int)c show 255 for (char)0xFF, and (unsigned)c show 0xFFFF for -1?

Plain `char` is signed and 16 bits wide. `(char)0xFF` is 255, not -1, and `(unsigned)(char)-1` is 0xFFFF (`test_PASS_char_to_unsigned_naive`, `logs/run1-suite_traps.txt`). Mask with `& 0xFF` before printing or comparing.

## Why is there no output on the serial port?

The port was opened after the reset, or the image was not reset after the write. The chip keeps the old image until it is reset and prints once. Hold the port open first and reset second: `host/capture.py` does it; the whole run takes under 1 s after the reset script returns (`logs/run1-suite_check.txt`, first line).
