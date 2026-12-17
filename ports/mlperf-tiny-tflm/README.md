# MLPerf Tiny reference models on the LP-AM13E230's Cortex-M33 through TensorFlow Lite Micro

**Unofficial run with the benchmark's reference models; it is not an MLPerf Tiny submission, and the chip's own neural accelerator was not used.** The models run on the Cortex-M33 core through TensorFlow Lite Micro (TFLM), built once with TFLM's reference kernels and once with the CMSIS-NN kernels. Licence: Apache-2.0 (TFLM, CMSIS-NN, mlcommons/tiny).

Terms: [vocab](../../docs/vocab.md). AUC is area under the ROC curve (the AD quality score); MFCC are audio features; DWT is the Cortex-M cycle counter; NMI is the non-maskable interrupt; SRAM3 is the chip's third RAM block, an extra 32 kB behind the 96 kB data RAM; the arena is the memory block TFLM uses for tensors. All four int8 reference models run: keyword spotting (KWS, DS-CNN), anomaly detection (AD, autoencoder), image classification (IC, ResNet-8 on CIFAR-10) and visual wake words (VWW, MobileNet, 96 x 96). The visual-wake-words image is refused by `tools/preflight_image.py` (see Preflight below). On the board, every output tensor equals the output of the same TFLM sources on the Mac for 100 percent of the inputs sent in 3 runs per image. Keyword spotting with CMSIS-NN takes 51.7 ms per inference and scores 91.6 percent on all 4,890 test clips. Visual wake words takes 597.5 ms with the reference kernels, using 98.3 kB of arena that spans the data RAM and SRAM3, and scores 88.0, 88.0 and 83.7 percent on three 300-image subsets.

**Status: runs** (4 of 4 models). Checked 2026-12-05 on one LP-AM13E230, AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1 `-Os`, TFLM commit `4bb5a53`, CMSIS-NN commit `18bb0fd`, mlcommons/tiny commit `4addd0f`. 1 kB = 1,024 bytes.

**The runner's protocol.** This folder speaks its own framed protocol. The benchmark's device API on the same TFLM sources, proven against the unmodified MLCommons runner on a Mac build and linked for two more boards, is in [`ports/mlperf-tiny-ti/`](../mlperf-tiny-ti/README.md) (built and host-checked, not run on a board).

## How it works

The image holds one model. The Mac sends a framed int8 input tensor over the console UART (2 Mbaud, polled, 16-bit checksum); the board runs one `Invoke()` and returns the int8 output tensor and the cycles `Invoke()` took (DWT cycle counter, core at 200 MHz, measured 200.1 MHz against the host clock). Microseconds are cycles divided by 200. Flash caches are off. There is no microphone or camera; inputs come from the benchmark's own test data.

| File | What it does |
|---|---|
| `board/main.cc`, `board/mlperf.syscfg` | Start-up, UART protocol, model run (clock and UART setup follow `ports/grblhal/`) |
| `build.sh <kws\|ad\|ic\|vww> <ref\|cmsis> <model.tflite> [arena]` | Builds TFLM, the model and the image; `flash.sh <image.out>` flashes it with DSLite |
| `host/prep_kws_ic.py`, `host/prep_ad.py`, `host/prep_vww.py` | Build the test inputs and labels |
| `host/run_eval.py`, `host/run_ad.py`, `host/campaign.sh` | Send inputs, compare outputs, write `logs/results/*.json` |
| `host/host_tflm.cc`, `host/build_host_tflm.sh` | The same TFLM sources and reference kernels, built for the Mac, as the comparison |
| `host/runs3.sh`, `host/blob.py`, `host/dev.py` | Three runs on an image already flashed; the model-to-C blob; the serial protocol class |
| `logs/` | `results/` (one JSON per run and its cycle array), `run-*.log` (the three runs of each image), `size-*.txt` (linker sizes), `preflight-vww-ref.txt`, `vww-first-image-nmi.txt` |
| `RESULTS-ROWS.csv`, `EXPECTATION.txt` | Result rows, what was expected before measuring |

Test data: keyword spotting uses the 4,890 clips of the speech-commands v0.02 test set, with the features computed the way `kws/get_dataset.py` does (MFCC 49 x 10, run with TensorFlow on the Mac). Image classification uses the 10,000 CIFAR-10 test images. Anomaly detection uses the 248 ToyCar test files the benchmark scores (`ad01/y_labels.csv`) from the DCASE 2020 task 2 development set, 196 windows each, features from the benchmark's `common.py`; a file's score is the mean squared error between the float features and the dequantized output, and the AUC is over the files in each run. The source URLs are in the prep scripts and the benchmark's own scripts.

## Results

