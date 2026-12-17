# Fusion 1.3.4 on the LP-MSPM0G3507 and LP-MSPM33C321A: every emulator result, size and expectation

Detail behind [README.md](README.md). Checked on a Mac on 2026-12-14; the board runs on the first two boards are in [RESULTS-BOARD.md](RESULTS-BOARD.md), and every other row here is emulated, computed or linked only. Terms: [vocab](../../docs/vocab.md) and the README. 1 kB = 1,024 bytes; exact byte counts are in `RESULTS-ROWS.csv`.

## The Mac reference

| Check | Result | Log |
|---|---|---|
| Host tests | 5 of 5 pass | `logs/host-test.txt` |
| Same checksums at `-O0` and `-O2` | Yes | `logs/host-ref.txt` |
| Quaternion length | Within 0.00013 of 1 over 1,024 updates | `logs/host-ref.txt` |
| Against the author's Python package | Largest difference 1.4e-9 with both built with the normal square root; 1.2e-4 with this program on the library's default | `logs/host-test.txt`, `logs/host-imufusion-default-build.txt` |
| Fused multiply-add allowed | The last bits change | `logs/host-ref.txt` |
| State | 124 bytes on the Mac, 62 words of 16 bits on the C28x | `logs/host-ref.txt`, `logs/sizeof-f2800137.txt` |

## Instructions per update in the emulator

Steady state (rows 512 to 1,023), `-Os`, with an empty loop subtracted (`logs/emu-*-Os.json`):

| Core | 9-axis | 6-axis | 6-axis, first 256 updates | 9-axis model cycles | 6-axis model cycles |
|---|--:|--:|--:|--:|--:|
| Cortex-M0+ (LP-MSPM0G3507 image) | 12,744 | 8,114 | 10,267 | 17,571 | 11,248 |
| Cortex-M33 with FPU (LP-MSPM33C321A image) | 247 | 169 | 594 | no model | no model |

On the Cortex-M0+, counting by block and counting one instruction at a time agree. The emulator's Cortex-M0 model stands in for the Cortex-M0+. The Cortex-M33 count includes the few instructions a conditional block skips: 5,126 against 5,101 in the check run.

What changes the 9-axis count (`logs/emu-*.json`):

| Change | Cortex-M0+ | Cortex-M33 |
|---|---|---|
| `-O2` in place of `-Os` | 12,758 | 263 |
| The moving rows | 12,718 | 247 |
| `FUSION_USE_NORMAL_SQRT` | 13,522 (6 percent more; 4 percent more model cycles) | 224, which is not a time: square root and divide take more than one cycle |

## Result bits against the Mac

An update counts as equal when all four quaternion numbers have the same bits.

| Core | 9-axis equal | Largest difference | 6-axis equal, at rest |
|---|---|---|---|
| Cortex-M33 | 1,024 of 1,024, on both inputs and with either square root | 0 | 572 of 1,024, largest difference 1.2e-7 |
| Cortex-M0+ | 141 of 1,024 at rest, 61 moving | 9.1e-9 at rest, 1.2e-7 moving | 139 of 1,024, largest difference 2.8e-9 |

Two experiments change one thing each. The same image runs again with some of its routines answered from the Mac (`logs/emu-*-ieee-addsub*.json`, `logs/emu-*-host-trig.json`):

| Image | Answered from the Mac | 9-axis equal | 6-axis equal |
|---|---|---|---|
| Cortex-M0+ | Add and subtract, with the IEEE result | 1,024 of 1,024, on both inputs | 1,024 at rest, 1,023 moving |
| Cortex-M0+, moving rows | Add and subtract, and `atan2f`, `sinf`, `cosf` | 1,024 | 1,024 |
| Cortex-M33 | `atan2f`, `sinf`, `cosf` (299 calls of each) | 1,024, on both inputs | 1,024, on both inputs |

The experiments show which routines to swap for the bits to match. They do not show why those routines differ.

## The Cortex-M0+ soft-float routines

`tests/softfloat_vs_ieee.py` calls the routines in the LP-MSPM0G3507 image (TI Arm Clang 5.1.1.LTS) with 50,000 random pairs each and compares with IEEE single arithmetic (`logs/softfloat-mspm0g3507-Os.txt`). Operands are between 1e-4 and 1e3:

