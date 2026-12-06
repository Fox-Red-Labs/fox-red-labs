# emlearn on the LP-MSPM0L1306: a random forest and a small neural network from scikit-learn

Yes. emlearn 0.23.2 turns two scikit-learn models into C that runs on the LP-MSPM0L1306 (Cortex-M0+, 32 MHz, no floating-point unit, 4 kB of RAM). A random forest of 10 trees and a 64-24-10 neural network (MLP), both trained on scikit-learn's 8x8 digits, were sent all 450 held-out test images over the serial port in each of 3 runs: **every class from the board matched scikit-learn's, 900 of 900 per run** (the forest's thresholds were moved up by 0.001 first, which changes none of its answers on whole-number images: see "Problems met") (and matched emlearn's own build of the same C code on the Mac). The forest takes 6.04k CPU cycles per answer (0.19 ms), the MLP 381k cycles (11.9 ms); the whole image is 37.5 kB of 64 kB flash and 1.8 kB of RAM, the worst stack 276 bytes. No emlearn C file was changed; the Python converter has problems that the "Problems met" section lists, one of which changes the model slightly.

Upstream: [emlearn/emlearn](https://github.com/emlearn/emlearn) 0.23.2, MIT licence (`third-party/emlearn/LICENSE.md`). The upstream commit was not recorded when the headers were copied; the unedited files in `third-party/emlearn/` are the pin. Proof logs: `logs/l1306-run1.txt` to `run3.txt`, with `.json` beside each; rebuild with `bash build.sh`.

```text
forest: 450/450 agree with scikit-learn, 450/450 with emlearn on the Mac; accuracy board 0.9400 (scikit-learn 0.9400); cycles median 6038 min 4738 max 7762 (0.189 ms at 32 MHz)
mlp:    450/450 agree with scikit-learn, 450/450 with emlearn on the Mac; accuracy board 0.9822 (scikit-learn 0.9822); cycles median 380869 min 323776 max 410351 (11.902 ms at 32 MHz)
stack peak 276 bytes
EMLEARN CHECK: PASS          (run 1 of 3; logs/l1306-run1.txt, run2, run3)
```

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md). **emlearn** is a Python tool and a set of C headers that turn scikit-learn models into C for small chips. A **random forest** is a set of decision trees that vote. An **MLP** is a small fully connected neural network. **Soft float** means the chip has no floating-point hardware, so each float add or multiply is a library call of tens of cycles. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 on macOS 26.5 (Apple silicon) with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, Python 3.13 with scikit-learn 1.9.1, emlearn 0.23.2, numpy 2.5.5 and pyserial 3.5 (`logs/venv-versions.txt`).

## What it does

`host/train.py` loads scikit-learn's digits set (1,797 images of 8x8 pixels, 64 features of 0 to 16), splits it 75/25 (seed 42, stratified: 1,347 to train, 450 to test), trains a `RandomForestClassifier` (10 trees, no depth limit, 3,182 nodes) and an `MLPClassifier` (one hidden layer of 24 units, ReLU, 1.81k parameters, inputs divided by 16), converts both with `emlearn.convert` and writes `gen/rf_model.h` (inline if-else code) and `gen/mlp_model.h` (weights as `static const` arrays plus a call into emlearn's `eml_net.h` runtime). `host/testset.npz` holds the 450 test vectors, the true labels, scikit-learn's predictions and emlearn's own Mac predictions.