Three runs per image. KWS and IC send the same inputs each run; AD uses a different 60-file subset per run (11,760 windows each); VWW uses a different 300-image subset per run. Latency is the median over inputs, then over runs; the worst is the largest single inference in any run. Flash is the linker's FLASH use for the whole image (TFLM code plus model; the model alone is 52.7 kB KWS, 270.5 kB AD, 96.2 kB IC, 325.5 kB VWW); RAM is the interpreter's arena use (the arena set in the image was larger: KWS 22.5 kB, IC 54.0 kB, AD 4.0 kB, VWW 112 kB, because allocation failed when set only a few hundred bytes above the used figure).

| Model, kernels | Inputs per run | Bit-exact vs TFLM on the Mac | Quality (runs 1, 2, 3) | Target | Median / worst | Arena used | Flash |
|---|---|---|---|---|---|---|---|
| KWS, CMSIS-NN | 4,890 | 4,890 each run | 91.6, 91.6, 91.6 percent | 90 | 51.70 / 51.71 ms | 22.3 kB | 139.5 kB |
| KWS, reference | 1,000 | 1,000 each run | 91.0 percent each run | 90 | 238.85 / 238.85 ms | 22.2 kB | 104.7 kB |
| IC, CMSIS-NN | 1,000 | 1,000 each run | 87.3 percent each run | 85 | 218.49 / 218.49 ms | 53.7 kB | 183.0 kB |
| IC, reference | 300 | 300 each run | 88.7 percent each run | 85 | 671.78 / 671.78 ms | 53.1 kB | 148.2 kB |
| VWW, reference | 300 (different subset each run) | 300 each run | 88.0, 88.0, 83.7 percent | 80 | 597.47 / 597.47 ms | 98.3 kB | 377.6 kB |
| AD, CMSIS-NN | 11,760 windows | 11,760 each run | AUC 0.968, 0.854, 0.854 | 0.85 | 4.20 / 4.20 ms | 2.6 kB | 357.3 kB |
| AD, reference | 11,760 windows | 11,760 each run | AUC 0.968, 0.854, 0.854 | 0.85 | 13.11 / 13.11 ms | 2.3 kB | 322.5 kB |

- CMSIS-NN is 4.6 times faster than the reference kernels on KWS, 3.1 times on IC and 3.1 times on AD, for 34.8 kB more flash on each.
- Quality (accuracy, or AUC for AD) equals TFLM's on the Mac in every run. Target is the quality bar in the MLPerf Tiny rules (`third-party/mlperf-tiny/MLPerfTiny_Rules.adoc`): 90 percent KWS, 85 IC, 80 VWW, AUC 0.85 AD. AD runs 2 and 3 sit within 0.004 of the 0.85 target on 60 files; run 1 reaches 0.968 on its subset. The subset changes the AUC more than the kernels do, so read these as "meets the target, close" and not as a ranking.
- IC with reference kernels: run 1 was repeated once because the host script was stopped; the logs hold the repeat, identical to runs 2 and 3.
- The tensors differ from LiteRT (TensorFlow's current interpreter), not from TFLM. Against LiteRT's reference kernels the board output is identical for 4,871 of 4,890 KWS clips (largest difference 9 in an int8 output), 967 of 1,000 IC images (11) and, for AD, 18 to 23 of 11,760 windows per run (21). LiteRT's own three CPU kernel sets disagree with each other too, so "same model on the Mac" depends on which one runs. The cause (rounding in LiteRT's int8 kernels) was not traced. Accuracy matched LiteRT for KWS, IC and VWW. AD AUC matched in runs 1 and 2; in run 3 it was 0.8543 on the board against 0.8519 in LiteRT.
- Both kernel sets equal TFLM on the Mac for every input sent. A direct output comparison of the two images was not saved.

### Against other numbers

- LP-MSPM0G5187, same keyword-spotting model on its TinyEngine NPU at 80 MHz: 18.70 ms (`mspm0g5187/mlperf-tiny/README.md`), 2.8 times faster than the M33 with CMSIS-NN here. That model was TI-quantized and its accuracy was 91.0 percent on the same 4,890 clips; here the benchmark's own int8 model scores 91.6.
- Published MLPerf Tiny rows for Cortex-M4 and M33 boards: **not compared.** The results sheet on mlcommons.org is an external spreadsheet that the page does not reproduce, the MLPerf Tiny paper has no latency table, and the benchmark repository's text does not list reference-platform numbers. 

## Visual wake words (MobileNet, 96 x 96 x 3)

