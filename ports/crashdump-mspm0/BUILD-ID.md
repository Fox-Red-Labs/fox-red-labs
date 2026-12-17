# Build id: the decoder refuses an ELF that is not the one that crashed

Each build gets a 32-bit id. The record carries it, and `crashdump_decode.py` compares it with the id inside the ELF you give it. A different id is refused with exit 3 and no function names, so a stale ELF cannot give you a wrong function. This ran on all three boards: 15 of 15 wrong-ELF refusals on the LP-MSPM0L2228, 18 of 18 on the LP-MSPM0L1306 and 18 of 18 per build on the LP-MSPM0C1104, with the right ELF decoding every time. This page is the detail behind the [README](README.md). 1 kB = 1,024 bytes.

## How it works

TI Arm Clang 5.1.1.LTS has no GNU-style `--build-id` option, so the build script makes the id.

1. After every object is compiled and before the link, `board/gen_build_id.py` hashes (SHA-256, first 4 bytes) the name and bytes of every object file plus the linker command file, in sorted name order. It writes `build_id.c` with `const uint32_t crashdump_build_id = 0x........;`. That file is compiled as its own object and left out of the hash. Same objects give the same id; any change to code, flags or the linker file gives a new one.
2. The application passes `crashdump_build_id` to `crashdump_init()`. The kit copies it into word 2 of the record when it captures.
3. The decoder reads the same symbol's 4 bytes from the ELF's data sections and compares it with word 2.
4. The record format is version 2: word 2 is the link's `crashdump_build_id`.

Decoder rules: ids equal, decode. Ids differ: one line on standard error naming both ids, exit 3, no function names. A version 1 record, or an ELF with no `crashdump_build_id` symbol, is named as such and refused with exit 4 unless you give `--allow-unverified`, which prints a `WARNING:` line first. With no `--elf` the report shows registers only.

## Right ELF and wrong ELF, from a board

Right (`logs/final-mspm0l1306/decode/run1-fault2-right-elf.txt`, exit 0): `crashdump record (format version 2): HardFault, build id 0xcfb1e30d (matches the ELF), CRC OK`.

Wrong (`logs/final-mspm0l1306/decode/run1-fault2-wrong-elf.txt`, exit 3): `decode refused: wrong ELF: the record is from build id 0xcfb1e30d, this ELF is build id 0x4198fe80`.

## Cost

RAM: 0 bytes (the record word and the block already existed; the constant is in flash). Kit object: 0 bytes. Whole image: +0 bytes on three of the four builds measured and +8 bytes on the C1104 default build (`logs/sizes-buildid.txt`, host builds with no board).

## Limits

- The id is 32 bits, so two different builds share an id with chance 2^-32. It catches a stale ELF; it does not authenticate one.
- A relinked copy of the same objects has the same id and counts as the same build.
- The objects carry the build folder in their debug info, so the same sources built in another folder give another id (tested: the final runs' ids differ from the ids of the same sources built earlier in another folder). Keep the ELF of every build you ship.
- The wrong-ELF tests used the L1306 build's ELF (L2228), a rebuild at another optimization level (L1306) or the other build (C1104). A close rebuild of the same source was not tried.
- The example's `BOOT` line does not print the id; the decoder does.

## Where it lives

| Part | File |
|---|---|
| Id generator | `board/gen_build_id.py` |
| Called by | `build.sh`, `board/build_small.sh` |
| Declaration, record version 2 | `crashdump/crashdump.h` |
| Check and options | `host/crashdump_decode.py` (`--allow-unverified`) |
| Tests | `host/test_crashdump.py` (class `BuildIdTests`), `board/host_test_small.py` |

## Tests

Host tests: `host/test_crashdump.py` runs 28 tests, OK in 3 of 3 runs (`logs/host-buildid/host-tests-run*.txt`). A real pair of ELFs: a record from the L1306 build decodes against its own ELF and is refused (exit 3) against the C1104 build's ELF (`logs/host-buildid/real-elf-refusal.txt`). Board runs: `logs/final-mspm0l2228/`, `logs/final-mspm0l1306/`, `logs/final-mspm0c1104/`. The expectation written before the build is in `EXPECTATION-build-id.txt`.
