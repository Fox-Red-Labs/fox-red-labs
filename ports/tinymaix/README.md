# TinyMaix MNIST on the LP-MSPM0L1306

Yes. TinyMaix's bundled int8 MNIST model runs on the LP-MSPM0L1306 (Cortex-M0+, 32 MHz, no floating-point unit, 4 kB of RAM) with the plain C backend: **600 of 600 test images got the same class as TinyMaix built for the Mac from the same source** (3 runs of 200 different images), at **986k CPU cycles (30.8 ms) per image**. It takes 11.7 kB of flash and 2.6 kB of RAM (1.6 kB of data plus a 1 kB stack reservation); the worst stack is 540 bytes. Accuracy on those 600 MNIST test images is 95.0 percent (570 of 600), the same on the board and the Mac. One condition: with upstream's default scratch-array sizes (`tm_port.h`) the program needs 7.7 kB of RAM and does not link; the scratch arrays had to be sized for this model (the model itself is unchanged).

Upstream: [sipeed/TinyMaix](https://github.com/sipeed/TinyMaix), Apache-2.0 (`third-party/tinymaix/LICENSE`), commit `0532eceb92097dc97fb39b1d01a41f6736eb51bb`, no file edited. Proof logs: `logs/l1306-run1.txt` to `run3.txt`; rebuild with `bash build.sh`.

```text
200/200 classes agree with TinyMaix on the Mac, 200/200 output vectors identical bit for bit; accuracy vs labels board 0.9600 (Mac 0.9600)
tm_run cycles median 986335 min 981126 max 990939 (30.82 ms at 32 MHz); round trip median 65.5 ms; stack peak 540 bytes
TINYMAIX CHECK: PASS          (run 1 of 3; logs/l1306-run1.txt, run2, run3)
```

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md). **TinyMaix** is Sipeed's C library for running small neural networks on microcontrollers; its **int8** model keeps weights and activations as 8-bit integers. **MNIST** is the 28x28 handwritten-digit set. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`venv/bin/python3 -m serial.tools.list_ports` lists it, after the venv step below) and `<serial>` is the probe's serial number.

Checked with, 2026-12-05 on macOS 26.5 (Apple silicon) with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, Python 3.13 with numpy 2.5.5 and pyserial 3.5. MNIST's public test set (`t10k-images-idx3-ubyte`, SHA-256 `0fa7898d509279e482958e8ce81c8e77db3f2f8254e26661ceb7762c4d494ce7`) is not kept in the repo; the build block below downloads it.

## What it does

The model is upstream's `tools/tmdl/mnist_valid_q.h`: 28x28x1 input, 4, 8 and 16 channel 3x3 convolutions, 2,408 bytes (2.4 kB). The board (`board/main.c`) loads it once with a static 1,464-byte buffer, then waits on UART0 (PA8 transmit, PA9 receive, 921,600 baud 8N1, the probe's serial port ending in 1, jumpers J16 and J17 on XDS as shipped; no wires). A request is `I` plus 784 pixel bytes; the image is received straight into the model's buffer and converted to int8 in place, as upstream documents for `TMPP_UINT2INT`. The reply is 45 bytes: the class, the CPU cycles of `tm_run()` (SysTick count) and the ten output floats as raw bit patterns. `S` returns the stack high-water mark. No malloc, no interrupts.

The reference is `out/host_ref`: the same TinyMaix sources, the same port header, built for the Mac with `-ffp-contract=off` so no fused multiply-add changes a float. The test script feeds it the same images and compares classes and output floats.

## Build and run

```bash
cd ports/tinymaix                              # inside the repository
bash build.sh                                  # out/tinymaix.out and out/host_ref, about 10 s
CFX=-DTM_DEFAULT_SCRATCH OUT=out-default bash build.sh     # upstream's scratch sizes: fails to link, kept for the numbers
python3 ../../tools/frl/frl.py backup --board mspm0l1306 --probe <serial>
python3 ../../tools/frl/frl.py flash --board mspm0l1306 --image out/tinymaix.out --probe <serial>
python3 -m venv venv && venv/bin/pip install numpy pyserial      # not the system Python
for f in t10k-images-idx3-ubyte t10k-labels-idx1-ubyte; do curl -fsSO https://storage.googleapis.com/cvdf-datasets/mnist/$f.gz && gunzip -f $f.gz; done   # a mirror of the MNIST test set
shasum -a 256 t10k-images-idx3-ubyte           # 0fa7898d509279e482958e8ce81c8e77db3f2f8254e26661ceb7762c4d494ce7
venv/bin/python3 host/tinymaix_test.py --port <port> --images t10k-images-idx3-ubyte --labels t10k-labels-idx1-ubyte --seed 1 --offset 0 --log out/run1
```

