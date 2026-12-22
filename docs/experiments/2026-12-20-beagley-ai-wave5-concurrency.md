<!-- experiment
id: E374
board: BeagleY-AI
date: 2026-12-20
status: line found
reached: verified
line: Two simultaneous 1080p30 H.264 decodes on the BeagleY-AI's Wave5 decoder hang the decoder until reboot in 3 of 36 tries, with no kill involved; started 1 s apart none of 80 pairs in a loop hung. Per-stream rate is 35.5 fps for one stream, 31.5, 27.5 and 24.2 for two, three and four, so two stay at real time.
stop: Link: cause not found. The interrupt-acknowledge-order patch (upstream series and TI's tree), built for this 6.12.33 kernel, still hung in 4 of 36 pairs against 3 of 11 for the unpatched control, so that patch alone is not the fix here.
page: none
-->
# How many 1080p30 H.264 streams does the BeagleY-AI's (AM67A) Wave5 decoder hold, and why do two at once hang it?

Two simultaneous 1080p30 H.264 decodes hang the decoder in 3 of 36 starts; started 1 s apart none of 80 did; one stream decodes at 35.5 fps and four at once run at 24.2 fps each.

Terms: [vocab](../vocab.md). **Wave5** is the AM67A's video codec block. A **wedge** is a decoder that never answers again until the board reboots. MP/s is megapixels per second; one 1080p30 stream is about 62 MP/s. SIGINT asks a program to stop, SIGKILL ends it without asking. Details, logs and scripts: [`beagley-ai/wave5-limits/`](../../beagley-ai/wave5-limits/README.md). Status: Line found (2026-12-20). Setup: BeagleBoard Edge AI image 11.00.00.08, Linux 6.12.33, GStreamer 1.22.

## Expectation (written before the control runs)

Two decoders to the end of the clip pass; a decoder killed mid-stream by SIGKILL may wedge the driver, so the first hang was probably the earlier wrapper's kill. The datasheet's 500 MP/s for Wave5 is 8 streams of 1080p30, and the board stays under 60 C.

## What was run

A 409-frame 1080p30 clip (`make_clip.sh` builds it with the hardware encoder), decoded with `gst-launch-1.0 -e -q filesrc location=clip1080p30.mp4 ! qtdemux ! h264parse ! v4l2h264dec ! fakesink sync=false`. Scripts in the folder: `case.sh a|b|c` (the three cases below; prints per-stream fps, or `STUCK` with the stuck thread's stack), `hammer.sh N RUNS [STAGGER_S]` (the 60-frame loop; prints `NO WEDGE: ...` or the stack of the first wedge), `conc.sh N [STAGGER_S]` and `series.sh N RUNS` (N streams started `STAGGER_S` apart, default 1 s; one line with per-stream and aggregate fps). Case a: two decoders to the end. Case b: one decoder killed at 3 s, SIGINT then SIGKILL. Case c: two decoders, one killed. A 60-frame clip in a loop to catch the rare wedge. Then N = 1 to 4 decoders started 1 s apart, 3 runs each. The board was rebooted after every wedge.

## Result

- Prediction wrong. Case b is clean (6 of 6). Case a wedged with nothing killed: 3 of 36 pairs started together. The stuck thread (`qtdemux0:sink`, state `D`, uninterruptible sleep) sits in `wave5_vpu_wait_interrupt` under `initialize_sequence`; the driver's use count stays above 0, so every later decode waits too. `dmesg` then repeats `wave5_vpu_firmware_command_queue_error_check: result not ready: 0x800`; that line also prints once at the end of healthy decodes, so it is a symptom only together with a stuck decode.
- Case c wedged once in 4. The log shows no kill-specific cause, so it may be the same start-up wedge; case b says the kill alone is clean.
- Started 1 s apart: 0 of 80 pairs in the 60-frame loop (and none in the N = 2 throughput runs); with three decoders one stream got stuck once in 5 sets. So the gap helps and does not fix it.
- Throughput per stream: 35.5, 31.5, 27.5, 24.2 fps for N = 1 to 4 (3 runs each, 50 to 53 C). The aggregate (stock, medians) is 58.6, 72.9 and 82.3 fps for N = 2, 3, 4: it rises more slowly after N = 3 and reaches 170 MP/s, about a third of the datasheet's 500 MP/s. The limit was not located.
- Suspected cause, from the source (the patch below did not remove the wedge): `wave5_vpu_handle_irq()` acknowledges the interrupt, then clears each instance's bit with a read-modify-write of an earlier snapshot, erasing a bit the firmware set in between. Upstream's "ack the interrupt after dispatching it" (v3 4/9, 2026-12-07) and TI's commit 25aacbc8cd30 (2026-10-19) move the acknowledge after the loop. The image has no kernel source or `Module.symvers`, so the patched module was built in a container (section below).
- The GPU read-back recheck from the same day is on the [GPU compute page](2026-12-20-beagley-ai-gpu-compute.md).

## Not proven

What removes the wedge: the patch tested below does not, and only the 1 s start gap reduced it. What limits the aggregate rate; H.265 and the encoder.

## Patched-module result (2026-12-21)

The patch from the cause paragraph was built into `wave5.ko` for this kernel (TI tag 11.01.03, the board's config, vermagic equal to the stock module's) and loaded over the stock one. Two decodes of the 60-frame clip started at the same moment, 60 pairs per boot, reboot after each wedge. Unpatched control: 3 wedges in 11 pairs. With the acknowledge moved after the loop: 4 wedges in 36 pairs, same stack (`wave5_vpu_wait_interrupt` under `initialize_sequence`). With every write-back also rebuilt from a fresh register read: 2 in 11. The change does not fix this wedge on 6.12.33, so the cause named above is at most part of it. Throughput with the patched module, N = 1 to 4, 3 runs: 35.5 / 31.0 / 27.9 / 24.3 fps per stream, aggregate 57.8 / 73.6 / 83.0 for N = 2 to 4, no different from stock (58.6 / 72.9 / 82.3). The exact commit `336b1a0a004d` could not be fetched; the driver is the same 6.12.33 version. Method, patches and logs: [`beagley-ai/wave5-limits/`](../../beagley-ai/wave5-limits/README.md) (`build/`, `logs/hammer-*`).

Next step: try a newer TI kernel that carries the full set of wave5 patches, and read the command-queue code (`wave5_vpu_firmware_command_queue_error_check` and the start-up command path), where a race between two start-up commands would show up. Every error with its fix: [BeagleY-AI FAQ](../../beagley-ai/FAQ.md).