**Result.** The reference-kernel image runs. 3 runs of 300 images each (seeds 1 to 3, a different subset each time): 900 of 900 output tensors equal to TFLM built from the same sources on the Mac. Against LiteRT's reference kernels 899 of 900 are equal (one input differs by 1 in an int8 output; LiteRT's optimized kernel sets agree on only about half of the inputs, as for the other models). Accuracy on the benchmark's list of COCO images (squashed to 96 x 96 with bilinear resizing, not the benchmark's own preprocessing): 88.0, 88.0 and 83.7 percent against the 80 percent target; the Mac gives the same numbers on each subset. A figure of about 85 percent on the full 1,000-image list was measured on the Mac but not saved. Time per inference from the chip's cycle counter: 119.5 M cycles, 597.47 ms at 200 MHz, and the cycle count changes by 4 between the fastest and slowest of 900 inferences.

| Number | Value | How |
|---|---|---|
| Flash | 377.6 kB | linker map; the model is 325.5 kB; the image spans both 256 kB banks |
| Arena used | 98.3 kB of 112 kB | `arena_used_bytes()` on the board; the arena starts at 0x20004000 and runs through SRAM3 |
| SRAM3 after `DL_SYSCTL_setSRAM3BusMux(DL_SYSCTL_SRAM_SBUS)` | appears at 0x20018000 to 0x20020000, directly behind the 96 kB block | a write and read-back of two patterns over 8k words passes (the image reports it in its info reply); the pattern was also read over the debug probe |
| Time per inference | 597.47 ms (reference kernels) | DWT cycle counter around `Invoke()`, median over 900 inferences |

Compared with the expectation written before the run (`EXPECTATION-vww.txt`): SRAM3 at 0x20018000 as expected; arena 98.3 kB against 97.7 to 105.5 kB; flash 377.6 kB against about 429.7 kB (the linker drops unused kernel code); time 597 ms against 400 to 600 ms. The CMSIS-NN image for VWW was not built or run.

**Preflight.** `tools/preflight_image.py` refuses this image: its flash segment spans 0x00000000 to 0x0005e5c0, across the two 256 kB banks, and it counts SRAM3 twice (the code-bus and the data-bus view) so the linker map "describes 160 kB of RAM" (`logs/preflight-vww-ref.txt`). The image is correct for this chip, so the check does not fit it. Exact refusal lines: `REFUSE (c) segment load range 0x00000000-0x0005e5c0 is outside this chip's flash and SRAM` and `REFUSE (c) linker map describes 160 kB of RAM; this chip has 128 kB`. Back up the flash first (what to back up and how is in `am13e230/AGENTS.md`); the image was written with DSLite, with no mass erase, no factory reset and no write to the boot configuration.

**SRAM3 switch order matters.** The first VWW image moved SRAM3 to the data bus at the top of `main()`. The board then stopped answering on the console. Read over the debug probe: the core sat in the shared default handler with xPSR exception number 2 (NMI), stacked pc 0x00c1801c, and the test pattern was readable at 0x20018000. The SDK places a 64-byte `.TI.ramfunc` (`DL_FRI_setReadWaitStates`, `DL_FRI_setZeroReadWaitStates`) in SRAM3 on the code bus at 0x00c18000 and runs it from `Device_Init()`; once SRAM3 is on the data bus that address no longer holds code (`logs/vww-first-image-nmi.txt`). Fix: switch after `Device_Init()` and `SYSCFG_DL_init()`, with no code in SRAM3 afterwards. A second effect of the same setting: the switch survives a debugger reset (`reset halt`, `reset run`), so after a debugger reset the start-up copy of that function writes to 0x00c18000, faults and stops in the default handler. Flashing the image again with DSLite starts it correctly; `reset run` does not restart an image that moves SRAM3.

## Changes to upstream

- `third-party/tflite-micro`: added `kernels/softmax.cc` and `softmax_common.cc` from the pinned commit (missing from the vendored copy).
- `third-party/cmsis-nn`: added five sources from the pinned commit (softmax s8, s16, s8-s16 and common, and the depthwise s8 core).
- `third-party/mlperf-tiny`: added the three int8 models, the anomaly-detection `common.py`, `baseline.yaml` and licence, and the `ad01` and `vww01` label lists (same commit; see its README).
- No upstream source was edited. `build.sh` builds one linker file from the SDK's, with the two flash banks as one region and the arena in its own section.

## The line

**What existed.** TFLM and CMSIS-NN have no AM13 target, and the AM13E2x SDK 26.01.00.03 has no TFLM example for this board (checked 2026-12-05).

**What was done.** A small bare-metal layer on the AM13E2x DriverLib (clock, UART, cycle counter), a request-reply protocol, and a host harness comparing every output with a TFLM build on the Mac.

