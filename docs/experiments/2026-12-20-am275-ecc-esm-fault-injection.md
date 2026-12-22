<!-- experiment
id: E378
board: AUDIO-AM275-EVM
date: 2026-12-20
status: works
reached: board
line: On the AM2754, an ECC error injected into the MCAN1 message RAM reaches the ESM handler on R5F0-0 about 2.1 us after the memory access, and 136 us after the inject call; the C7x256V1 aggregator error arrives 14.6 us after its inject call. All three SDK use cases recover and pass 5 of 5 times in each of 3 runs, and the SDK's TCM and R5F cache ECC examples pass 3 of 3. None of the aggregators these examples use failed.
stop: none
page: none
-->
# How long does the AM2754 take from an injected ECC error to the ESM handler?

Terms: [vocab](../vocab.md) (ECC, ESM, SDL, aggregator, TCM). Code and images: `am275-evm/ecc-esm-fault-injection/`.

## Question

The SDK's safety library (SDL) can inject single- and double-bit ECC errors and report them through the error signaling module (ESM). How long does it take from the injection, and from the memory access that finds the error, to the ESM callback on R5F0-0? Does every use case recover so the next one passes? Which ECC aggregators work on this chip?

## What is public

- MCU+ SDK 12.01.00.28 examples `sdl/ecc` (MCAN1 message RAM single and double bit, C7x256V1 aggregator single bit), `sdl/ecc_tcm` and `sdl/ecc_r5f_cache`.
- The release notes list two open SDL issues: EXT_EP-12276 (firewall related aggregator failures) and EXT_EP-12282 (some aggregators failing on AM275x).
- AM275x TRM, ECC aggregator chapter.

Times use the R5F cycle counter read directly. The SDK's CycleCounterP is listed as inaccurate on R5F0-0 (EXT_SITMPUSW-261). R5F0-0 runs at 1 GHz (measured in earlier runs of this lab), so 1 cycle = 1 ns.

## Expectation (before any run, low confidence)

- The three AM275x use cases in the SDK example (MCAN1 1-bit, C7x256V1 1-bit, MCAN1 2-bit) are what the SDK ships, so expect them to pass. The failing aggregators named in EP-12282 are ones the example does not exercise, so expect no failure unless the example's aggregator is among them.
- Handler latency from the memory access: 1k to 20k cycles (1 to 20 us). From the inject call: 5k to 100k cycles.
- 5 of 5 repetitions pass (the callback clears the pending status and acknowledges).
- Spread within a use case: under 20 percent after the first repetition; the first can be longer (cold caches).
- TCM and cache examples: pass.

## What happened (2026-12-21)

Three runs of each image, each from a clean start and loaded to RAM. In each `ecc-inject` run the three use cases ran 5 times. No run reset the SoC, and the debug port answered after every run.

Cycles to the ESM callback, 15 repetitions per use case (3 runs x 5):

| Use case | From the inject call: min / median / max | From the memory access: min / median / max |
|---|---|---|
| MCAN1, single bit | 135,797 / 136,005 / 137,207 | 2,010 / 2,089 / 2,643 |
| MCAN1, double bit | 135,988 / 136,234 / 136,342 | 2,009 / 2,058 / 2,123 |
| C7x256V1, single bit | 14,564 / 14,634 / 15,336 | same (no separate access) |

- Every repetition called the handler, decoded the ECC information (`DBG ECC Error Call back function called : eccMemType 47, errorSrc 0x1 ...`) and was followed by a passing repetition: 5 of 5 `repeat_pass ok` in each run, and `FRL END core=r5f0 prog=ecc fails=0 PASS` in 3 of 3.
- `ecc_tcm`: B0TCM0 double- and single-bit injection, both ESM interrupts arrive, `All tests have passed.` in 3 of 3.
- `ecc_r5f_cache`: tag, data and dirty RAMs of the instruction and data caches, single- and double-bit, `All tests have passed.` in 3 of 3.

Rows: `am275-evm/ecc-esm-fault-injection/RESULTS-ROWS.csv`. Logs: `am275-evm/logs/ecc-inject-1.txt` to `-3.txt`, `ecc-tcm-1.txt` to `-3.txt`, `ecc-cache-1.txt` to `-3.txt`.

Against the expectation:

- From the memory access, about 2.1 us for MCAN1: inside the expected 1 to 20 us.
- From the inject call, 136 us for MCAN1, above the expected 5 to 100 us. Most of it is the SDL's set-up of the injection before the access. The C7x256V1 case, with no separate access, takes 14.6 us.
- The first repetition of the MCAN1 single-bit case is slower, 2.60k to 2.64k cycles against 2.01k to 2.12k after it. Every other spread is under 6 percent.
- None of the aggregators these three examples use failed, so EXT_EP-12276 and EXT_EP-12282 did not show here. These examples do not cover the aggregators those issues name, so this does not clear them.

## If you see this

- Your safety budget needs the time from a memory error to your handler: plan on about 2 us on R5F0-0 for an MCAN1 message RAM error. The 136 us from the SDL inject call is test set-up, not detection time.
- An ECC test run ends with no log and the debug port stops answering: an ESM high-priority error can reset the SoC. Bring the board back with `am275-evm/tools/clean_cycle.sh`. Not seen in these runs.
