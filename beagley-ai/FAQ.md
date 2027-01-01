# BeagleY-AI (TI AM67A) from a Mac: errors, causes and fixes

Problems hit bringing up one BeagleY-AI 4 GB from a Mac on 2026-11-03. Each answer starts with the fix and quotes the error text where a log kept it. Versions: BeagleBoard Edge AI image 11.00.00.08 (built 2025-09-06), Linux 6.12.33, GCC 13.3.0, onnxruntime 1.15.0, GStreamer and FFmpeg as shipped on that image. 1 kB = 1,024 bytes.

Terms: [docs/vocab.md](../docs/vocab.md). **C7x** is the AM67A's DSP core, **TIDL** TI's runtime that runs a network on it, **Wave5** the video codec block. Cause tags: Setup or handling (how it was plugged in or set); Tool or docs (a tool or missing instruction); Third-party behavior (macOS, the kernel driver, a container image); Chip limit; Unknown (not found; the lead is named).

## Getting started

### The Mac will not write to the card: "refusing disk4: not removable", or the write ends with an error

Use the current `beagley-ai/tools/write-card.sh`: it accepts a card in the Mac's built-in SD slot, which lists as an internal, fixed disk, while still refusing the Mac's system disk and anything outside 16 to 512 GB. It unpacks the image to a file and pads it to whole 512-byte sectors before the raw write, because a raw write to `/dev/rdiskN` ending in a partial sector fails. It needs about 11 GB free in the work folder (third argument). The script's checks were run against the system disk and a 2 TB USB drive (both refused); a full card write with this version has not been run. No log was kept of the failed attempts; the script is `beagley-ai/tools/write-card.sh`.

### The board is powered from my computer's USB-C port but never shows up as a network adapter

Reach the board over Ethernet. On the Edge AI image the USB-C port carries power only: there is no USB gadget, so no serial or network device appears on the Mac. Find the address in the router's client list (the board's host name is `j722s-evm`). Source: `beagley-ai/FIRST-BOOT.log`.

## Models on the C7x

### A model load never returns, and the next models hang too

Reboot the board. Run one model per process with a timeout, as `beagley-ai/bench/zoo/zoo_bench.py` does with `ONLY=<model folder> timeout 300 python3 zoo_bench.py 30`, so a hung load costs one model and not the session. Seen once on 2026-11-03; no log of the hang was kept and the cause is not known.

### Pose takes 43 ms; the SK-TDA4VM's numbers suggested 25 to 30 ms

Nothing is wrong; the 25 to 30 ms was our guess, scaled from the SK-TDA4VM's 13.76 ms and the 4 against 8 TOPS ratio. Both C7x cores report their 1.0 GHz clock (`k3conf dump processor`), and every one of the model's 274 nodes runs on the accelerator. TI's AM67A datasheet table gives 8.63 ms for YOLOX-nano and 4.94 ms for RegNetX; this board measured 10.15 and 5.95 ms with the Python timing used here, about 19 percent more, which is near TI's published speed but not equal to it; the pose model is not in that table, and about 36 ms is the figure TI's method would give (computed, not run). The SK-TDA4VM (8 TOPS) ran the same model in 13.76 ms. Source: `beagley-ai/bench/zoo/clocks-2026-11-04.log`, `beagley-ai/bench/zoo/zoo_tidl.log`.

## Video decode and encode

### `ffmpeg -c:v h264_v4l2m2m` encode never finishes; `dmesg` prints `wave5_vpu_firmware_command_queue_error_check: result not ready: 0x800`

Use GStreamer for hardware encode: `v4l2h264enc` ran at 110.1 fps on a raw 1088p file. FFmpeg's `h264_v4l2m2m` encoder did not finish in over 100 s, and on a second try waited in `poll` for over 3.5 minutes, ignored `timeout`'s SIGTERM and wrote 48 bytes; `kill -9` ends it and the codec still works afterwards. The cause is in the FFmpeg wrapper for the Wave5 driver. Source: `beagley-ai/bench/video/ffmpeg-encode-hang-dmesg.log`, `beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`.

### FFmpeg hardware decode gives 3 frames and then stops when the output is scaled and piped

Decode with GStreamer (`v4l2h264dec`) when the frames go to a program. `ffmpeg -c:v h264_v4l2m2m -i clip.h264 -f null -` decodes the whole clip (1.1 s for 300 frames at 1280x768), but with `-vf scale=224:224 -pix_fmt rgb24 -f rawvideo -` it delivered 441 kB (3 frames of 224x224x3) and then waited about 20 s with no error text. Source: `beagley-ai/bench/seam/run-2026-11-03.log`.

### GStreamer `v4l2h264dec ! videoconvert` to a pipe runs at 6 fps, or seems to hang

