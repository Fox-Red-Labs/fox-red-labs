# MLPerf Tiny on the LP-MSPM33C321A and LP-MSPM0G5187: every host check, image and board run

Detail behind [README.md](README.md). Checked on 2026-12-14, on a Mac except where a table names the board run. Result not verified by MLCommons Association; no number is an MLPerf result. Terms: [vocab](../../docs/vocab.md) and the README. 1 kB = 1,024 bytes.

## Where the inputs came from

Only the keyword files are the benchmark's own. `host/make_datasets.py` built the other three sets against the benchmark's label lists.

| Model | Source | How close to the benchmark's files |
|---|---|---|
| Keyword spotting | The official 1,000 files (eembc/energyrunner commit `cf7c2f2`) | The same files |
| Image classification | The 200 listed images from the CIFAR-10 test batch | Not compared with an official copy |
| Anomaly detection | The 248 listed ToyCar recordings from the DCASE 2020 development set, through the benchmark's feature code | Not compared with an official copy |
| Visual wake words | The 1,000 listed COCO images, squashed to 96 by 96 with a bilinear resize | A stand-in: the benchmark resizes another way. The score checks the layer and the protocol, not the model |

CIFAR-10, COCO and the DCASE 2020 set carry their own terms. None of their files is in this folder.

## The NPU keyword model on the official clips

The TI-quantized model gets 897 of the official 1,000 clips right on the Mac, 3 short of the 90 percent bar. Two versions made with quantization-aware training get 888 and 881. A keyword set rebuilt with the benchmark's script shares 921 of its 1,000 files with the official one, and the 897 is the same on both (`logs/host-npu-models-kws01.txt`). The benchmark's own int8 model gets 901 on TFLM.

## Board run, LP-MSPM33C321A at 160 MHz (unverified)

| Model | Window | Median of 5 windows, runs 1, 2, 3 | Accuracy run |
|---|---|---|---|
| Keyword spotting | 200 inferences, 15.1 s | 13.282, 13.282, 13.282 inferences a second | 90.1 percent, the same in 3 runs |
| Image classification | 50 inferences, 16.3 s | 3.067, 3.067, 3.067 | 86.5 percent of 200 images, 1 run |
| Anomaly detection | 2,500 inferences, 13.8 s | 181.450, 181.449, 181.449 | 2 recordings, 392 lines; no score, since both are of one class |
| Visual wake words | 70 inferences, 16.5 s | 4.246, 4.246, 4.246 | 100 images, all with a person; 77 found, no score |

Every window is in `logs/board-m33-*-perf.txt`. The four times are inside the ranges written before the build (`EXPECTATION.txt`, part C).

## Firmware images

| Board | Model, kernels | Flash | RAM | Expected flash | Log |
|---|---|--:|--:|---|---|
| LP-MSPM33C321A | Keyword spotting, CMSIS-NN | 144.5 kB | 30.1 kB | 130 to 150 kB | `logs/size-m33-kws-cmsis.txt` |
| LP-MSPM33C321A | Keyword spotting, reference | 109.7 kB | 30.1 kB | none written | `logs/size-m33-kws-ref.txt` |
| LP-MSPM33C321A | Image classification, CMSIS-NN | 188.1 kB | 66.7 kB | 173 to 193 kB | `logs/size-m33-ic-cmsis.txt` |
| LP-MSPM33C321A | Anomaly detection, CMSIS-NN | 362.4 kB | 13.8 kB | 347 to 367 kB | `logs/size-m33-ad-cmsis.txt` |
| LP-MSPM33C321A | Visual wake words, CMSIS-NN | 417.4 kB | 172.7 kB | 400 to 425 kB | `logs/size-m33-vww-cmsis.txt` |
| LP-MSPM0G5187 | Keyword spotting, NPU | 66.0 kB | 23.2 kB | 66 to 68 kB | `logs/size-g5187-kws-npu-uart.txt` |
| LP-MSPM0G5187 | Keyword spotting, plain core, reference | 110.3 kB of 128 | 27.4 kB of 32 | 118 to 128 kB | `logs/size-g5187-kws-ref.txt` |
| LP-MSPM0G5187 | Keyword spotting, plain core, CMSIS-NN | does not fit: at least 10.1 kB over at `-Os`, 4.4 kB at `-Oz` | | 25 to 35 kB over | `logs/link-g5187-kws-cmsis.txt` |

RAM is data, zeroed data, stack and the arena as set, plus a 2 kB heap on the LP-MSPM33C321A. The arena sizes are the ones that worked on the LP-AM13E230, another Cortex-M33; all four CMSIS-NN images allocated their tensors on the LP-MSPM33C321A.

No image places a byte in a boot configuration area (`logs/boot-area-m33.txt`, `logs/size-g5187-*.txt`). `tools/preflight_image.py` reports no finding for the five LP-MSPM33C321A images; two of its checks were skipped because that board has no recorded debug-pin or power-register data (`logs/preflight-m33-*.txt`).

## Against `EXPECTATION.txt` (written before the first build)

| Expectation | Result |
|---|---|
| Four scores: 90.0 to 91.0, 84 to 90 and 83 to 88 percent, AUC 0.85 to 0.88 | Held: 90.1, 86.5, 85.0 and 0.862 |
| Both runner modes finish for all four models | Held |
| Every result line equals a second program's | Held with fused multiply-add off. With it on, 47 of 48,608 anomaly-detection lines differ by 0.001 |
| Flash, LP-MSPM33C321A and the NPU image | Held, all five |
| Flash, LP-MSPM0G5187 plain core | Missed: 110.3 kB, below the range. The CMSIS-NN image is over by less than expected |
| RAM, LP-MSPM0G5187 | Missed: 27.4 kB against 26 to 27, and 23.2 kB against about 26 |
| RAM, LP-MSPM33C321A: parts that add up to 26.8, 60.7, 9.1 and 129.3 kB | Missed: 30.1, 66.7, 13.8 and 172.7 kB. The image reserves the arena at its set size, holds the input twice and adds a 2 kB heap |

## Fused multiply-add

A fused multiply-add changes the last digit of the anomaly-detection error sum: 47 of 48,608 lines on the Mac (`logs/host-bitexact-ad.txt`). `src/th_tflm.cc` turns it off for the whole file. In the LP-MSPM33C321A image the same loop is separate multiply, subtract and add instructions (`logs/m33-ad-error-sum.txt`).

## Repeated inferences

`th_infer()` writes the input into the tensor before every inference, because TFLM may reuse that memory for later layers. The copy is inside the timed loop, so it can only make a reported time longer. The layer tests check that the first and the last of eleven inferences on one input print the same result (`tests/test_layer.py`).
