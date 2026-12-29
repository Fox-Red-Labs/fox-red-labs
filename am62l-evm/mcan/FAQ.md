# TMDS62LEVM (AM62L) MCAN and SocketCAN: errors, causes and fixes

Problems and surprises from the MCAN run of 2026-12-21 on a TMDS62LEVM with Linux 6.18.38-ti-kvm. Each answer starts with the fix and quotes the text. Cause tags: Setup or handling; Tool or docs; Third-party behavior (Linux, drivers); Chip limit; Unknown. Notes for an assistant: [AGENTS.md](AGENTS.md). Terms: [vocab](../../docs/vocab.md).

### There is no `can0`: `ip -d link show type can` prints nothing and `ls /sys/class/net` shows only `eth0 eth1 docker0 lo`. What now?

Apply TI's overlay for one boot with `mcan_boot.sh`. The stock device tree has no CAN node (`find /proc/device-tree -name 'can@*'` finds nothing) although `modprobe m_can_platform` succeeds, because the driver is built as a module (`CONFIG_CAN_M_CAN_PLATFORM=m`). The overlay is already on the card as `/boot/dtb/ti/k3-am62l3-evm-mcan.dtbo`. (TI leaves it off by default). Log: `logs/probe.txt`.

### I applied the overlay and `can1` and `can2` are gone.

They were renamed: `can1` (`20701000.can`, MCAN0) is `main_mcan0` and `can2` (`20711000.can`, MCAN1) is `main_mcan1`; `can0` (`20721000.can`, MCAN2) keeps its name. `ls /sys/class/net` shows the new names. (udev). Log: `logs/after-overlay.txt`, `mcan_runs.sh`.

### `Error: CAN data bitrate 8000000 bps surpasses transceiver capabilities of 5000000 bps.`

Use a data rate of 5,000,000 or less. The overlay declares each phy as `ti,tcan1042` with `max-bitrate = <5000000>` and the kernel checks the request against it, so 8 Mbit/s data is refused for all three interfaces. Whether the controller itself would run at 8 Mbit/s with a different phy node was not tried. After that error the interface stays down: a script that goes on sends into `OSError: [Errno 100] Network is down`. (set by the board overlay). Log: `logs/cantest-can0.txt`, section `8M data try`.

### My SocketCAN throughput test reports `lost` frames, but `ip -s link` shows RX packets equal to TX packets with 0 dropped. Is the hardware losing frames?

No, the test is. Two test bugs gave the same symptom here, and both showed 0 to 12 "lost" frames in some passes while the counters showed every frame received:

- The `ENOBUFS` path slept without reading the RX socket, so the socket's receive queue overflowed while the TX queue (10 frames) drained (`logs/cantest-can0-v1-sleepbug.txt`: lost 0, 0, 7, 0, 0, 9, 0, 2, 11 in the nine cells).
- The final drain stopped waiting after the first frame, so about ten frames still in the queue counted as lost (`logs/cantest-can0-v2-shortdrain.txt`: 0, 0, 12, 0, 0, 11, 0, 1, 11).

Fix: read the RX socket in the `ENOBUFS` path, and after the last send keep reading until nothing arrives for a short time (50 ms here). Raising `SO_RCVBUF` did not help, because `net.core.rmem_max` was already 4,194,304 (`logs/cantest-can0-rmem.txt`). With the fixed `cantest.py` lost was 0 in all 27 cells. Compare your count with `ip -s link` RX and TX packets before blaming the controller.

### Every frame arrives twice. Is that a duplicate?

Not an error. In loopback the driver echoes each frame to the sending socket and the controller's loopback copy comes back too, so `dup` equals `received` in every cell. Count unique sequence numbers. (SocketCAN echo). Log: `logs/cantest-can0.txt`.

### `sent` is less than the 20,000 I asked for.

`send()` raised `ENOBUFS` (the TX queue holds 10 frames) and `cantest.py` skips that frame rather than retrying it. The rate uses the frames that were sent and read back. 64 B without BRS sent about 18,700 of 20,000. Log: `logs/cantest-can0.txt`.

### Can I trust these rates for a real bus?

No. Loopback ran at the configured bit timing but never drove a TCAN1042, a header or a cable. A two-node run needs two wires and a 120 ohm termination to a second CAN node, and nobody has done it here.

### My 8-byte CAN FD test tops out near 9,000 frames/s on this board, about half the bus rate. Is it the controller?

No. If you send from a Python socket loop, use `cangen` instead: `cangen can0 -g 0 -p 10 -n 20000 -L 8 -f -b` reached 19,871 frames/s (median of 3) at 1 Mbit/s arbitration and 5 Mbit/s data in loopback, and about 19,500 with `candump can0 > /dev/null` running at the same time. The interrupt count was 1.00 per frame in every case, so it is not the limit; Python's 8-byte rate (8,985 median when repeated) is. Bit-counting the frame gives about 50 us, about 20,000 frames/s, not E381's 60 us. Do not take a rate from a script's wall time when the script sleeps around the sender (`mcan_limit.sh` sleeps 0.8 s for `candump`), and ignore a run whose wall time is far out of line with its CPU busy time (one run logged 2,142.6 s for 1.92 s of CPU: a clock step). Experiment: `docs/experiments/2026-12-22-am62l-mcan-8byte-limit.md`. Log: `logs/limit-2026-12-22.txt`.