Scale the decoded frame before converting it: `v4l2h264dec ! videoscale n-threads=4 ! video/x-raw,width=224,height=224 ! videoconvert ! video/x-raw,format=RGB`. That ran 300 frames of the 1280x768 clip in 3.92 s (76.5 fps, 5 of 5 runs), and the seam app then ran at 61.3 fps with the classifier on the C7x. The other order, `videoconvert` on the full frame first, ran at 6.5 fps: the likely cause is that the CPU reads every pixel of the decoder's output buffers and those reads are slow (suspected; not measured on its own). At that rate 100 frames plus a model load overran the 90 s timeouts, which is what the earlier "failed" runs were. Leave `capture-io-mode` at its default and do not set `n-threads` on `videoconvert` after the decoder: both crash `gst-launch-1.0` with `Caught SIGSEGV`, after which it waits for a debugger instead of exiting. Source: `beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`.

### Two video decodes at once, and then every decode hangs until reboot (`lsmod` shows `wave5` in use, a `qtdemux` thread in `D` state in `wave5_vpu_wait_interrupt`)

Start the decoders at least 1 s apart, and reboot (`sudo reboot`, back in about 45 s) when a decode has produced nothing for several seconds. Two `gst-launch-1.0 ... v4l2h264dec` started at the same instant left one decoder stuck in 3 of 36 tries, with no kill involved; started 1 s apart it did not happen in 85 pairs, but with three decoders one stream still stuck once in 5 sets. Killing one decoder with SIGINT or SIGKILL did not wedge the driver. The upstream fix for a suspected cause, "media: chips-media: wave5: ack the interrupt after dispatching it" (in TI's `ti-linux-6.12.y` as 25aacbc8cd30), did not fix it here: a `wave5.ko` built for 6.12.33 with that change (ported by hand, TI's diff does not apply to this older handler) still wedged in 4 of 36 simultaneous starts, against 3 of 11 for an unpatched build of the same tree, so a newer TI kernel with that commit is not a proven fix either; the 1 s gap is the only measure that worked. Throughput with the workaround: 31.5, 27.5 and 24.2 fps per stream for 2, 3 and 4 simultaneous 1080p30 streams (3 runs each), so only two stay at real time; the patched module gave the same numbers. Source: `beagley-ai/wave5-limits/README.md`, `beagley-ai/wave5-limits/logs/`.

### `dmesg` prints `wave5_vpu_firmware_command_queue_error_check: result not ready: 0x800`

Ignore it on its own: the driver prints it once at the end of every decode, including runs that finish with every frame. Source: `beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`.

### Decode and encode chained run at 35 fps though each alone runs above 100

Give the encoder the decoder's buffers: `v4l2h264dec ! v4l2h264enc output-io-mode=dmabuf-import`. That transcoded 600 frames at 1920x1088 in 4.44 s (135.1 fps, 3 of 3 runs) against 17.09 s (35.1 fps) with the default, which copies every frame through the CPU. Source: `beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`.

## GPU compute (OpenCL)

### `fatal error: omp.h: No such file or directory`, or `cannot read spec file 'libgomp.spec'` with `-fopenmp`

The image has `libgomp.so.1` but no OpenMP header and no spec file. Copy `omp.h` from gcc 12 into a folder `omp/` (for example `docker run --rm -v "$PWD/omp:/o" gcc:12 sh -c 'cp "$(gcc -print-file-name=include)/omp.h" /o/'`, not run here; the run copied it from a gcc 12 container layer on the board), write `omp/libgomp.spec` with the one line `*link_gomp: -l:libgomp.so.1`, and compile with `-B omp -I omp`. Without OpenMP, Eigen's matrix multiply runs on one core. Source: `beagley-ai/gpu-compute/run.sh`, `beagley-ai/gpu-compute/README.md`.

### `cannot find -lOpenCL`

Link with `-l:libOpenCL.so.1`: the image installs only the versioned library. Source: `beagley-ai/gpu-compute/run.sh`.

### An fp16 OpenCL kernel returns garbage after `vload4` and `vstore4` on `half` (max abs error 50.1, equal to the largest value)

Replace the two calls with a pointer cast to `half4`: the same kernel then returned the right answer (error 0.045). The cause was not isolated; it looks like a driver or compiler fault on `vload4` for half. Source: `beagley-ai/gpu-compute/logs/first-pass-half-gemmv-bug.log`, `beagley-ai/gpu-compute/logs/gemm-conv-xfer.log`.

### Reading a result back from the GPU runs at 0.1 GB/s

Nothing found that fixes it: `clEnqueueReadBuffer` 100 MB/s, map plus `memcpy` 106, `CL_MEM_ALLOC_HOST_PTR` 106, `CL_MEM_USE_HOST_PTR` 94, NEON loads 47, against 1,226 for a plain `memcpy` (3 runs each, data checked after a GPU write). Mapping takes 0.2 ms, so the slow part is the CPU reading the mapped memory. Keep results on the GPU, or read back small outputs. `cl_img_cached_allocations` was not tried. Source: `beagley-ai/gpu-compute/logs/readback-variants-2026-12-20.csv`.

