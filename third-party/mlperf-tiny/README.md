# MLPerf Tiny (upstream, vendored)

Files from <https://github.com/mlcommons/tiny> at commit `4addd0fa08d216e20637637874e084895f289da4` (2026-07-06), Apache-2.0 (`LICENSE.md`): the device API (`api/`, `main.cpp`), the rules (`MLPerfTiny_Rules.adoc`), the host runner (`runner/`, Python), and the keyword-spotting training scripts and reference models (`kws/`).

One change, marked in the file: `api/submitter_implemented.h` lets a port set `MAX_DB_INPUT_SIZE` (the upstream value, 27,648 bytes, does not fit the 32 kB of RAM on the LP-MSPM0G5187). Everything else is as upstream. Used by `mspm0g5187/mlperf-tiny/`.

Added 2026-12-05 for `ports/mlperf-tiny-tflm/`, unchanged copies fetched from the same commit `4addd0f`: the int8 models `benchmark/training/anomaly_detection/trained_models/ad01_int8.tflite`, `benchmark/training/image_classification/trained_models/pretrainedResnet_quant.tflite` and `benchmark/training/visual_wake_words/trained_models/vww_96_int8.tflite`; the anomaly-detection feature code `benchmark/training/anomaly_detection/common.py` and `baseline.yaml` (with that folder's `LICENSE`, Hitachi); and the list of files the benchmark scores for anomaly detection, `benchmark/evaluation/datasets/ad01/y_labels.csv`. The pin did not move.
