<!-- experiment
id: E376
board: AUDIO-AM275-EVM
date: 2026-12-20
status: line found
reached: board
line: Of the three AASRC and McASP defects in the SDK 12.01 release notes, McASP interrupt mode (EXT_SITMPUSW-224) shows on the chip: it hangs on R5F0-0 and on C7x0 in 3 of 3 runs each while DMA mode passes 3 of 3. Two C7x cores on two McASP instances (-249) passed 3 of 3, and the AASRC output did not shift under the C7x load (-326), in internal loopback. The AASRC output measures 41 to 52 dB SNR against a 62 dB input sine, with the first output 88 to 149 frames into the buffer.
stop: none
page: none
-->
# Do the AM2754 SDK 12.01 AASRC and McASP known defects show on the chip?

Terms: [vocab](../vocab.md) (McASP, AASRC, DMA, SNR). Code and images: `am275-evm/aasrc-mcasp-truth/`.

## Question

The SDK 12.01.00.28 release notes list three open defects in the audio path of the AM275x. Do they show on an AUDIO-AM275-EVM in internal loopback, with no codec and no cable, and how clean is the AASRC output for the three channel types the SDK example sets up?

## What is public

From the MCU+ SDK 12.01.00.28 release notes (`release_notes_12_01_00`), Known Issues:

| ID | Headline |
|---|---|
| EXT_SITMPUSW-326 | AASRC channel data gets shifted when C7x workload is high and multiple McASP instances are used |
| EXT_SITMPUSW-249 | 2 C7x cores in AM275 cannot run 2 different McASP instances |
| EXT_SITMPUSW-224 | McASP not working in interrupt mode |

The SDK examples used: `mcasp_loopback` (DMA and, with `transferMode = INTERRUPT`, interrupt mode) and `aasrc_sinewave_conversion`. Our changes to them are in `overlay-mcasp/` and `overlay-aasrc/`.

## Expectation (before any run)

| Case | Expected |
|---|---|
| A1 McASP DMA, R5F0-0 | `FRL CHECK mcasp loopback_bytes_match ok`, `FRL END ... PASS` in under 10 s. This is the SDK's shipping path. |
| A2 McASP DMA, C7x0 | same as A1 |
| B1 McASP interrupt mode, R5F0-0 (-224) | the release notes say it does not work: expect no `FRL END` (a hang in the wait loop) or a mismatch. If it passes, the note is stale for this part. |
| B2 McASP interrupt mode, C7x0 (-224) | as B1 |
| C two C7x, two McASP instances (-249) | the notes say one of them fails: expect one `PASS` and one hang or mismatch. |
| C0 control: C7x1 alone | passes |
| D0 AASRC baseline, R5F0-0 | `FRL END ... PASS`; the log shows the clock-zone lines |
| D1 AASRC under load (-326) | the AASRC finishes; the defect predicts shifted channel data in the output buffers compared with D0 |
| E AASRC on C7x0 | `FRL END ... PASS` |

AASRC numbers: SNR of the mono output 90 to 120 dB, capped by the input sine's own SNR; first output frame over 1 percent within 64 output frames of the start.

Verdict rule: a defect is reproduced when its case fails or hangs in 3 of 3 runs while its control passes in 3 of 3, and not seen when it passes 3 of 3. For -326: reproduced when, for any channel, the first frame over 1 percent, the frequency or the gaps differ between D0 and D1 beyond the spread of the three D0 runs, or channels swap in the group buffer.

## What happened (2026-12-21)

Each run was a clean start (`am275-evm/tools/clean_cycle.sh`), then a load and run from RAM. Nothing was written to flash. Every case ran 3 times; the board needed no recovery in the 27 runs.

| Case | Result | Log line that decided it |
|---|---|---|
| A1 McASP DMA, R5F0-0 | 3 of 3 pass | `FRL END core=r5f0 prog=mcasp fails=0 PASS` |
| A2 McASP DMA, C7x0 | 3 of 3 pass | `FRL END core=c7x0 prog=mcasp fails=0 PASS` |
| B1 interrupt mode, R5F0-0 | 3 of 3 hang | log stops at `DBG [MCASP] Loopback example started. Testing 2560 bytes ...`, no END in 60 s |
| B2 interrupt mode, C7x0 | 3 of 3 hang | same line, no END in 60 s |
| C C7x0 on McASP1 and C7x1 on McASP2 together | 3 of 3, both cores pass | both logs end `FRL CHECK ... loopback_bytes_match ok`, `fails=0 PASS` |
| C0 C7x1 alone on McASP2 | 3 of 3 pass | `FRL END ... PASS` |
| D0 AASRC, R5F0-0 alone | 3 of 3 pass | `FRL END core=r5f0 prog=aasrc fails=0 PASS` |
| D1 AASRC on R5F0-0, McASP1 on C7x0, busy loop on C7x1 | AASRC 3 of 3 pass; C7x0's McASP passed 1 of 3 and hung in 2 | R5F: `fails=0 PASS`; C7x0 in runs 2 and 3: stops at `Testing 2560 bytes ...` |
| E AASRC, C7x0 | 3 of 3 pass | `FRL END core=c7x0 prog=aasrc fails=0 PASS` |

