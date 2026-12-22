# Why do two simultaneous H.264 decodes hang the BeagleY-AI's Wave5 decoder, and how many 1080p30 streams does it hold?

Status: the patched build was run and did not fix it (2026-12-21): two simultaneous decodes still wedge the decoder with the acknowledge-after-dispatch change in, 4 of 36 pairs against 3 of 11 for the unpatched control; the cause is not found. One 1080p30 stream decodes at 35.5 fps. Two, three and four streams started 1 s apart run at 31.5, 27.5 and 24.2 fps each. Two decodes started at the same instant leave the decoder stuck until reboot in 3 of 36 tries, and the mainline driver has the same code.

Terms: [vocab](../../docs/vocab.md); errors: [FAQ](../FAQ.md). **Wave5** is the video codec block, **wedge** a decoder that never answers again until the board reboots.

## Expectation (written before the control runs; `expectations.md`)

Two decoders to the end of the clip would pass; a decoder killed mid-stream (SIGKILL) might wedge the driver. So the first hang was more likely the earlier wrapper's kill than two decoders. Confidence 60% and 50%.

Result: the opposite. In 33 of 36 simultaneous pairs both decoders reached the end; the 3 wedges happened with no signal sent. A decoder killed alone left the driver healthy.

## Result

| What | Number | Runs | Where |
|---|---|---|---|
| Case a: 2 decoders to the end, no kill, started together | 1 wedge in 11 pairs (whole clip), 2 in 25 (60-frame clip) | 36 pairs | `logs/case-a-n2.log`, `logs/hammer-n2-sync-boot2.log`, `logs/hammer-n2-sync-boot4.log` |
| Case b: 1 decoder killed at 3 s, SIGINT / SIGKILL | clean 3 of 3 / 3 of 3 | 6 | `logs/case-b-n1-kill.log`, `logs/case-b-n1-sigkill.log` |
| Case c: 2 decoders, one SIGKILLed at 3 s | 3 clean, 1 wedge | 4 | `logs/case-c-n2-sigkill-boot3.log`, `-boot4.log` |
| 2 decoders started 1 s apart (60-frame clip) | 0 wedges | 80 pairs | `logs/hammer-n2-stagger1s-80.log` |
| 3 decoders started 1 s apart (whole clip) | 1 stream stuck in 5 sets | 5 | `logs/wedge-n3-stagger1-state.txt`, `logs/series-3-4.log` |
| Per-stream fps, N = 1 / 2 / 3 / 4 (1 s apart) | 35.5 / 31.5 / 27.5 / 24.2 | 3 each | `logs/series-1-2.log`, `logs/series-3-4.log` |
| Aggregate fps, N = 2 / 3 / 4 | 58.6 / 72.9 / 82.3 (median) | 3 each | same |
| Board temperature | 50 to 53 C throughout | | same |

Real time needs 30 fps a stream: N = 2 holds it, N = 3 and 4 do not (27.5, 24.2). The aggregate flattens near 82 fps (170 MP/s of 1080p), a third of the 500 MP/s the datasheet lists; what limits it (decoder, DDR, or the four-core GStreamer pipeline) was not separated.

## Cause (suspected; the patch test below did not confirm it)

The hang is the two-line interrupt acknowledge in `wave5_vpu_handle_irq()` (`drivers/media/platform/chips-media/wave5/wave5-vpu.c`). It reads `W5_RET_SEQ_DONE_INSTANCE_INFO` and `W5_RET_QUEUE_CMD_DONE_INST` once, then writes `W5_VPU_VINT_REASON_CLR` and `W5_VPU_VINT_CLEAR` (the acknowledge), and only then loops over the instances, clearing each instance's bit with a read-modify-write of the snapshot. After the acknowledge the firmware may set another instance's bit; the write-back erases it, and that instance's completion is never delivered. With two instances the stuck one sits in `wave5_vpu_wait_interrupt()` under `initialize_sequence()` (stack in `logs/hammer-n2-sync-boot2.log`) or, once running, waits for a frame that never comes (`logs/wedge-n3-stagger1-state.txt`: the thread polls, the others finish). The driver's use count stays above 0, so every later decode hangs too, which is what the first run showed.

