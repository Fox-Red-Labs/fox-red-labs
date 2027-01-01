# Ascon on MSPM0G3507, MSPM33C321A, AM243x and F2800137: Cortex-M0+, Cortex-M33, Cortex-R5F and C28x

The reference C code of Ascon, NIST's lightweight encryption and hash standard (SP 800-232, 2025), gives the right answer for every official test vector on four TI boards. Encrypting 1 kB takes 1.86 ms on the LP-MSPM0G3507 and 71 microseconds on the LP-AM243. **Status: Works.** The C28x needed one changed macro and a `uint8_t` definition.

| 1 kB, `-O2` | Core and clock | Encrypt | Decrypt | Hash |
|---|---|--:|--:|--:|
| LP-MSPM0G3507 | Cortex-M0+, 80 MHz | 149.2k cycles (145.7 per byte) | 153.8k | 418.8k (409.0 per byte) |
| LP-MSPM33C321A | Cortex-M33, 160 MHz | 77.9k (76.1 per byte) | 78.5k | 211.0k (206.0 per byte) |
| LP-AM243 | Cortex-R5F, 800 MHz | 57.0k (55.7 per byte) | 56.9k | 160.2k (156.5 per byte) |
| LAUNCHXL-F2800137 | C28x, 120 MHz | 609.6k (595.3 per byte) | 610.2k | 1.70M (1,656 per byte) |

Three runs per build. Every size, the `-Os` builds and the code sizes: [RESULTS-ROWS.csv](RESULTS-ROWS.csv). Logs: `logs/`.

Terms: [vocab](../../docs/vocab.md). Board FAQs: [LP-MSPM0G3507](../../mspm0g3507/FAQ.md), [LP-MSPM33C321A](../../mspm33c321a/FAQ.md), [LP-AM243](../../am243x/FAQ.md), [LAUNCHXL-F2800137](../../c2000-launchpad/FAQ.md). **AEAD** is encryption that also detects a changed message. The **tag** is the 16 bytes that prove it. **Reference C** is the authors' plain version, written to be read, not to be fast.

## When to pick it

- **No AES block, or software only:** on the LP-MSPM0G3507, Ascon takes 146 cycles per byte with key setup and tag included. tiny-AES-c in CBC mode (a way of chaining AES blocks) takes 425 without key setup, and detects no changes.
- **A chip with an AES block:** use the block. The LP-MSPM0G3507's takes 17 cycles per byte with key setup (ECB mode, which encrypts each block alone; no tag).
- **On the C28x it is slow:** 5.1 ms for 1 kB at 120 MHz.

The AES figures are in `data/results/mspm0g3507.csv`, rows `aes_sw_cpb` and `aes_hw_cpb`.

## The C28x trap

A `char` is 16 bits on the C28x, so there is no 8-bit type. Two things follow:

- The code does not compile until `uint8_t` is supplied. The build defines it as `uint_least8_t`.
- It then compiles, runs and gives wrong answers: 66 of 1,089 vectors decrypt, and the hash is wrong too (`logs/run-f2800137-O2-plain-1.txt`). The macro `GETBYTE` in `word.h` cuts a 64-bit word down to one byte with a cast, and that cast keeps 16 bits here.

The fix is `& 0xff` in that macro. `build.sh` applies it for the C28x only and stops if the line has changed upstream. The other three boards use the code unchanged.

## Against the written expectations

`EXPECTATION.txt` was written before the first build for any chip.

| Expectation | Measured | |
|---|---|---|
| Every official vector matches | 1,089 AEAD and 1,025 hash vectors on all four boards | met |
| The C28x fails at first, and one mask fixes it | yes | met |
| Cortex-M0+ AEAD 120 to 250 cycles per byte | 145.7 | met |
| The hash costs three times the AEAD per byte | 2.7 to 2.8 times | near |
| One round is 120 to 160 instructions | not measured | open |
| Cortex-M33 AEAD 60 to 110, hash 180 to 330 | 76.1 and 206.0 | met |
| Cortex-R5F AEAD 50 to 100 | 55.7 | met |
| C28x AEAD 150 to 350 | 595.3 | missed: the cause was not measured |
| Code 2 to 6 kB for encrypt and decrypt | 12.0 to 14.7 kB on Arm, 5.4 kB on the C28x (`-O2`) | missed on Arm |

1 kB is 1024 bytes. `-Os` saves 1.6 to 2.8 kB of AEAD code on Arm and costs 37 to 62 percent more encrypt cycles there. On the C28x it changes the time by 0.4 percent.

## Method and limits

- Each board runs all vectors, changes one tag bit per AEAD vector and checks that it is refused (1,089 of 1,089), then times one call at 16, 64 and 256 bytes and 1 kB. The Mac computes the expected checksum from the official vector files (`host/expected.py`).
- The two MSP images run from flash. The LP-AM243 and C28x images run from RAM, so flash wait states are not in their figures.
- Only the reference C was run, not the faster versions in the same repository.
- On the C28x the build with the mask and the one without give the same code size (5.4 kB) and the same cycle counts (`logs/size-f2800137-O2*.txt`, `logs/run-f2800137-O2-*1.txt`). The reason was not looked into.
- Not measured: energy, stack, and protection against power or fault attacks. One board of each type.

## Run it

```bash
cd ports/ascon
bash ./fetch.sh
bash build.sh host
bash build.sh mspm0g3507 O2
```

The Mac build prints `opened=1089 refused=1089`. Back the board up, flash `out-work/mspm0g3507-O2/ascon.out` the way [its guide](../../mspm0g3507/AGENTS.md) says, then:

```bash
mkdir -p out-work/my-logs
python3 host/run.py --serial <probe serial> --board mspm0g3507-O2 --out out-work/my-logs
python3 host/expected.py --check out-work/my-logs/run-*.txt
```

The last command prints `ok` and the log's name for each run.

For the two RAM boards nothing is written to flash. Build first, for example `bash build.sh f2800137 O2`. From the repository root:

```bash
RUN=$(python3 tools/frl/toolpath.py ccs_scripting); export FRL_PROBE=<probe serial>
mkdir -p ports/ascon/out-work/my-logs
python3 ports/ascon/host/run.py --serial $FRL_PROBE --board f2800137-O2 --out ports/ascon/out-work/my-logs \
  --load "$RUN $PWD/ports/stream-scope-f2800137/host/load.js $PWD/ports/ascon/out-work/f2800137-O2/ascon.out"
```

The LP-AM243 uses `am243x/tools/ram_run.js` in place of `load.js`.

## Versions and license

ascon-c at commit `446347f2` (CC0-1.0), fetched, not copied in. TI Arm Clang 5.1.1.LTS (LP-AM243: 4.0.4), TI C2000 compiler 25.11.1.LTS, MSPM0 SDK 2.11.00.07, MSPM33 SDK 1.04.00.00, MCU+ SDK 12.01.00.33, C2000Ware 26.02.00.00. Run 2026-12-19 on a Mac, macOS 26.5, Apple silicon (`machine=macos-26.5-arm64` in the rows). Files here are BSD-3-Clause. The board files come from `ports/sensor-fusion-bench/boards/`.

## Next step

Run `bash ./fetch.sh` and `bash build.sh host` to see `opened=1089 refused=1089` on your own computer, then pick your board in "Run it". If you port other C code to the C28x, read [the C28x answer on casts](../../c2000-launchpad/FAQ.md#portable-c-compiles-on-the-c28x-but-gives-wrong-answers-where-do-i-look-first) first.