Logs: `am275-evm/logs/aasrc-mcasp-<case>-<n>.txt`.

Verdicts:

- **EXT_SITMPUSW-224, McASP interrupt mode: reproduced** on R5F0-0 and on C7x0. Interrupt mode hangs after the start line in 6 of 6 runs; DMA mode on the same cores passes 6 of 6.
- **EXT_SITMPUSW-249, two C7x on two McASP: not seen.** McASP1 on C7x0 and McASP2 on C7x1, loaded and started together, both pass in 3 of 3 runs. The C7x1 image prints `core=c7x0` in its lines (the core name is compiled in the same for both C7x builds); its log was read from C7x1's own RAM log at 0x723A0000, so the result is C7x1's.
- **EXT_SITMPUSW-326, AASRC shift under C7x load: not seen.** In every channel of every D1 run, the first frame over 1 percent, the frequency and the absence of gaps equal D0. The five group channels are identical to each other in every run, so no swap. The busy loop on C7x1 is a scalar loop that touches little memory, so this does not clear the defect for a memory-heavy C7x load.
- **New, no verdict:** in D1, the McASP1 loopback on C7x0 hung in 2 of 3 runs. The same image passes alone (A2, 3 of 3) and next to C7x1 on McASP2 (C, 3 of 3). Whether the R5F's AASRC example and the C7x0 McASP example share a resource (a DMA channel, an interrupt, McASP1 itself) was not checked.

### AASRC output

The output buffers were read from the halted R5F after each D run (`am275-evm/tools/mem_dump.js`) and measured with `am275-evm/aasrc-mcasp-truth/snr.py`, which fits a sine to the written part of the buffer. Each buffer was matched to a clock zone by its frequency: mono 192.1 to 96.0 kHz, stereo 192.1 to 208.3 kHz, group of 5 192.1 to 96.0 kHz.

| Channel type | Frames in the analysis window | SNR, D0 runs 1 to 3 | SNR, D1 runs 1 to 3 | First frame over 1 percent |
|---|---:|---|---|---:|
| Input sine (mono buffer) | 959 | 62.4, 62.4, 62.4 | 62.4, 62.4, 62.4 | 1 |
| Mono | 448 | 46.3, 40.7, 40.7 | 40.7, 40.7, 40.7 | 88 to 89 |
| Stereo, each channel | 1,046 | 50.6, 50.6, 50.7 | 50.7, 50.6, 52.2 | 149 |
| Group of 5, each channel | 447 | 46.1, 46.1, 46.1 | 46.1, 46.1, 46.1 | 89 |

SNR in dB. Per-run lines: `am275-evm/logs/aasrc-mcasp-D0-1-snr.txt` to `aasrc-mcasp-D1-3-snr.txt`.

Against the expectation:

- SNR is 41 to 52 dB, far below the expected 90 to 120 dB. The input sine itself is only 62 dB clean, so the input caps the result, and the output loses another 10 to 22 dB. With 447 to 1,046 frames per window, a single-tone fit cannot tell the converter's own noise from its rate tracking settling during the window. This is a measure of the SDK example's buffers, not of the AASRC's data-sheet performance.
- The first output over 1 percent comes 88 to 89 frames into the 96 kHz buffers (about 0.92 ms) and 149 frames into the 208.3 kHz buffer (0.72 ms), more than the expected 64 frames.
- Only part of each output buffer is written: 600 of 1,024 mono frames and 1,259 of 2,048 stereo frames are clean, then a step where the conversion stops and zeros after it.
- The dumped words are 24-bit samples, right-justified in a 32-bit word; the input buffer is not sign-extended. `snr.py` reads them that way and stops the window at the step.

## If you see this

- McASP loopback stops after `Testing 2560 bytes ...` and never ends: check `transferMode`. Interrupt mode hangs on this SDK (EXT_SITMPUSW-224); use DMA mode, which passes on R5F0-0 and C7x0.
- `snr.py` gives about 12 dB on an AASRC buffer: an old copy that reads the samples as left-justified and includes the unwritten tail. Use the version dated 2026-12-21.
- C7x0's McASP hangs only while the R5F runs the AASRC example: seen in 2 of 3 runs here, cause not known. Run them apart until it is.