Upstream's fix is "media: chips-media: wave5: ack the interrupt after dispatching it" by Jackson Lee (Chips&Media), v3 4/9 posted 2026-12-07, Reviewed-by Nicolas Dufresne, Tested-by Brandon Brnich (TI). TI's `ti-linux-6.12.y` carries it as commit 25aacbc8cd30 (2026-10-19, `FROMLIST`). Its diff moves the two acknowledge writes after the loop and drops the re-read of `W5_VPU_VINT_REASON`. Mainline `master` (read 2026-12-20) still has the old order. I tested it; the result is in the next section: it does not remove this wedge on 6.12.33.

## Patched module test (2026-12-21)

Method (`build/`): TI `ti-linux-kernel` tag 11.01.03 (34d0b070130a, Makefile 6.12.33, no wave5 change from 11.01.02) with the board's own config from `/proc/config.gz`, `LOCALVERSION=-g336b1a0a004d`, built in a Debian 12 arm64 container. The exact commit `336b1a0a004d` is not on GitHub (TI rebases the branches; the API refuses the short hash), so the module is for the same version string and driver, not the same commit. The config has no MODVERSIONS, so `modules_prepare` plus `make M=...wave5` is enough; the three modules carry vermagic `6.12.33-g336b1a0a004d SMP preempt mod_unload aarch64`, equal to the stock module's. Each was loaded with `rmmod wave5; insmod` with the four services stopped; the stock module is back after a reboot (checked: sha256 faceaa3f...).

- Control: this tree's unmodified `wave5-vpu.c`. Wedged in 3 of 11 pairs (pairs 5, 4, 2 on three boots; a first boot also wedged); the stuck stack is the stock one.
- Patched (ack after the loop, `build/wave5-vpu-port-6.12.33.patch`): TI's diff does not apply to 6.12.33 (the handler has no spinlock or kfifo yet), so the same change was made by hand: acknowledge writes moved after the loop, the `irq_subreason` re-read dropped. 4 of 36 pairs wedged (pairs 19, 3, 8, 6 on four boots), same stack. The change does not remove the wedge here; the first boot's 18 clean pairs are inside the control's range for chance.
- Patched plus fresh reads (`build/wave5-vpu-experiment-v2.patch`, ours, not upstream): each write-back rebuilt from a fresh register read. 2 of 11 wedged.
- Throughput, patched module, 3 runs each, 1 s apart: 35.5 / 31.0 / 27.9 / 24.3 fps per stream for N = 1 to 4, aggregate 57.8 / 73.6 / 83.0 for N = 2 to 4. The stock numbers were 35.5 / 31.5 / 27.5 / 24.2 and 58.6 / 72.9 / 82.3. The aggregate limit does not move.