**What broke.**
1. The first AD image was not ready. The arena was a few hundred bytes above the interpreter's used figure, and allocation failed. Fix: a larger arena, and the used figure is what is reported.
2. A reply buffer in the first firmware was 48 B and would have overflowed on AD's 640 B output. Fix: send the tensor straight from the interpreter.
3. The linker's `.rodata` is limited to the first 256 kB bank. Fix: one flash region of 512 kB in the build's copy of the linker file.
4. The first VWW image stopped in the default handler: SRAM3 was moved to the data bus before the SDK's start-up ran a function placed in SRAM3 on the code bus. Fix: switch after `Device_Init()` and `SYSCFG_DL_init()`.
5. The VWW arena of 112 kB needs the linker file's data RAM split in two regions (`RAM_S` 16 kB for data, bss and stack; `RAM_A` 112 kB for the arena, which crosses from the 96 kB block into SRAM3): `BIG=1` in `build.sh` does it.

**Verdict.** Works for all four models, bit-exact to TFLM and meeting the quality targets on the inputs tried. VWW needs the SRAM3 switch and a flash image that spans both banks; the preflight tool refuses it (see above), so back up first and flash it with DSLite.

## Reproduce

Set up once: the AM13E2x SDK (26.01.00.03), TI Arm Clang (5.1.1) and SysConfig (1.28.0) are found by `tools/frl/toolpath.py` (override with `FRL_AM13_SDK`, `FRL_TICLANG`, `FRL_SYSCONFIG`; DSLite with `FRL_DSLITE`). To flash, set `FRL_CCXML=<your .ccxml>` or `FRL_PROBE=<your probe serial>`; the scripts that talk to the board over the console need `FRL_PORT=<its serial port>`. None has a default.

Third-party sources are in this repository, not fetched: TFLM at commit `4bb5a53` in `third-party/tflite-micro/`, CMSIS-NN at `18bb0fd` in `third-party/cmsis-nn/`, and the models, label lists and anomaly-detection feature code from mlcommons/tiny at `4addd0f` in `third-party/mlperf-tiny/` (each has a `SOURCE.md` and its licence). The test data itself (speech-commands, CIFAR-10, DCASE 2020 ToyCar, COCO images) is not in the repository; the prep scripts name the downloads.

```bash
bash ports/mlperf-tiny-tflm/host/build_host_tflm.sh <out>/host_tflm   # same sources on the Mac
ports/mlperf-tiny-tflm/build.sh kws cmsis third-party/mlperf-tiny/kws/trained_models/kws_ref_model.tflite 23040
FRL_PROBE=<probe serial> ports/mlperf-tiny-tflm/flash.sh out-mlperf/kws-cmsis/kws-cmsis.out
```
Back up the flash first (`am13e230/AGENTS.md`). Run the preflight tool before flashing. DSLite prints `Failed: Target is not halted` after `Program verification successful`; the flash is good.

Run a test on a flashed image (`W` is a work folder holding `venv/`, `models/<m>_int8.tflite`, `data/prep/<m>.npz`, `hostarena/host_tflm` from `build_host_tflm.sh`):

```bash
python3 ports/mlperf-tiny-tflm/host/prep_kws_ic.py <kws_tar> <cifar_tar> <tflite> <out>   # inputs; AD: prep_ad.py <zip> <tflite> <out>
SEED=1 FRL_PORT=<serial port> W=<work folder> bash ports/mlperf-tiny-tflm/host/runs3.sh kws cmsis 4890   # logs go to <work folder>/logs
```
It prints one `RESULT {...}` line per run and writes `<work folder>/logs/results/*.json`; the saved proof runs are in `ports/mlperf-tiny-tflm/logs/`. A good run shows `bit_exact_vs_tflm_mac` equal to `n`, `retries` 0 and the quality and `us_median` of the table (KWS CMSIS-NN: 4,890 of 4,890, `acc_board` 0.916, about 51,704 microseconds). `host/campaign.sh <model> <kernels> <n>` also flashes first.

Test inputs need a venv with `ai-edge-litert`, `numpy`, `scikit-learn`, `pyserial`, `librosa`, and TensorFlow for the KWS features.

## If it does not work

**The board stops answering on the console after a VWW image starts (core in the default handler, NMI).** SRAM3 was moved to the data bus before start-up code placed there had run. Switch after `Device_Init()` and `SYSCFG_DL_init()`; see "SRAM3 switch order matters".

**`reset run` does not restart a VWW image.** The SRAM3 setting survives a debugger reset. Flash the image again with DSLite.

**`REFUSE (c) segment load range ... is outside this chip's flash and SRAM` or `linker map describes 160 kB of RAM; this chip has 128 kB`.** The preflight check does not fit the VWW image (two flash banks, SRAM3 counted twice). Back up first, then flash with DSLite.

**An AD image fails to start, or `AllocateTensors()` fails.** The arena was a few hundred bytes above the used figure. Use the arena sizes in the Results text.

**`Failed: Target is not halted` after `Program verification successful`.** DSLite's normal ending here; the flash is good.