### Build and run time: the FFT benchmark compiles for minutes

Compiling `bench_fft.cpp` (VkFFT) on the board took about 5 minutes; start it in the background. Source: `beagley-ai/gpu-compute/run.sh`, `beagley-ai/gpu-compute/README.md`.

### There is no OpenBLAS in `opkg`

The image's package list has no OpenBLAS (the error text was not saved). Use Eigen's own matrix multiply as the CPU reference (13.9 GFLOPS at 1024 x 1024 with OpenMP on four cores). Source: `beagley-ai/gpu-compute/README.md`.

### Can I run llama.cpp with Vulkan on the BeagleY-AI's GPU?

Not safely as tried: run it on the Arm cores. A GPU run left the board unreachable until it was power-cycled. llama.cpp 7b4e98e2c with TI's GPU driver 24.2 and a 0.5B Q4_0 model, three runs, one each:

- CPU: finished, 10.48 tokens/s generated.
- GPU, default settings: `Failed to allocate pinned memory`, then `compute pipeline creation failed ... ErrorUnknown`, and a core dump (exit 134).
- GPU with flash attention off (`-fa off`): the output ends at `load the model`. The board then stopped answering `ssh` for at least 50 minutes, though it still answered ping.

No kernel log survived, so driver fault, out of memory and other causes are all open (`docs/research/forum-queue/evidence/2026-12-31-llamacpp-vulkan-rogue/how.md`).

## The USB webcam, the camera demo and power

### The webcam drops off USB: `Non-zero status (-71) in video completion handler`, then `USB disconnect`

