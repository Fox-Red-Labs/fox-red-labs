# AM67A family (BeagleY-AI): porting errors, causes and fixes

Problems hit moving code onto the BeagleY-AI on 2026-11-03. Board-bring-up errors are in [`beagley-ai/FAQ.md`](../../../beagley-ai/FAQ.md). Terms: [docs/vocab.md](../../../docs/vocab.md). Cause tags: Setup or handling; Tool or docs; Third-party behavior; Chip limit; Unknown.

### The portable app prints `adc=65535` on every line

Fix: nothing is wrong with the build. The BeagleY-AI has no ADC (no `/sys/bus/iio` device), so the glue's read returns 0xFFFF. Point `ADC_RAW` in your config header at another numeric sysfs file, or read the header's ADC through an external converter. Source: `beagley-ai/bench/portability/three-ways-run.log`.

### `glue_linux.c` includes `config_am62l.h` and the board needs its own paths

Pass `-DCONFIG_AM62L_H -include <your header>.h`: the AM62L header's include guard is then already defined, the glue file stays byte-identical and your header supplies `ADC_RAW` and `LED_DIR`. Source: `portability/three-ways/linux/boards/beagley-ai/config_beagley_ai.h`.

### `cannot find -lc` with `-static`

The image has no `libc.a`; build dynamically. Source: `beagley-ai/bench/portability/three-ways-run.log`.

### Python picks no accelerator and runs the model on the Arm cores

`onnxruntime.get_available_providers()` must list `TIDLExecutionProvider` and the model's compiled `artifacts` folder must exist; the glue's probe uses the CPU provider when either is missing. Source: `beagley-ai/bench/seam/glue.py`.

### The hardware-decode choice runs at 6 fps, or for 90 s and prints nothing

Use the seam app's current `glue.py`, which scales the decoded frame to 224x224 before converting its colors: that ran at 61.3 fps (median of 3 runs). The older order, converting the full frame first, ran at 6.4 fps on its one finished run, and the later 7 runs overran their 90 s timeouts. The likely cause is that the Arm cores read the decoder's output buffers slowly (suspected, not measured on its own). Software decode (`FRL_VIDEO=sw`) is the fallback and ran at 51.6 fps with the same scale-first glue. Full entry and the pipeline string: [`beagley-ai/FAQ.md`](../../../beagley-ai/FAQ.md), "GStreamer `v4l2h264dec ! videoconvert` to a pipe runs at 6 fps". Source: `beagley-ai/bench/seam/v4l2-after-reboot.log`, `beagley-ai/bench/seam/run-scalefirst-2026-11-03.log`.

### `ffmpeg -c:v h264_v4l2m2m` hardware decode gives 3 frames and stops

Decode with GStreamer `v4l2h264dec` when the frames go to a program. Full entry: [`beagley-ai/FAQ.md`](../../../beagley-ai/FAQ.md), "FFmpeg hardware decode gives 3 frames and then stops". Source: `beagley-ai/bench/seam/run-2026-11-03.log`.

### `import gpiozero` fails, and the AM62L's `gpio_claim.sh` does not apply

`gpiozero` and `lgpio` are not installed on the Edge AI image (`ModuleNotFoundError`); `gpiod` imports. The AM62L's `gpio_claim.sh free` unbinds the `leds-gpio` and `gpio-keys` drivers to release LD8 and SW5, which are that board's names; this board's LEDs are `ACT` and `PWR` and its chip names differ, so run `gpiodetect` first and use this board's pin map. Source: `beagley-ai/bench/portability/os-survey.log`, `am62l-evm/linux-apps/gpio_claim.sh`.

### The Zephyr image on the R5F prints `t=0` and then nothing

Set the timer's compare-enable bit again after `ti_dmtimer` init, once `TWPS` shows the posted writes done. The compare-enable bit reads back cleared (`TCLR` reads 3, not 0x43), so no tick interrupt arrives, and setting it again fixed the tick. Why it clears is not proven: probably the driver writes `TCLR` several times in a row and the write-posted timer drops one. The readback is in the glue file's comments; the dumps behind it were read in the session and are not saved. Source: `beagley-ai/bench/portability/r5f-app-2026-11-03.log` (output stops at `t=0`), `portability/three-ways/zephyr/src/glue_zephyr_r5f.c`.