The board (`board/main.c`, 83 lines) listens on UART0 (PA8 transmit, PA9 receive, 921,600 baud 8N1, the probe's serial port ending in 1, jumpers J16 and J17 on XDS as shipped; no wires). A request is `R` or `M` plus 64 bytes (forest or MLP); the reply is 5 bytes: the class, then the CPU cycles of the predict call as a 32-bit number. `S` returns the stack high-water mark. No malloc, no interrupts. The cycle counts come from the SysTick counter around the call; the conversion of the 64 bytes to floats happens before and is not counted.

## Build and run

```bash
cd ports/emlearn
python3 -m venv venv && venv/bin/pip install scikit-learn emlearn pyserial setuptools     # not the system Python
venv/bin/python3 host/train.py                       # writes gen/*.h, host/testset.npz (kept in the repo, so this is optional)
bash build.sh                                        # out/emlearn.out, about 8 s; no Python needed
python3 tools/frl/frl.py backup --board mspm0l1306 --probe <serial>
python3 tools/frl/frl.py flash --board mspm0l1306 --image ports/emlearn/out/emlearn.out --probe <serial>
venv/bin/python3 host/emlearn_test.py --port <port> --seed 1 --log logs/l1306-run1
```

`frl.py flash` resets the board, so the program is running when the test starts. The test script holds the serial port open for the whole run, sends the 450 vectors to the forest and then to the MLP in a shuffled order (seed 1, 2 or 3), and ends `EMLEARN CHECK: PASS` only when every class equals both scikit-learn's and emlearn's Mac result. `CFX=-DNO_MLP OUT=out-rf-only bash build.sh` (or `-DNO_RF`) builds one model for the size split.

## Results

All numbers are rows in `RESULTS-ROWS.csv` and `RESULTS-ROWS-NEW-IDS.csv`. Chip clock 32 MHz, one wait state on flash. Sizes come from the linker map and `tiarmsize` (`logs/size-*.txt`).

| What | Number | Conditions | Level |
|---|---|---|---|
| Flash, both models | 37.5 kB | `-Os`, includes DriverLib, start-up, soft-float library | measured |
| Flash, forest alone | 26.7 kB | build with `-DNO_MLP`; 25.8 kB above the empty application (928 B) | measured |
| Flash, MLP alone | 12.1 kB | build with `-DNO_RF`; 11.2 kB above the empty application; 7.1 kB of that are the 1.81k float weights | measured |
| RAM, whole image | 1.8 kB | 856 B static data (two 64-float work buffers 512 B, feature array 256 B, receive buffer 64 B, net struct) and a 1 kB stack reservation | measured |
| Worst stack | 276 B | painted-stack check (0xA5), same in 3 runs | measured |
| Forest, one answer | median 6.04k cycles (0.19 ms), 4,738 to 7,762 | 10 trees, float features, soft float; 450 vectors | measured |
| MLP, one answer | median 381k cycles (11.9 ms), 323,776 to 410,351 | 1,776 multiply-adds plus 10 `expf`; 450 vectors | measured |
| Accuracy on the 450 held-out digits | forest 94.00 percent, MLP 98.22 percent | the board's classes against the true labels; equal to scikit-learn's | measured |
| Round trip at the Mac | median 30.0 ms | pyserial through the probe's USB bridge | measured |

The three runs differ only in the order of the vectors, and the model and the test set are the same, so the cycle statistics came out identical to the cycle: the number depends on the vector, not on the order or the run.

Not measured: start-up to ready (the program has no start-up work apart from SysConfig's clock and UART set-up), energy, other optimisation levels, and emlearn's int16 feature mode (see below). emlearn's documentation has no number for a Cortex-M0 class chip to compare with; `docs/made_with.md` mentions nRF52840 and RP2040 projects without timings.

## Problems met

- **`pip install emlearn` imports `distutils`, which Python 3.13 no longer ships.** `import emlearn` fails with `No module named 'distutils'`. Installing `setuptools` into the same venv supplies it.
- **After `import emlearn`, harmless float underflow raises an error in numpy.** The MLP's training step and a matrix product stopped with `FloatingPointError: underflow encountered`. `host/train.py` calls `np.seterr(all="ignore")` after the import.
- **emlearn's "inline" generator for neural networks fails** in 0.23.2: `ValueError: invalid literal for int() with base 10: 'EmlNetActivationRelu'` (the activation name is written through an integer formatter). The MLP is converted with `method="loadable"` instead: the weights are `static const` arrays in flash and the network runs through `eml_net.h`; nothing else changes. The forest uses `inline`.
- **The forest's C code disagreed with scikit-learn until the thresholds were adjusted.** scikit-learn sends an input left when `x <= threshold` (its tree code compares the float32 feature with the float64 threshold). emlearn 0.23.2 writes every split as `x < threshold` (`trees.py`, function `generate_c_inlined`; the loadable runtime `eml_trees.h` also uses `value < point`), and upstream master (commit 310a14c, 2026-11-10, checked again 2026-12-05) is identical. With the default `int16_t` features it also truncates the threshold toward zero (`cgen.constant` writes `int(val)`). The forest has 1,586 splits: 549 at a whole number and 1,037 at a half (x.5). Against the unshifted trained forest, measured on the Mac with emlearn's own C build (`logs/second-look-1-2-3.txt`): the int16 build disagreed with scikit-learn on 62 of the 450 test images and 171 of all 1,797 (86.2 percent agreement on the test set); both threshold kinds break it, because 6.5 becomes `x < 6` and sends x = 6 the wrong way (1,917 wrong decisions at half thresholds, 49 at whole ones). The `float` build keeps the value but still writes `<`, so only an input exactly equal to a whole-number threshold goes wrong: 8 of 450 test images, and 8 of 1,797 in all. `host/train.py` moves every split threshold up by 0.001 and uses float features. For a whole-number input and a threshold k or k.5, `x <= t` and `x < t + 0.001` are the same test: checked for all 31 distinct thresholds of this forest against x = 0 to 16 in float32 (no failure; `logs/second-look-3.txt`). The shifted forest classifies all 1,797 images exactly as the unshifted one does, and all 17,970 per-tree leaf decisions (10 trees) are identical, so the board's 900 of 900 agreement with `pred_rf` is also agreement with the unshifted trained model (`logs/second-look-1-2-3.txt`; the Mac build of the shifted forest agrees with the unshifted forest on 1,797 of 1,797, `logs/second-look-5.txt`). The 0.001 shift is only valid for whole-number features and thresholds that are midpoints of whole numbers; for other data it could cross a data value.
- **A correct integer conversion exists.** Replacing each threshold t by floor(t) + 1 and letting emlearn write `x < k` with int16 features gives the same class as the unshifted scikit-learn forest on all 1,797 images, in both the inline and the loadable form (`logs/second-look-5.txt`; the new thresholds run 1 to 16). It was not built for the board or timed.
- **No upstream option or fix.** emlearn's latest release is 0.23.2 (PyPI), and `trees.py` on the repository's main branch is the same file. The closest open issue is "Conversion should error/warn on models with bad data range" (#118); no issue names the `<` against `<=` rule or the int16 truncation (`logs/second-look-4.txt`).
- **emlearn writes weights with 6 decimals** (`-0.218421f`). That did not matter here: all 450 MLP answers equal scikit-learn's float64 answers.
- **The generated MLP header includes `<eml_net.h>`**, so the build needs `third-party/emlearn/emlearn` on the include path; `build.sh` adds it.

## The line

No MSPM0 example was found in emlearn (its `platform_examples/` covers other chips). What existed: the C headers, and a Python converter with a documented C-compiler test path. What was done: train on the Mac, generate C, write an 83-line SysConfig-based application and a host script. Problems: the items above, none in the C headers. Verdict: the C side is portable and small; the Python side has rough edges on Python 3.13 and in the tree-threshold rounding. A reader who uses emlearn's default int16 settings and checks only accuracy would not notice the forest's disagreement with scikit-learn (13.8 percent of the test images here).

## Limits

- One board, one Mac, one cable; 450 test vectors (scikit-learn's digits set is small and easy: 8x8 images).
- The 100 percent agreement was checked for this trained forest on all 1,797 images (Mac, emlearn's own C build) and on the 450 test images (board). Another forest or data set can disagree when an input lands exactly on a threshold, unless the thresholds are adjusted as above for whole-number features.
- Float features were used for the forest. emlearn's int16 mode would be smaller and faster on a chip without an FPU. It works with thresholds changed to floor(t) + 1 (Mac check above) but was not built or measured on the board.
- The MLP's agreement was checked against scikit-learn's own `predict` (float64); a vector whose two best classes are nearly tied could disagree after float32 rounding. None of 450 did.
- The cycle counts include a few cycles of the SysTick read; the link runs at 921,600 baud through the probe's USB bridge.

## Files

`host/train.py`, `host/emlearn_test.py`, `host/testset.npz`, `board/main.c`, `board/l1306.syscfg`, `build.sh`, `gen/rf_model.h`, `gen/mlp_model.h`, `gen/train-info.json`, `logs/` (three runs, size builds, versions, `second-look-*.txt` Mac checks of the forest), `host/second_look_1_2_3.py` and `host/second_look_5.py` (those checks; they need the venv above), `EXPECTATION.txt`, `RESULTS-ROWS.csv`, `RESULTS-ROWS-NEW-IDS.csv`, `PORT-ENTRY.json`. Upstream: `third-party/emlearn/` is emlearn 0.23.2 (commit `310a14c`, MIT licence, C headers and licence only; 778 stars read 2026-12-05).

## Changes to upstream

None to emlearn's C headers. Only generated files (`gen/*.h`) are ours, made by the unmodified Python converter from our trained models; the one change to the trained forest (thresholds + 0.001, which leaves every whole-number answer unchanged) is in `host/train.py`.