| Routine | Different from IEEE | By how much |
|---|---|---|
| `__aeabi_fadd` | 179 of 50,000 (0.36 percent) | One unit in the last place, every time |
| `__aeabi_fsub` | 203 of 50,000 (0.41 percent) | One unit in the last place, every time |
| `__aeabi_fmul`, `__aeabi_fdiv` | 0 of 50,000 | |

Example: `0xbd20425c + 0x39fbe6c1` gives `0xbd1e4a8f`; IEEE gives `0xbd1e4a8e`.

With operands drawn from every normal number:

- Add and subtract differ in 43 of 49,606 and 42 of 49,661 pairs, again by one unit in the last place.
- Multiply and divide differ only in the sign of a zero: 2,252 of 47,156 and 2,330 of 47,147 pairs give +0 where IEEE gives -0.
- When an operand or the result is subnormal (smaller than 1.18e-38), add and subtract differ in all 394 and 339 pairs, multiply and divide in 2,764 of 2,844 and 2,798 of 2,853. Example: `0x804a9151 + 0x9591eb71` gives 0; IEEE gives `0x9591eb71`.

## Images (linked; the first two also ran on their boards, see [RESULTS-BOARD.md](RESULTS-BOARD.md))

| Board, core | Build | Whole image | RAM | Fusion code linked in | Log |
|---|---|--:|--:|--:|---|
| LP-MSPM0G3507, Cortex-M0+ | TI Arm Clang `-Os` | 50.1 kB flash | 2.2 kB | 3.6 kB | `logs/size-mspm0g3507-Os.txt` |
| LP-MSPM33C321A, Cortex-M33 | TI Arm Clang `-Os` | 43.6 kB flash | 2.1 kB | 2.4 kB | `logs/size-mspm33c321a-Os.txt` |
| LAUNCHXL-F2800137, C28x | TI C2000 compiler, size setting | 53.6 kB flash | 935 words | 6.6 kB | `logs/size-f2800137-Os.txt` |
| LP-AM243, Cortex-R5F | TI Arm Clang 4.0.4 `-Os`, Thumb | 73.2 kB loaded to RAM | 56.8 kB, of which 53.0 kB are the SDK's heap and stacks | 2.5 kB | `logs/size-am243x-Os.txt` |

Every image holds the 36.0 kB input table. RAM includes the stack. The Cortex-M figures for linked Fusion code are in `logs/linked-fusion-code.txt`; the `-O2` and normal-square-root builds are in `logs/` too.

Library code beside Fusion (`logs/code-*.txt`): the Cortex-M0+ image links 4.8 kB of C library, 4.5 kB of it math, and 2.3 kB of compiler support routines. The Cortex-M33 image links 1.1 kB of C library, 0.9 kB of it math, and 612 B of support routines. The C28x image links seven software float routines, 542 words.

## Against `EXPECTATION.txt` (written before any build)

| Expectation | Result |
|---|---|
| Unit quaternion within 1e-3 | Held: 1.3e-4 |
| Within 1e-5 of the author's Python package | Missed on the default build: 1.2e-4. With matching square roots, 1.4e-9 |
| Fused multiply-add changes the last bits | Held |
| No math-library call on the update path | Missed for 6-axis: the start-up phase calls three |
| State 112 to 132 bytes | Held: 124 |
| Compiles unmodified on every core | Held on all four |
| Cortex-M0+ bits equal to the Mac's | Missed: add and subtract differ from IEEE single arithmetic by one unit in the last place in about 0.4 percent of calls. With IEEE results in their place the bits are equal |
| Cortex-M33 bits equal to the Mac's | Held for 9-axis, missed for 6-axis |
| Cortex-M0+ instructions: 9-axis 14k (8k to 28k), 6-axis 8.5k (5k to 17k) | Held: 12.7k and 8.1k |
| Normal square root costs the Cortex-M0+ 8 to 25 percent | Missed: 4 to 6 percent |
| Fusion code size | Held on the two Cortex-M cores. On the Cortex-R5F 2.5 kB in Thumb state, against 2.5 to 5.0 kB written for Arm state. Missed on the C28x: 3.4k words against 1.0k to 2.5k |
| Soft-float library 1.5 to 3.5 kB | Held: 2.3 kB |
| Board cycles | Not tested |