Power the board from a 5 V 3 A USB-C supply (BeagleBoard's requirement; it has no USB-PD and warns against unpowered hubs) and if the camera still drops, give it a powered USB hub (Insta360 lists the Link 2 Pro at 5 V 1 A); on a rated 5 V 3 A supply it held on the board's own hub in five 60 s starts. On a board fed from a hub port, the Insta360 Link 2 Pro dropped off at 1080p 7 of 7 times (MJPEG and H.264, with USB autosuspend off too) and after a gimbal move; 720p held 3 of 3 with the board idle but dropped once the board ran a Frigate container, and so did a microphone recording. It comes back about 5 s later with pan, tilt and zoom reset. Software settings did not change it; that it is the supply is the likely cause, not measured (no meter on the port). Source: `beagley-ai/bench/camera-usb-drops-2026-11-03.log`.

### Apps cannot find `/dev/video-usb-cam0` after the webcam is plugged in

TI's `setup_cameras.sh` makes that name only at boot. Install the udev rule from a Mac with `beagley-ai/tools/camera/setup.sh <board address>`: it names the first UVC camera `/dev/video-usb-cam0` on every plug-in and sets its mains frequency to 60 Hz. Source: `beagley-ai/tools/camera/99-usb-cam.rules`.

### TI's Edge AI app runs at 1 fps with `c7x_1: 0%`; its log says `SOC env var not specified. Defaulting target to arm`

Set `SOC=j722s` before starting `app_edgeai.py`. A login shell sets it from `/etc/profile`; a command run as `ssh root@<board> "..."` does not, and the app then runs the model on the Arm cores (737 to 809 ms a frame, 1.3 fps) and decodes in software. With `SOC` set, the people-count demo ran at 30.0 fps with the C7x 27 percent busy. `beagley-ai/bench/camdetect/board_start.sh` sets it. Also start the app with `-n` when it has no terminal (`_curses.error: setupterm: could not find terminal`). Source: `beagley-ai/bench/camdetect/clip-run-2026-11-04.log`.

### TI's detection demo crashes: `IndexError: index 5 is out of bounds for axis 1 with size 1` in `post_process.py`

Apply `beagley-ai/bench/camdetect/people_count.patch`: `np.squeeze` in `PostProcessDetection` also removes the box axis when a frame holds exactly one detection. The patch reshapes each output to one row per detection. Source: `beagley-ai/bench/camdetect/clip-run-2026-11-04.log`.

### The board drops off Ethernet and reboots a few seconds after TI's camera demo starts

Power the board from a rated 5 V 3 A USB-C supply and start the demo again. On a wall supply of unread rating, 4 of 5 starts ended with the board off the network and rebooting 5 to 15 s in (the fifth hung with an empty log; the first start streamed 29.9 fps for 5 s). On a rated 5 V 3 A supply, 5 of 5 starts held 60 s at 28.0 to 29.4 fps and the board stayed up. The cause is suspected to be the supply, not measured: the board has no console, no power meter and keeps no log. The boot log also prints `tps65219 2-0030: Error IRQ trap undervoltage for LDO2` and `BUCK2`, on the rated supply as well, with no reboot after them. Source: `beagley-ai/bench/camera-power/probe-2026-11-05.log`, `beagley-ai/bench/camera-power/e294-five-starts-2026-11-07.log`, `beagley-ai/bench/camera-power/supply-check-2026-11-07.log`.

### How do I check that my USB-C supply is 5 V 3 A?

Read the output line on the supply's label (for example `5V 3A`, or `5V 3A` among several USB-PD steps) and use a supply with a single output, since many dual-port chargers drop each port to 1.5 A when both are in use. The board has no USB-PD, so it needs a supply that offers 5 V at 3 A without negotiating. Nothing on the board reports the supply's rating; `dmesg | grep tps65219` shows undervoltage lines, which do not name the supply behind them. For the 2026-11-07 runs the supply's rating is the bench owner's statement; the label was not photographed.

### TI's people-count demo shows a count of 0 with a person in the room

Aim the camera at the person and check the stream's picture first. In the 2026-11-07 runs the Insta360 Link 2 Pro faced the bench, so the on-screen count was 0 while the detector ran at 28.0 to 29.4 fps; no person has been counted with this camera yet. Save a frame (`beagley-ai/bench/camdetect/grab_stream.py`) to see what the camera sees. Source: `beagley-ai/bench/camera-power/camera-frame-e294-start1-2026-11-07.jpg`.

### Do I need a powered USB hub for the webcam?

Not on a rated 5 V 3 A supply at 720p: the Insta360 Link 2 Pro on the board's own USB hub did not drop in five 60 s starts of TI's camera demo, or in a 60 s run of Pop the bubbles. The earlier advice came from a board fed through a USB hub port, where the camera dropped at 1080p and under load (see the entry on the webcam dropping off USB with `-71`). Try the board's own hub first on a rated supply; add a powered hub if the camera still drops. Source: `beagley-ai/bench/camera-power/e294-five-starts-2026-11-07.log`, `beagley-ai/bench/camera-power/p63-browser-60s-2026-11-07.log`.

### The camera demo's start script prints `STREAM FAILED`

Run `pkill -f server.js` on the board, then start again. A `node server.js` left from an earlier start keeps port 8081, and the start script's own `pkill` pattern (`remote_streaming/server.js`) does not match that command line. Source: `beagley-ai/bench/camdetect/board_start.sh`.

## Containers, programs and the operating system

### Pi-hole starts but DNS queries time out: `failed to create listening socket for port 53: Address in use`

`systemd-resolved` holds 127.0.0.53:53. Start the container with `FTLCONF_dns_listeningMode=BIND` and `dns.interface=eth0`; `dig @<board address> doubleclick.net` then answered `0.0.0.0`. Source: `beagley-ai/bench/docker/pihole-attempt1-LOCAL-mode-failed.log`, `beagley-ai/bench/docker/pihole.log`.

### The board reads 80 to 87 degrees C during long runs

The 4-pin fan connector was empty. Fit a fan for runs longer than a few minutes. No run was made with a fan and throttling was not checked, so any number here may be low. No temperature log was kept; the readings were taken by hand during the runs.

### `cannot find -lc` when linking with `-static`

The image has no `libc.a`. Link dynamically; the stripped portable app is 66.1 kB. Source: `beagley-ai/bench/portability/three-ways-run.log`.

### A program dies with `Illegal instruction`

The Cortex-A53 has no ARMv8.1 atomics. Preload the trap library from `am62l-evm/steam/lse_trap/` (built on this board with `gcc -O2 -march=armv8-a -mno-outline-atomics -fPIC -shared -o lse_trap.so lse_trap.c -ldl`; its two tests print PASS). Source: `beagley-ai/bench/portability/lse-trap-run.log`.

### `/dev/kvm` and `/dev/fb0` do not exist

The stock kernel is built without KVM (`# CONFIG_KVM is not set`), so a virtual machine needs a rebuilt kernel; Android's binder and `binfmt_misc` are off as well. `/dev/fb0` appears only when a display is attached: the kernel has framebuffer emulation on top of DRM (`CONFIG_DRM_FBDEV_EMULATION=y`, `tidss`), and no display was attached in any run, so only `/dev/dri/card0` exists. Source: `beagley-ai/bench/portability/os-survey.log`.

## Frigate

### Frigate's `nginx` exits with `bind() to 0.0.0.0:5000 failed (98: Address already in use)`

Move your own service off port 5000: Frigate's nginx takes it when the container uses host networking. The detection server in `beagley-ai/frigate/` listens on 5100. Source: `beagley-ai/frigate/README.md`.

### Frigate shows `detection_fps` 0.0 and the detector never gets a request

Frigate's motion detector is still calibrating, and it only sends regions to the detector when it is not. It leaves calibration when a frame has under 5 percent changed area and 4 or fewer motion boxes, so a busy or moving scene never does. Set `motion.threshold: 100` and `contour_area: 600` for such a clip (a fixed camera does not need it). Source: `beagley-ai/frigate/logs/tidl-c7x-clip.log`, `frigate/motion/improved_motion.py` at v0.18.2.

### Frigate logs `Error calling deepstack API: ... Read timed out`

The model takes longer than `api_timeout` (0.5 s in the sample config). The Arm-core model took 648 ms; set `api_timeout: 3.0`. Source: `beagley-ai/frigate/logs/onnx-a53-clip.log`.

### Frigate's camera input dies: `Error during demuxing: No such device`

Start the container with `-v /dev:/dev` so it sees the camera, and run it on a rated 5 V 3 A supply: the webcam dropping off USB is the likely cause (the same as the `-71` webcam entry, not isolated here). The webcam dropped off USB (`-71`, then `USB disconnect`) within seconds of Frigate's ffmpeg opening it at 1280x720 MJPEG, in 2 of 2 tries on the board's earlier power setup (2026-11-03); with `docker run --device` the container's device file then stays stale. On a rated 5 V 3 A supply, Frigate read the same webcam for 130 s at 59.71 ms per detection (2026-11-07). Source: `beagley-ai/frigate/logs/webcam-run.log`, `data/results/beagley-ai.csv` (`frigate-deepstack-yolox-nano-416-c7x-usb-webcam`).

Running Zephyr on the MCU R5F (build errors, no `rpmsg-echo` channel, `No such device`, error -19): see the R5F entries in the [AM67A family FAQ](../portability/families/am67a/FAQ.md).

## Voice assistant

Wake word, Whisper and Piper as Wyoming containers. Page: `beagley-ai/voice-assistant/README.md`; logs in `beagley-ai/voice-assistant/logs/`. Checked 2026-11-14.

### `github.com/rhasspy/piper` is read-only, and the Piper install steps fail

Use `OHF-Voice/piper1-gpl` (Piper 1.8, GPL-3.0) and `OHF-Voice/wyoming-piper`. The old repository was archived on 2025-08-26. The Docker Hub image `rhasspy/wyoming-piper` is built from the new one and has an arm64 build; it ran here.

### The wake word server detects only every other clip, or nothing, when I send audio fast

Send the audio at real time and add 1.5 s of silence after the clip. The server's 2 s refractory time runs on its own clock, not on audio time, and it loads its models after the connection opens and stops at the end of audio. `wy.wake_stream` in `beagley-ai/voice-assistant/wy.py` does the pacing.

### At `--threshold 0.9` the wake word server misses clips that the offline check scores above 0.9

Use `--threshold 0.5`. The server's scores came out lower than the offline TFLite check; the cause was not found. The cost of 0.5 is more false triggers: "Hey sporty" and "Hey sparks" fired it in the near-miss set.

### Whisper takes about 4 s to answer a two-second question

Nothing to fix at this size: the cost is the same for a 0.8 s and a 2.3 s question (4.0 to 5.5 s, median 4.4 s). Measured for faster-whisper tiny int8 on the four A53 cores; beam size 1 made no difference. An earlier whisper.cpp tiny.en server was faster on an 11 s clip (0.35 x real time); a Wyoming wrapper around it was not tried.

### The wake word fires on "Hey sporty", "Hey sparks" or "Hey Starkey"

Raise the threshold, at the cost of missed clips, or train with more near-miss and real recordings. `hey_sparky.tflite` was trained on synthetic voices only; 5 of 95 near-miss clips fired it at 0.5, and on openWakeWord's validation set it gives 21.7 false triggers an hour at 0.5 (10.8 at 0.9). At 0.9 the server also missed clips the offline check scores above 0.9.

### The first wake word detection arrives about 2 s late, and two streams make the server fall behind

Keep one connection open and send one stream. On a fresh connection the server loads its models first. One stream uses 0.55 of a core; two reach 0.98 and the container stayed near 99 percent CPU for minutes after a 4-stream test.

### The first Piper run is 1.3 times real time, then 0.7 to 0.84

Wait for the other containers to finish starting, then rerun. Whisper and the wake word container were starting at the same time on the first run.

### Does the voice assistant work in a real room with a real microphone?

Not tested. No microphone or speaker was on the board, so real rooms and real voices are untested; the next step is a USB microphone and speaker. Whisper accuracy was not scored (no word error rate saved). One run saw detections 0.04 to 0.06 s after the audio and caught only 3 of 10 clips (`logs/wake-lag-2026-11-14.log`); do not rely on it. A clip sent at once gets no detection, as in the entry above on every other clip.

## Raspberry Pi self-hosting projects

Eleven projects from the Pi world, run in Docker. Page: `beagley-ai/pi-projects/README.md`; logs in `beagley-ai/pi-projects/logs/`. Checked 2026-11-14.

### wg-easy exits at start: `Cannot find device "wg0"` or `Unknown device type`

The image's kernel has no WireGuard module (`CONFIG_WIREGUARD is not set`). Run it in userspace: `WG_QUICK_USERSPACE_IMPLEMENTATION=wireguard-go`, `WG_I_PREFER_BUGGY_USERSPACE_TO_POLISHED_KERNEL_MODULE=1`, `--device /dev/net/tun` and `DISABLE_IPV6=true` (the kernel has no IPv6 NAT: `ip6tables ... can't initialize ip6tables table 'nat'`). A client with `::/0` in `AllowedIPs` fails with `RTNETLINK answers: Not supported`; limit it to the tunnel network. A route-everything client was not run.

### Uptime Kuma 2 answers `{"type":"setup-database"}` and has no socket.io

Send `POST /setup-database` with `{"dbConfig":{"type":"sqlite"}}` (the browser wizard does the same). Version 2 asks for a database before anything else. Its socket handlers start a few seconds after the socket opens, so wait 4 s before `setup` and `login`.

### OctoPrint returns `403` with an API key I put in `/octoprint/config.yaml`

Put it at `/octoprint/octoprint/config.yaml`. The image's data folder is `/octoprint/octoprint/`.

### MagicMirror returns 404 for `/modules/default/clock/clock.js`

Use `/defaultmodules/clock/clock.js`. Version 2.38 serves the default modules there. For remote access set `address: "0.0.0.0"` and `ipWhitelist: []` in the config, and keep the whitelist to your network for anything that stays up.

### AdGuard Home: a custom rule on `frl-blocked.test` did not change the answer

Use a rule on a normal name: a rule on `example.org` changed the answer to 0.0.0.0. No cause was found for the `.test` name.

### Mopidy: port 6600 refuses connections

The MPD front end is not installed. The container was built from Debian's `mopidy` package (no official image) without `mopidy-mpd`; the web port answered and a track was added over JSON-RPC.

### Node-RED or MagicMirror answers anyone on the network

Set Node-RED's `adminAuth` in `settings.js`, keep MagicMirror's `ipWhitelist` to your own network, and publish ports on one interface (`-p <address>:<port>:<port>`). The bench runs used first-start defaults: the Node-RED editor needed no login and MagicMirror ran with an empty `ipWhitelist`. Do not expose these ports to the internet.

### AdGuard Home on port 53 on this board

Publish the DNS port on the board's own address, not on all addresses. The image's resolver holds `127.0.0.53:53`. Plain `-p 53:53` was not tried. See the Pi-hole entry for the same conflict.

### Which Raspberry Pi projects were not tested on the BeagleY-AI, and how long do first starts take?

 Not tested: a browser rendering any UI, Jellyfin media or transcoding, a printer, MagicMirror on a screen, Syncthing between two devices, Nextcloud with a real database, a WireGuard client outside the board, WireGuard speed. First starts are slow: Nextcloud takes 134 s because it installs itself, the Mopidy container build took 273 s (no official image), and Uptime Kuma 2's user setup waits up to two minutes because the bcrypt hash is slow on the A53 cores. The stock wg-easy fallback prints `Unable to access interface: Protocol not supported` because the kernel has no WireGuard.

## Raspberry Pi libraries

Raspberry Pi scripts (`RPi.GPIO`, `gpiozero`, Blinka) on this board. The fix for the first four entries is the shim in `portability/pi-compat/shim`; put it first on `PYTHONPATH` as `portability/pi-compat/README.md` shows. Checked 2026-11-13 with TI.GPIO 2.1.0, gpiozero 2.0.1 and Adafruit Blinka 10.2.0. Logs are in `beagley-ai/bench/pi-compat/`.

### `gpiozero.exc.PinUnknownPi: unable to locate Pi revision in /proc/device-tree or /proc/cpuinfo`

Put `portability/pi-compat/shim` first on `PYTHONPATH`: its `sitecustomize.py` answers a Pi 4B revision (c03111) and selects the `rpigpio` pin factory. gpiozero looks for a Pi revision and this board has none. All 4 gpiozero cases failed without the shim and passed with it. Source: `beagley-ai/bench/pi-compat/library-suite-stock-2026-11-13.log`, `library-suite-shim-2026-11-13.log`.

### `NotImplementedError: Board not supported BEAGLEY_AI.`

Use the shim: its `board.py` defines the Pi pin names (`D2` to `D27`, `SDA`, `SCL` and the SPI and UART names) and points `busio.I2C` at `/dev/i2c-1`. Blinka's `import board` detects the board and has no file for it. Both Blinka cases (`digitalio` output, `busio.I2C` open) failed without the shim and passed with it. Source: `beagley-ai/bench/pi-compat/library-suite-stock-2026-11-13.log`.

### gpiozero edge callbacks fail: TI.GPIO rejects bouncetime 0 (no debounce)

Use the shim: it passes a 1 ms debounce when a script gives none. gpiozero edge callbacks give no debounce time, which `RPi.GPIO` accepts and TI.GPIO 2.1.0 rejects. Debounce means ignoring contact bounce for a set time after an edge. The shim's docstring records that TI.GPIO rejects it; the exact error text was not saved, so it is not quoted here. Source: `portability/pi-compat/shim/RPi/GPIO/__init__.py`.

### `gpiozero` `Button` raises a `TypeError` in `gpio_function`

Use the shim, which defines `gpio_function`. The shim's comment says TI.GPIO 2.1.0 calls its own channel-state dictionary as a function. The full `TypeError` text was not saved and the TI.GPIO line was not looked up again, so the cause is unconfirmed. Source: `portability/pi-compat/shim/RPi/GPIO/__init__.py`.

### `RPi.GPIO` moves the wrong header line for BCM 7, 16, 22 or 24

Use the shim, which rebuilds the pin table from the kernel's line names. Without it 22 of 26 BCM numbers reach the right header line (BCM is the Pi's GPIO numbering); with it 26 of 26. TI.GPIO's table is for TI's EVM (evaluation board), not the BeagleY-AI. Source: `beagley-ai/bench/pi-compat/rpigpio-map-stock-2026-11-13.log`, `rpigpio-map-shim-2026-11-13.log`.

### A header I2C scan fails with `errno 110` (ETIMEDOUT) after about 1 s instead of a NACK

Nothing was found that fixes it. With nothing attached, the `/dev/i2c-1` test of an absent address returned `AssertionError: errno 110 after 1041 ms (a NACK is errno 6)` (1,026 ms with the shim). The heading is the test's own message; the error text a user's script prints was not saved. A NACK (errno 6, ENXIO) is the normal answer from an absent address: a NACK means no device acknowledged its address; a Pi script that scans the bus expects it. One guess is that a bus with no pull-up resistors reads as busy. That guess is untested; attach an I2C breakout to pin 3, pin 5, pin 1 and pin 6 and run the case again. Source: `beagley-ai/bench/pi-compat/library-suite-stock-2026-11-13.log`, `library-suite-shim-2026-11-13.log`.

### `AssertionError: no /dev/spidev0.0 (SPI is off in the stock device tree)`

The heading is the test's own message; the error text a user's script prints was not saved. Use the overlay `portability/pi-compat/boards/beagley-ai/beagley-pi-spi0.dtso` (steps and undo in `portability/pi-compat/README.md`). Booted, it creates `/dev/spidev1.0`, not `spidev0.0`, so a Pi script needs its device path changed. The stock device tree does not enable SPI on the header. Source: `beagley-ai/bench/pi-compat/library-suite-stock-2026-11-13.log`, `spi-nojumper-2026-11-13.log`.

### `AssertionError: no /sys/class/gpio (CONFIG_GPIO_SYSFS is off)` and `no /sys/bus/w1 (no w1-gpio driver)`

Use libgpiod (the `/dev/gpiochipN` interface) instead of `/sys/class/gpio`. The kernel on this image has `GPIO_SYSFS` and `W1_MASTER_GPIO` not set (`kernel-config-2026-11-13.txt`), so legacy GPIO numbering and DS18B20 1-Wire sensors have no kernel support. A new kernel build would be needed for 1-Wire. Source: `beagley-ai/bench/pi-compat/library-suite-stock-2026-11-13.log`, `kernel-config-2026-11-13.txt`.

### A Pi HAT's chip has no driver: `pcf8523-rtc RTC_DRV_PCF8523 not-set`

A HAT whose chip needs a kernel driver the image lacks will not work from Python alone; no overlay or shim supplies a driver. The kernel config shows `pcf8523-rtc RTC_DRV_PCF8523 not-set` (RTC means real-time clock), `pcm5102a SND_SOC_PCM5102A not-set` and `pcm512x-i2c SND_SOC_PCM512x_I2C not-set` (DAC means digital-to-analog converter; these are the HiFiBerry DAC chips), `mcp251x CAN_MCP251X not-set` (the `mcp251xfd CAN_MCP251XFD m` driver is present) and `sc16is7xx SERIAL_SC16IS7XX not-set`. `portability/pi-compat/README.md` lists the rest. Libraries that talk through `i2c-dev` and `spidev` (both present) do not need these drivers. Building the missing modules needs the matching kernel source, which was not checked. Why the image leaves them out is not recorded. Source: `beagley-ai/bench/pi-compat/kernel-config-2026-11-13.txt`.

### Overlays cannot load at run time: `OF_overlay OF_OVERLAY not-set`

Add the overlay file to `/boot/dtb/ti/`, put its name in `name_overlays` in `/run/media/BOOT-mmcblk1p1/uEnv.txt` and reboot. The kernel config shows `OF_overlay OF_OVERLAY not-set` and `OF_configfs OF_CONFIGFS not-set`, so there is no configfs interface (a kernel interface that creates kernel objects from files) to load an overlay on a running system. The cause is the image's kernel configuration. Steps and undo are in `portability/pi-compat/README.md`. Source: `beagley-ai/bench/pi-compat/kernel-config-2026-11-13.txt`.

### BeagleBoard's `spi0-1cs` and `spi0-2cs` overlays will not load: `spi-gpio SPI_GPIO not-set`

Use `portability/pi-compat/boards/beagley-ai/beagley-pi-spi0.dtso` instead, which turns on the SoC's own SPI controller. The two BeagleBoard overlays use the bit-banged `spi-gpio` node, and the kernel config shows `spi-gpio SPI_GPIO not-set`. That the overlays fail to load was concluded from the config; no run of them was saved. Source: `beagley-ai/bench/pi-compat/kernel-config-2026-11-13.txt`.

### A PWM period of 1 s or more is rejected: `Invalid argument`, `Numerical result out of range`

Keep the period under 1 s (1,000,000,000 ns). Writing 1,000,000,000 to the period file returned `period_err='Invalid argument'`, and 4,000,000,000 returned `period_err='Numerical result out of range'`; the read-back then showed `period=0`. The same log shows periods from 1 ns to 100,000,000 ns and a duty above the period accepted with an empty error, and each read-back returns the value written, so a read-back that echoes the written value proves nothing about the pin; period and duty accuracy were not measured. The cause of the 1 s limit was not looked up. Source: `beagley-ai/bench/pi-compat/pwm-pwmchip1-2026-11-13.log`.

<!-- recovery:start -->
## When the board stops answering

Checked 2026-12-31. Before flashing a risky image, run `python3 tools/preflight_image.py <board id> <image.out>`. Narrative and commands: `docs/remote-board-recovery.md`.

How it locks up:

- A model load on the C7x never returns and later model loads hang too; seen once (`beagley-ai/FAQ.md`, 2026-11-03)
- ffmpeg h264_v4l2m2m encode does not finish and ignores SIGTERM; kill -9 ends it and the codec still works (`beagley-ai/bench/video/ffmpeg-encode-hang-dmesg.log`, `beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`, `beagley-ai/FAQ.md`, 2026-11-03)
- gst-launch-1.0 prints 'Caught SIGSEGV' and waits instead of exiting when v4l2h264dec has capture-io-mode set or the videoconvert after it has n-threads; a pipeline that converts before it scales runs at 6.5 fps and looks hung (`beagley-ai/bench/video/wave5-pipe-fix-2026-11-03.log`, `beagley-ai/bench/seam/v4l2-after-reboot.log`, `beagley-ai/FAQ.md`, 2026-11-03)
- The USB webcam drops off USB (-71, then disconnect) at 1080p or on a gimbal move, and returns about 5 s later with its aim reset; 7 drops in 35 min (`beagley-ai/bench/camera-usb-drops-2026-11-03.log`, 2026-11-03)
- Killing app_edgeai.py with pkill while it read an RTSP stream left it in uninterruptible sleep inside the Wave5 decoder release; dmesg showed 'wave5_vpu_firmware_command_queue_error_check: result not ready' and the next start failed with 'Error pulling tensor from GST Pipeline'; stopping with SIGINT and waiting 6 s did not hang (`beagley-ai/bench/camera-lan/results-2026-11-08.log`, 2026-11-08)
- Two simultaneous v4l2h264dec decodes leave one Wave5 decoder stuck (a thread in D state in wave5_vpu_wait_interrupt, driver use count never drops, every later decode hangs) in about 1 of 12 starts; no kill needed; starting them 1 s apart avoids it for two streams, not reliably for three; reboot clears it (`beagley-ai/wave5-limits/README.md`, `beagley-ai/wave5-limits/logs/hammer-n2-sync-boot2.log`, 2026-12-20)
- A llama.cpp Vulkan run on the GPU with -fa off left the board unreachable by ssh for at least 50 minutes, ping still answering; no kernel log survived, cause unknown; seen once (`docs/research/forum-queue/evidence/2026-12-31-llamacpp-vulkan-rogue/how.md`, 2026-12-31)

Find the state, then use its proven methods, remote first. Remote means the Mac does it with the board in place; hands means a person unplugs, presses or moves something.

| Method | Remote or hands | Status | Evidence |
|---|---|---|---|
| Reboot over ssh (`reboot`); the board answered ssh again about 45 s later (after a Wave5 decode failure the reboot cleared it; a hung C7x was cleared this way once and that hang was not logged; the Wave5 pipelines recover when the process is killed) | remote | proven | `beagley-ai/bench/seam/v4l2-after-reboot.log`, 2026-11-03 |
| Unplug and replug the USB-C power cable when ssh no longer answers (brought the board back after the GPU hang of 2026-12-31) | hands | proven | `beagley-ai/FAQ.md`, `docs/research/forum-queue/evidence/2026-12-31-llamacpp-vulkan-rogue/how.md`, 2026-12-31 |

<!-- recovery:end -->
