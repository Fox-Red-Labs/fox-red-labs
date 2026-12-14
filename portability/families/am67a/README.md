# Porting code to the AM67A family (BeagleY-AI): the AM62L's portable app, atomics shim, moonlight build and containers move as they are, and accelerators and the video codec get one seam

The AM67A has the same Cortex-A53 cores as the AM62L, so four things from the AM62L moved with no edits: the portable app's Linux glue, the LSE atomics trap library, the moonlight-embedded build and the Home Assistant, Pi-hole and Mosquitto containers. GPIO scripts need glue, the display programs need an HDMI display, KVM needs a rebuilt kernel, and Jailhouse does not apply (table below). What the AM67A adds is a seam below the application for its C7x accelerator and its Wave5 video codec, and one small app picks both at run time.

- **Unchanged code:** the portable app's glue file built on the BeagleY-AI byte-identical (66 lines, 0 edited) and needed a 2-line config header for the two file paths that differ (matrix id X56). The AM62L's atomics shim and moonlight-embedded build rebuilt unchanged (X57).
- **The seam:** the classifier runs in 8.14 ms on the accelerator against 94.82 ms on the Arm cores. The pipeline figures, with the order of color conversion and scaling that each used, are in the table under "What was measured" (X58).
- **X58 stays "Could work" in the matrix.** The hardware-decode figure comes from one board and one clip. The accelerator and CPU top-1 agreed on 8 of the first 10 frames. Hardware and software decode differ on 1 of the first 10 once scaling comes first. The CPU-only run was not repeated with the scale-first glue, and the fallback helper for missing TIDL artifacts is not written.
- **Gaps:** no display, camera or serial adapter has been attached, the stock kernel has no KVM, and the board has no ADC and no power rails to read.
- **The MCU R5F core:** the portable app runs there too (X64, below) once three board quirks are handled in its glue.

Terms: [docs/vocab.md](../../../docs/vocab.md) and this family's [FAQ](FAQ.md). **C7x/MMA** is the DSP core and matrix accelerator; **TIDL** is TI's runtime that offloads a network to it; **Wave5** is the H.264 and H.265 codec block; **V4L2** is Linux's video device interface; **seam** is the line in an application where code that never changes meets code that changes per board; **glue** is the code on the board's side of that line. **LSE** is the ARMv8.1 atomic instruction set. 1 kB = 1,024 bytes. The generated record: [EVIDENCE.md](EVIDENCE.md). The assistant's copy: [AGENTS.md](AGENTS.md). Sibling guide: [AM62L](../am62l/README.md).

Contents: the part, the answers to three porting questions (what moves from the AM62L, where the accelerator seam goes, what links down to a microcontroller), a ten-minute path, what was measured, errors, sources.

## The board (one part held)

| Part | Kit | Core and clock | Memory | On the board | Source |
|---|---|---|---|---|---|
| AM67A (J722S) | BeagleY-AI 4 GB | four Cortex-A53 at 1.4 GHz, two C7x with MMA, R5F cores | 4 GB LPDDR4 (2,529 MB visible to Linux), microSD | Gigabit Ethernet, Wi-Fi and Bluetooth LE, micro-HDMI, Wave5 codec, 40-pin header, LEDs `ACT` and `PWR`; USB-C is power only on the Edge AI image | `beagley-ai/FIRST-BOOT.log`, `beagley-ai/bench/portability/os-survey.log` |

Board folder: [`beagley-ai/`](../../../beagley-ai/README.md).

### Part-to-part map: the AM67A against the other Linux parts held

A dash means the files here do not record it.