### The R5F's mailbox reads stale values and writes never arrive

Map the mailbox page at `29010000` as device memory with an MPU region (the glue uses region 11, 4 kB): the page is cacheable by default under the R5F's MPU background map. Not confirmed whether Zephyr's SoC MPU table or the Cortex-R5 default sets that. Diagnosed in the session, not saved; the fix is in `portability/three-ways/zephyr/src/glue_zephyr_r5f.c`.

### `echo stop` on the R5F hangs: `Device or resource busy`, `k3_r5_rproc_stop: timeout waiting for rproc completion event`

Answer the kernel's shutdown message in the image: it sends `RP_MBOX_SHUTDOWN` (0xFFFFFF14), waits for `0xFFFFFF15` on the mailbox and for the core to be in WFI. With the reply the stop returned in 0.029 s. The protocol is not described in the Zephyr board docs; the values come from the glue file's comments and were not saved as a separate log. Source: `beagley-ai/bench/portability/r5f-app-2026-11-03.log` (the hang, `can't stop rproc: -16`), `beagley-ai/bench/portability/r5f-app-2026-11-04.log` (the stop with the reply).

### After `echo stop` the kernel logs `module-reset assert failed, ret = -19` and the R5F will not start again

Reboot the board; one start per boot is all this kernel allows. The stop itself returns 0 and also logs `unable to disable cores, ret = -19`; a second `echo start` fails with `module-reset deassert failed, ret = -19` (not logged for this image; the echo image's restart log is `beagley-ai/zephyr-r5f/logs/restart-attempt.log`). The cause is not found. Source: `beagley-ai/bench/portability/r5f-app-2026-11-04.log`.

### A KVM guest or Redroid will not start: `/dev/kvm` is missing

The stock kernel is built without KVM, binder and `binfmt_misc`. Rebuild the kernel with them, as the AM62L runs did. Source: `beagley-ai/bench/portability/os-survey.log`.

### The Zephyr build fails: `'KERNEL_VERSION_STRING' undeclared`

Add `#include <zephyr/version.h>` to the file that uses the macro; it is defined there. Source: `beagley-ai/zephyr-r5f/README.md` (errors table); the failed build was not logged, the fix is in `beagley-ai/zephyr-r5f/app/src/main.c`.

### CMake cannot find OpenAMP or libmetal when building the R5F echo app

Run `west update open-amp libmetal` in the Zephyr workspace: the workspace from `mspm0g3507/zephyr/setup.sh` leaves those two modules out. Source: `beagley-ai/zephyr-r5f/README.md`; the failed configure was not logged, the later build is `beagley-ai/zephyr-r5f/logs/build-echo.log`.

### Linux sees no `rpmsg-echo` channel after the R5F starts

Set `CONFIG_OPENAMP_RSC_TABLE_NUM_RPMSG_BUFF` in the app's `prj.conf` (the echo app uses 32). The default is 0, so the resource table has no virtio device and Linux has nothing to announce a channel on. Also check that the core is running (`cat $RP/state`). Source: `beagley-ai/zephyr-r5f/app/prj.conf`; the failed run was not logged, the working run is `beagley-ai/zephyr-r5f/logs/run-1.log`.

### The kernel logs `Direct firmware load ... j722s-mcu-r5f0_0-fw failed with error -2`

Nothing to fix: the image's stock firmware name for the MCU R5F points at a file that is not in `/lib/firmware`, so the boot-time load fails. Load your own ELF under a new name, and write `j722s-mcu-r5f0_0-fw` back into the `firmware` attribute after your run so it is as you found it. Source: `beagley-ai/zephyr-r5f/README.md` (what does not work); the kernel line itself was not saved in `logs/run-1.log`.

### `echo start` to the R5F's remoteproc prints `No such device`

The core was already started and stopped once in this boot. Reboot the board; `Boot failed: -19` follows in the kernel log. The cause of the one-start limit is the same open one as in the entry above about `module-reset assert failed`. Source: `beagley-ai/zephyr-r5f/logs/restart-attempt.log` (`write error: No such device`, `Boot failed: -19`).