`--log` writes `out/run1.json`, so the shipped proof logs in `logs/` stay as they are. Runs 2 and 3 use `--seed 2 --offset 200` and `--seed 3 --offset 400`, so 600 different images are tested; each run shuffles its 200 with its seed. The script ends `TINYMAIX CHECK: PASS` when every class equals the Mac's.

## Results

All numbers are rows in `RESULTS-ROWS.csv` and `RESULTS-ROWS-NEW-IDS.csv`. Chip clock 32 MHz, one flash wait state. Sizes from the linker map (`logs/map-trimmed.txt`, `logs/size-trimmed.txt`).

| What | Number | Conditions | Level |
|---|---|---|---|
| Flash, whole image | 11.7 kB | `-Os`, includes DriverLib and start-up | measured |
| Flash, TinyMaix code | 4.5 kB | `tm_layers` 3.7 kB, `tm_model` 870 B | measured |
| Flash, model | 2.4 kB | upstream's file, unchanged bytes | measured |
| RAM, whole image | 2.6 kB | 1.6 kB data (model buffer 1.4 kB, scratch arrays 172 B, model state 24 B) and a 1 kB stack reservation | measured |
| RAM, upstream's default scratch sizes | does not fit | `.bss` 7.7 kB, 4.7 kB more than the 3 kB left after the stack; the scratch arrays alone are 6.3 kB | link error |
| Worst stack | 540 B | painted-stack check, same in 3 runs | measured |
| One inference | median 986.3k to 986.6k cycles (30.8 ms) over the 3 runs, range 974.6k to 991.2k | `tm_run()` only, soft float | measured |
| Classes equal to the Mac's | 600 of 600 | 3 runs; output vectors bit-identical in 599 of 600 | measured |
| Accuracy | 95.0 percent (570 of 600) | MNIST test images 0 to 599; Mac build identical | measured |