| | AM67A (BeagleY-AI) | AM62L32 (TMDS62LEVM) | TDA4VM (SK-TDA4VM, off the bench) |
|---|---|---|---|
| Arm cores | 4 x Cortex-A53, 1.4 GHz | 2 x Cortex-A53, 1.25 GHz | 2 x Cortex-A72, 2.0 GHz |
| Accelerator | C7x/MMA, 4 TOPS | none | C7x/MMA, 8 TOPS |
| Video codec | Wave5, hardware: 379.8 fps decode at 1280x768 H.264 | none | hardware codec: 452 fps decode at 1280x768 H.264 |
| Pose model (YOLOX-S 640) on the accelerator | 43.13 ms | - | 13.76 ms |
| The same model on the Arm cores | 4,475.57 ms | - | 1,766.95 ms |
| RegNetX-200MF on the accelerator | 5.95 ms | - | 2.89 ms |
| Compiler on the board | GCC 13.3.0 | none; build in a Debian trixie arm64 container | GCC |
| ADC, power-rail sensors | none | IIO ADC; eight INA228 rails | - |
| KVM in the stock kernel | no | no (a custom kernel was built) | - |
| Atomics | ARMv8.0, no LSE | ARMv8.0, no LSE | - |

Sources: `data/results/beagley-ai.csv`, `data/results/tda4.csv` (rows `video_decode_fps`, `dl_inference_ms`), `portability/families/am62l/README.md`, `beagley-ai/bench/portability/os-survey.log`.

## What moves from the AM62L as it is, what needs glue

Every row ran on the BeagleY-AI on 2026-11-03 unless the last column says otherwise.

| AM62L item | Moves? | What differs | Evidence |
|---|---|---|---|
| The portable app, Linux glue (`portability/three-ways/linux/glue_linux.c`) | Unchanged | 0 glue lines edited; a 2-line config header gives the LED path (`/sys/class/leds/ACT`) and an ADC path that does not exist, so every line reads `adc=65535`; built with the board's own gcc (2.3 s, 66.1 kB) | X56, `beagley-ai/bench/portability/three-ways-run.log` |
| LSE atomics trap library (`am62l-evm/steam/lse_trap/`) | Unchanged | none; both self-tests print PASS; the same `Illegal instruction` without it | X57, `beagley-ai/bench/portability/lse-trap-run.log` |
| moonlight-embedded build (`am62l-evm/moonlight/build.sh`) | Unchanged (builds) | none; 157.8 kB, as on the AM62L; make 76 s, 469 s with pull, apt and clone; not run | X57, `beagley-ai/bench/portability/moonlight-build.log` |
| Home Assistant, Pi-hole, Mosquitto containers | Unchanged | Pi-hole needs `FTLCONF_dns_listeningMode=BIND`; Mosquitto pulled in 5.5 s and answered in 3.4 s | `beagley-ai/bench/docker/`, `data/results/beagley-ai.csv` |
| Node-RED container | Not run | the image is arm64; no reason to differ | - |
| Python GPIO (gpiozero, Blinka), `gpio_claim.sh` | Needs glue | `gpiod` imports; gpiozero and lgpio are not installed; the chip names (`gpiochip1` 4201000.gpio, `gpiochip2` 600000.gpio, `gpiochip3` 601000.gpio) and the header pin map are this board's; the AM62L script unbinds drivers named for its LEDs | `beagley-ai/bench/portability/os-survey.log` |
| LVGL, Slint, the libretro front end (`am62l-evm/hmi/`, `lean/`) | Needs an HDMI display | no `/dev/fb0` until a display is attached (framebuffer emulation is built in); libdrm and ALSA headers are on the image | `beagley-ai/bench/portability/os-survey.log` |
| Showcase (Xorg, Doom on the framebuffer, SuperTuxKart, RetroArch), Steam client | Needs an HDMI display | no Xorg or Xvfb on the host; the AM62L route is a container | - |
| KVM guests, Redroid | Needs a rebuilt kernel | `# CONFIG_KVM is not set`, binder off, `binfmt_misc` off; the AM62L used its own `-ti-kvm` kernel | `beagley-ai/bench/portability/os-survey.log` |
| Jailhouse, Linux-to-Zephyr on core 1, PSCI stub | Does not apply | AM62L U-Boot and two-core specifics; this part has four A53 cores and R5F and C7x cores loaded through `remoteproc` (R5F 78400000 and both C7x attached, R5F 79000000 offline) | `beagley-ai/bench/portability/os-survey.log` |
| Eight-rail power numbers | Does not apply | no INA228 sensors on this board; a USB-C inline meter is the only route | `beagley-ai/bench/portability/os-survey.log` |

## Where an application cuts its seam so one program runs on three boards

The program is `beagley-ai/bench/seam/` (a 23-line app and a 59-line glue file). The cut, in order:

1. **The application core** holds the loop, the post-processing and the output. It sees frames and class ids and no provider, device or element name. This is the same idea as `common/app.c`, which sees five calls (`board_init`, `adc_read`, `uart_write`, `led_toggle`, `sleep_ms`) and no register.
2. **An inference call** (`classifier()`): the glue holds the session. For onnxruntime that is the provider list (`TIDLExecutionProvider` then `CPUExecutionProvider`, or the CPU one alone), the compiled-artifacts folder for this chip, the thread count, and the input layout. The model file is one file for both providers. On the SK-TDA4VM the same call applies with a different artifacts folder (the TDA4VM and the AM67A are different compile targets); on the AM62L the probe finds no `TIDLExecutionProvider` and takes the CPU provider. The AM62L run of this app was not made.
3. **A video call** (`frames()`): the glue holds the decoder element and the scale step. The accelerated choice is `v4l2h264dec`; the fallback is `avdec_h264`. The scale step comes before the color conversion: the decoder's buffers are slow for the Arm cores to read (suspected; not measured on its own), so converting the full frame first ran at 6.5 fps (decode alone, `video_decode_fps` row `convert-first-rgb-pipe`; the seam app's one finished convert-first run gave 6.4). FFmpeg's `h264_v4l2m2m` is not a safe second choice here (it delivered 3 frames and stopped).
4. **A probe and two overrides**: with no setting, the glue uses the accelerator if the TIDL provider and the artifacts folder exist, and the codec if a Wave5 device exists. `FRL_INFER` and `FRL_VIDEO` force either path, which is how both ways were timed on one board.

What the glue file contains per board:

| Board | Inference | Video | Config values |
|---|---|---|---|
| AM62L | CPU provider | software decode | model path, thread count 2 |
| BeagleY-AI | TIDL provider, then CPU | Wave5 `v4l2h264dec`, scaled before conversion, else software | artifacts folder compiled for the AM67A |
| SK-TDA4VM | TIDL provider, then CPU | `v4l2h264dec`, the same element name (452 fps decode in `data/results/tda4.csv`) | artifacts folder compiled for the TDA4VM |