What this means: the register read-modify-write the patch describes is real code, but it is not the whole cause of this wedge. Both decoders of a stuck pair stay in `initialize_sequence`, and the firmware keeps printing `result not ready: 0x800`; a race in how two start-up commands are queued to the firmware, or in the firmware, would give that. Not looked at: the command-queue code (`wave5_vpu_firmware_command_queue_error_check`, `wave5_vpu_dec_init_seq`), a driver build newer than 6.12.33 (TI's current branch has the patch and other wave5 changes), or the same loop on it.

## Workaround, and its limit

Start decoders at least 1 s apart: 0 wedges in 85 N=2 starts against 3 in 36 started together. It is not a fix: with three decoders one stream still got stuck in 5 sets. Never rely on it for a service; a decode that has not produced a frame for several seconds needs a reboot to clear (`sudo reboot`, about 45 s).

## Not proven

- What does remove the wedge: only the 1 s start gap reduced it (0 in 85); no module tested here fixed it. Not run: a newer TI kernel with the full set of wave5 patches (the image kernel was kept).
- What the two N=3 and N=4 limits are made of; whether `capture-io-mode` or `dmabuf` buffers move them; encoder concurrency; H.265.
- Whether the earlier wrapper's kill played any part in the first hang (it did not need to: wedges occur with no signal).

## Files

`expectations.md`, `case.sh` (cases a, b, c), `hammer.sh` (60-frame loop), `conc.sh` and `series.sh` (N streams, per-stream fps), `make_clip.sh`, `run_decodes.sh` and `run_all.sh` (first attempt), `logs/` (`hammer-control-*`, `hammer-patched-*`, `hammer-patched2-*`, `series-patched-n1-4.log` are the module test), `build/` (container recipe, build script, the two patches, board loop `cycle.sh`). Clip `~/frl-gpu/clip1080p30.mp4` on the board (409 frames, 7.3 MB, not in the repo) and `clip60.mp4` (its first 60 frames, made by `hammer.sh`).

## Where these facts come from

BeagleY-AI 4 GB, Edge AI image 11.00.00.08, Linux 6.12.33-g336b1a0a004d, GStreamer 1.22, rebooted after every wedge; tv-hub, idle-pause, hdmi-watch and phone-remote stopped for the runs and started again. Driver source read from `torvalds/linux` master and `TexasInstruments/ti-linux-kernel` `ti-linux-6.12.y` on 2026-12-20; patch thread on the linux-media list, posted 2026-12-07. The three module hashes are in the evidence folder `docs/research/forum-queue/evidence/2026-12-20-other-wave5-irq-ack/module-hashes.txt`. Rows: `data/results/beagley-ai.csv` (`video_decode_fps`, variants `wave5-h264-1080p30-*`).

## Encode and mixed (2026-12-21)

Expected before the runs: 720p encode 220 to 260 fps, 480p about 500 (source-capped); two 1088p encoders 50 to 58 fps each; encoder plus decoder 55 to 85 and 70 to 130 fps; hang odds 25 percent for encoder plus decoder, 10 percent for two encoders; CPU under 30 percent, under 70 C.

Result (`mixed.sh`, logs in `logs/mixed-*.log`, rows in `data/results/beagley-ai.csv`, median of 3):

| Case | Result | Against Expected |
|---|---|---|
| 1088p H.264 encode alone (control) | 102.6 fps (101.3 to 105.9) | within 10 percent of 110.1 |
| 1088p H.265 encode alone (control) | 104.3 fps | within 10 percent of 107.6 |
| 720p H.264 encode | 194.8 fps | below 220 to 260: wrong |
| 480p H.264 encode | 398.9 fps | below the 500 cap: wrong; a 0.7 s run, start-up is a large share |
| two 1088p H.264 encoders | 69.4 and 74.3 fps each (about 144 total) | above 50 to 58: wrong; the pair gets 1.4x one encoder |
| H.264 encode with H.264 decode | encode 82.2, decode 94.3 fps | inside both ranges |
| H.265 encode with H.264 decode | encode 83.0, decode 96.9 fps | n/a |
| encode with two decodes | encode 56.7, decodes 74.1 and 65.2 fps | n/a |

Temperature stayed 52 to 54 C. No thread stayed in D state after a case. Hangs: 1 in 4 starts of the encode-with-two-decodes case (both decoders alive after 62 s; SIGINT by PID cleared them, the next 3 starts finished), and one 1088p encode timed out after those interrupted decoders until a reboot (`encoder close failed, device is still running`). No hang in the other 7 cases (21 starts). The first pass after a reboot ran 15 to 30 percent slower in several cases because the raw files came off the SD card; 720p and 480p are quoted from three consecutive runs on a warm cache.