One output vector differed: image 521, one float 0.0 on the board and 0.00390625 (one step of the int8 output) on the Mac. The likely cause is the last bit of `expf` (the TI C library against the Mac's) crossing a rounding step in the requantisation; it was not isolated. The class was the same.

### Against published and measured numbers

The TinyMaix `benchmark.md` table lists MNIST time in ms for this model class. The Cortex-M0+ rows: STM32G030F6 (32 kB flash, 8 kB RAM, 64 MHz) 18 ms, about 1.15 million cycles; APM32F072CB (128 kB, 16 kB, 48 MHz) 17 ms, about 0.82 million; SAMD21G18 (256 kB, 32 kB, 48 MHz) 14 ms, about 0.67 million. The nearest to this chip's memory is the STM32G030F6 row. The board's 0.99 million cycles is 14 percent fewer cycles than that row's (above the SAMD21 and APM32 rows, below the STM32G030F6 row), and 30.8 ms against 18 ms because of the clock (32 MHz against 64 MHz). The table gives whole milliseconds, no compiler or optimisation level, and the conversion to cycles assumes no flash wait states, so the comparison is rough, about 10 percent at best.

On this board (`data/results/mspm0l1306.csv`, `ai_mnist_cycles`, BitNetMCU models, `-O3`, 10 of 10 digits right): 1k model 80.5k cycles, 12k model 412,861, small CNN 650,255, CNN64 2,649,196. TinyMaix's 986k cycles sit between the small CNN and CNN64. The models differ, so this is a size comparison, not a library ranking; accuracy was measured on 600 images here and on 10 there.

## Problems met

- **The model file is not aligned; the symptom on the board was not captured.** `const uint8_t mdl_data[]` has alignment 1, and TinyMaix reads 32-bit and float fields from it through struct pointers; a Cortex-M0+ takes a hard fault on an unaligned word. `build.sh` makes `gen/mnist_valid_q.h` from upstream's file with `__attribute__((aligned(8)))` added to that one declaration.
- **A port header on the include path lost to upstream's.** `tinymaix.h` includes `"tm_port.h"` with quotes, so the copy next to it wins over any `-I`. `build.sh` copies `tinymaix.h` (byte for byte) beside `board/tm_port.h` in `gen/tm_inc/` and leaves upstream's `include/` off the path.
- **The program does not link: `error: program will not fit into available memory ... run placement with alignment fails for section ".bss" size 0x1ed4` (`logs/link-default-scratch.txt`).** Upstream's `tm_port.h` defaults need 6.3 kB of RAM in scratch arrays (`TM_MAX_CSIZE` 1000 floats, `TM_MAX_KCSIZE` 3*3*256 bytes, `TM_MAX_KSIZE` 25 words). This model has at most 16 channels, a 3x3 kernel and 3*3*8 kernel-channels, so `board/tm_port.h` sets 16, 3*3 and 3*3*8 (172 bytes). Upstream's comments in `tm_port.h` describe these as per-model limits. The model and the layer code are not changed; a model with more channels needs larger values.
- **The example `main.c` uses `printf`, `clock()` and `sys/time.h`.** The port header turns the print and timing macros into no-ops on the board; the board code reads results from the output array and times with SysTick.

## If it does not work

- **`error: program will not fit into available memory ... section ".bss" size 0x1ed4` at link time.** Cause: our mistake in using upstream's defaults on a 4 kB chip; `.bss` is 7,892 bytes (7.7 kB) and SRAM is 4,096. Fix: build with `bash build.sh` (no `CFX`), which uses `board/tm_port.h` with scratch arrays sized for this model.
- **Nothing comes back on the serial port after flashing a model array of your own.** Suspected cause, not seen on the board: an array without alignment makes the Cortex-M0+ fault when TinyMaix reads a 32-bit field. Fix: keep `gen/mnist_valid_q.h`, which `build.sh` makes with `aligned(8)`.
- **The scratch arrays have the wrong size even though you edited `board/tm_port.h`.** Cause: `tinymaix.h` includes it with quotes, so the copy beside the header wins. Fix: use `build.sh`, which puts our header beside a copy of `tinymaix.h`.

## The line

No MSPM0 example was found in TinyMaix's repository; its README states the MNIST model runs on a 2 kB RAM chip, which refers to the smaller `mnist_arduino_q.h` model on an ATmega328; the `mnist_valid_q.h` model used here needs 1,464 bytes (1.4 kB) for its buffer plus the scratch arrays. What was done: the example's calls (`tm_load` with a static buffer, `tm_preprocess`, `tm_run`) behind a serial protocol. Problems: the items above. Verdict: runs, with a smaller port header than upstream's defaults. Upstream's `tm_port.h` is the place to change; no TinyMaix source file was edited.

## Limits

- One board, one Mac, one cable; 600 MNIST images, the first 600 of the public test set. The model is small and its 95 percent accuracy is what TinyMaix's own tools produced.
- The plain C backend and `TM_OPT0` only. The other backends (`TM_OPT1`, Arm SIMD) need a Cortex-M4 or larger, or more RAM, and were not tried.
- Cycles are for `tm_run()`; the in-place conversion of 784 bytes (`tm_preprocess`) is not counted. Start-up to ready was not measured.
- The Mac reference uses the Mac's `expf` and `exp`; bit-identity of floats is not guaranteed, only the class is the pass criterion.

## Files

`board/main.c`, `board/tm_port.h`, `board/l1306.syscfg`, `build.sh`, `host/tinymaix_test.py`, `host/ref_main.c`, `gen/mnist_valid_q.h` (aligned copy of upstream's model), `gen/tm_inc/`, `logs/`, `EXPECTATION.txt`, `RESULTS-ROWS.csv`, `RESULTS-ROWS-NEW-IDS.csv`. Upstream: `third-party/tinymaix/` is TinyMaix at commit `0532ece` (Apache-2.0, `src/`, `include/`, the two MNIST model files, the example and the benchmark table; 1,081 stars read 2026-12-05).

## Changes to upstream

None to TinyMaix's files. Our own: `board/tm_port.h` (replaces upstream's port header), and `gen/mnist_valid_q.h` (one attribute added to the model's array declaration).