The pipeline and classifier figures for this app, with the order of conversion and scaling each used, are in the table under "What was measured"; the scale-first runs are the current glue, and the CPU run with it was not saved. The pipeline gains 3 times where the classifier gains 11.6 because decode and scale stay on the Arm cores and the frames cross to Python; a zero-copy pipeline (decoder to accelerator without a copy, the GStreamer element set in TI's `edgeai-gst-apps`) is the next cut: it ran on the SK-TDA4VM at 17.8 fps for pose plus encode (`data/results/tda4.csv`, `file-pose-encode`) and has not been run on the BeagleY-AI.

## What links down to a microcontroller

The boundary that exists is the five-call contract in `portability/three-ways/common/app.h`. `app.c` above it is byte-identical on 11 boards (X53), including this one (X56). Below it the glue is DriverLib on MSPM0 (39 lines) and Linux sysfs and a tty on the AM62L and BeagleY-AI (66 lines). The only protocol between the two sides is the app's output line, `t=<n> adc=<raw> avg=<avg>`, which one checker (`portability/three-ways/serial_check.py`) validates on every board. Inference and video have no microcontroller counterpart in the files.

**What it is.** The AM67A has R5F cores that Linux loads through `remoteproc` (two listed, one attached, one offline). Upstream Zephyr already has the board `beagley_ai/j722s/mcu_r5f0_0`, and its memory map (code and resource table in the 15 MB carveout at `a1100000`) matches the Linux device tree, so the build needed no new board. Two things were added:

- An overlay that moves the console to a RAM buffer (the last 64 kB of the carveout), which the resource table declares as a remoteproc trace buffer.
- One new glue file, `zephyr/src/glue_zephyr_r5f.c`, under the unchanged `app.c` (X64). Its `adc_read` returns 65535 and it drives no LED.

The image is 20.9 kB of loadable segments: ATCM 76 B, resource table 68 B, DDR code and data 20.7 kB (`port_flash_bytes` in `data/results/beagley-ai.csv`; link report in `portability/three-ways/logs/zephyr-beagley-r5f.log`). The 28.1 kB image on the [Zephyr on the R5F page](../../../beagley-ai/zephyr-r5f/README.md) is a different one, the RPMsg echo.

**What ran.** Linux loaded the image (`remote processor 79000000.r5f is now up`). `trace0` showed the Zephyr banner and 16 lines `t=0 adc=65535 avg=65535` to `t=15`, about 1 s apart (the first gap 0.66 s). `echo stop` then returned in 0.029 s (`r5f-app-2026-11-04.log`). The first try stalled after `t=0` and could not be stopped: `echo stop` gave `Device or resource busy`, then `k3_r5_rproc_stop: timeout waiting for rproc completion event` and `can't stop rproc: -16` (`r5f-app-2026-11-03.log`).

**Three board facts caused that.** Each is fixed in the glue file with `app.c` untouched. They were diagnosed in the session and not saved; the glue file's comments are the only record of the causes.

- **No tick interrupt.** The MCU timer at `04800000` is powered and counts at 25 MHz, but Zephyr's `ti_dmtimer` driver writes `TCLR` several times in a row and the write-posted timer drops the compare-enable bit. The glue sets it again after `TWPS` clears ([FAQ](FAQ.md), "prints `t=0` and then nothing").
- **Stale mailbox.** The mailbox page at `29010000` is cacheable by default, so register reads were stale and writes stayed in the cache. The default comes from the R5F's MPU background map; whether Zephyr's SoC MPU table or the Cortex-R5 default sets it is not confirmed. The glue maps the page as device memory (MPU region 11) ([FAQ](FAQ.md), "mailbox reads stale values").
- **Stop hangs.** `echo stop` makes the kernel send `RP_MBOX_SHUTDOWN` (0xFFFFFF14) and wait for 0xFFFFFF15 and for the core to sit in WFI. The glue answers on the mailbox and sleeps ([FAQ](FAQ.md), "`echo stop` on the R5F hangs").

**Limits.**

- After a stop the kernel logs `module-reset assert failed, ret = -19` and `unable to disable cores, ret = -19` (`r5f-app-2026-11-04.log`), and the core cannot be started again until the board reboots ([FAQ](FAQ.md), "will not start again"). The echo image logs `module-reset deassert failed, ret = -19` on a second start (`beagley-ai/zephyr-r5f/logs/restart-attempt.log`); a second start of this image was not logged (the echo image's restart log is `beagley-ai/zephyr-r5f/logs/restart-attempt.log`).
- Remoteproc numbers change per boot, so select the core by its name `79000000.r5f`.

Log: `beagley-ai/bench/portability/r5f-app-2026-11-04.log`.

## Ten-minute path

Run the seam app on a BeagleY-AI that already boots the Edge AI image (steps to boot it: [`beagley-ai/README.md`](../../../beagley-ai/README.md)). The commands are from `beagley-ai/bench/seam/README.md`.

1. Mac, terminal. Copy the app and the clip's folder is already on the board:

   ```bash
   scp beagley-ai/bench/seam/app.py beagley-ai/bench/seam/glue.py root@<board address>:/root/seam/
   ```
2. Board shell. Run both ways:

   ```bash
   cd /root/seam
   FRL_INFER=tidl FRL_VIDEO=sw python3 app.py /opt/edgeai-test-data/videos/video0_1280_768.h264 100
   FRL_INFER=cpu  FRL_VIDEO=sw python3 app.py /opt/edgeai-test-data/videos/video0_1280_768.h264 100
   ```

   You should see the scale-first software-decode figure from the table under "What was measured" (51.3 to 52.8 fps over three runs) and `infer_median_ms=9.0` on the first: this `glue.py` scales before it converts. The older convert-first glue gave the convert-first rows of that table (`run3-2026-11-03.log`). The CPU run with the current glue was not saved (2026-11-03), so the second command's figures are the convert-first ones, `infer_median_ms=94.8`.

3. Board shell. Run the portable app unchanged, from `portability/three-ways`:

   ```bash
   gcc -std=c99 -D_POSIX_C_SOURCE=200809L -O2 -Icommon -Ilinux -DCONFIG_AM62L_H -include linux/boards/beagley-ai/config_beagley_ai.h common/app.c linux/glue_linux.c -o three_ways && timeout 14 ./three_ways
   ```

   You should see 14 lines `t=<n> adc=65535 avg=65535`, one a second.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Portable app glue, edited lines | 0 of 66 | AM62L glue file reused | measured | `portability/matrix.csv` X56 |
| Portable app config header | 2 lines (AM62L: 5) | `config_beagley_ai.h` | measured | `data/results/beagley-ai.csv` `app_config_lines` |
| Classifier on the C7x, inside the app | 8.14 ms | RegNetX-200MF, 100 frames, median of 3 | measured | `data/results/beagley-ai.csv` `dl_inference_ms` `seam-app-regnetx-200mf-224-tidl-c7x` |
| The same on the Arm cores | 94.82 ms | median of 3 | measured | `seam-app-regnetx-200mf-224-a53` |
| Whole pipeline, accelerator, convert first | 30.1 fps | software decode, color conversion before the scale, median of 3 | measured | `gst_pipeline_fps` `gst-avdec-regnetx-tidl-python-pipe` |
| Whole pipeline, Arm cores only, convert first | 10.1 fps | software decode, color conversion before the scale, median of 3 | measured | `gst-avdec-regnetx-a53-python-pipe` |
| Hardware decode into the app | 61.3 fps | scale to 224x224 before `videoconvert`, median of 3; converting first gave 6.4 fps in the app (one finished run) and 6.5 fps decoding alone | measured | `gst-v4l2dec-scalefirst-regnetx-tidl-python-pipe` |
| Software decode into the app, scale first | 51.6 fps | median of 3 (the figure the first command in step 2 gives) | measured | `gst-avdec-scalefirst-regnetx-tidl-python-pipe` |
| LSE trap self-tests | 2 of 2 PASS | rebuilt on the board | measured | `port_example_behavior` `lse-trap-tests-armv8-1-code-on-a53` |
| moonlight-embedded build | 157.8 kB, 469 s | not run | measured | `port_flash_bytes` `moonlight-embedded-f32e415` |

## If you see this

- If the portable app prints `adc=65535` on every line, the board has no ADC: the config header names a file that does not exist and the glue returns 65535 for it. Point `ADC_RAW` at another sysfs file or accept the constant.
- If a program dies with `Illegal instruction`, preload the trap library from `am62l-evm/steam/lse_trap/`; it builds here unchanged.
- If the hardware-decode choice runs at about 6 frames per second or prints nothing for 90 s, the pipeline converts before it scales. Use this `glue.py` (scale first); `FRL_VIDEO=sw` is the fallback ([FAQ](FAQ.md), "The hardware-decode choice runs at 6 fps").
- If `ffmpeg -c:v h264_v4l2m2m` stops after 3 frames, decode with GStreamer ([FAQ](FAQ.md), "FFmpeg hardware decode stops after 3 frames").
- If `import gpiozero` fails, or the AM62L's `gpio_claim.sh free` does nothing useful, see [FAQ](FAQ.md), "gpiozero is missing, and the AM62L's gpio_claim.sh does not apply".
- If the Zephyr image on the R5F prints `t=0` and stops, the tick timer lost its compare-enable write; if `echo stop` hangs or returns `Device or resource busy`, the shutdown reply or the mailbox page mapping is missing; if the core will not start again, reboot ([FAQ](FAQ.md), four R5F entries).

The rest, with causes: [FAQ.md](FAQ.md).

## Where these facts come from

BeagleBoard Edge AI image 11.00.00.08 (Linux 6.12.33), GCC 13.3.0 and 14.2.0 (container), onnxruntime 1.15.0, GStreamer and FFmpeg as shipped, moonlight-embedded f32e415, runs of 2026-11-03 on one BeagleY-AI 4 GB over Ethernet. Data: `portability/matrix.csv` (X56 to X58), `data/results/beagley-ai.csv`, `data/results/tda4.csv`, `data/results/am62l-evm.csv`, the logs under `beagley-ai/bench/portability/` and `beagley-ai/bench/seam/`. The generated record: `portability/families/am67a/EVIDENCE.md`. Checked 2026-11-03.
