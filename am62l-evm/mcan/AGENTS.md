# TMDS62LEVM MCAN and SocketCAN: notes for an AI coding assistant

What MCAN does on the AM62L EVM under Linux 6.18.38-ti-kvm. Each line comes from a run; the log is in backticks. Errors: [FAQ](FAQ.md). Board notes: [AM62L AGENTS.md](../AGENTS.md).

- The stock image has no CAN device-tree node and no `can0`, but the driver is there (`CONFIG_CAN_M_CAN_PLATFORM=m`, modules load with no error). `logs/probe.txt`
- TI ships the fix on the card: `/boot/dtb/ti/k3-am62l3-evm-mcan.dtbo` enables MCAN0, MCAN1 and MCAN2, adds three `ti,tcan1042` phys with `max-bitrate` 5,000,000, sets `uart1` to disabled and holds the `UART1_FET_SEL` GPIO low. `logs/k3-am62l3-evm-mcan.dtbo`
- Apply it for one boot from U-Boot (`fdt resize 8192; fdt apply 0x89000000` after loading the stock dtb at `${fdtaddr}`); the card's boot files stay as they were. `mcan_boot.sh`, `logs/mcan-boot.log`
- After the overlay three `m_can device registered` lines appear, clock 80 MHz. `logs/after-overlay.txt`
- Names: `20701000.can` (MCAN0) becomes `main_mcan0`, `20711000.can` (MCAN1) becomes `main_mcan1`, `20721000.can` (MCAN2) stays `can0`. A script that loops over `can0 can1 can2` misses two. `logs/after-overlay.txt`, `mcan_runs.sh`
- MCAN2's pads are UART0 CTS and RTS, so the console TX and RX are not touched. `logs/k3-am62l3-evm-mcan.dtbo`
- `ip link set X type can bitrate 1000000 dbitrate 5000000 fd on loopback on` brings each interface to `ERROR-ACTIVE` with sample point 0.750 for both phases. `logs/cantest-can0.txt`
- Loopback frames 64 B with BRS: 6,225 (MCAN2), 6,093 (MCAN0), 6,055 (MCAN1) frames/s, median of 3. `logs/cantest-can0.txt`, `logs/cantest-main_mcan0.txt`, `logs/cantest-main_mcan1.txt`
- Loopback frames 8 B with BRS: 9,415, 9,318, 9,033 frames/s (the same order); 64 B without BRS: 1,511, 1,511, 1,512 frames/s. `logs/cantest-can0.txt`, `logs/cantest-main_mcan0.txt`, `logs/cantest-main_mcan1.txt`
- The 64 B no-BRS rate matches the bit time (all 560 data bits at 1 Mbit/s, about 660 us a frame): 12.4 s for about 18,700 frames, within 6 percent of the 1,600 estimate. `logs/cantest-can0.txt`
- The 8 B rate is not set by the bit time: about 106 us a frame measured against about 60 us on the wire, so the Linux path (Python sockets, one TX queue, interrupts) is the limit. This is an inference; no run separated them. `logs/cantest-can0.txt`
- Every frame reaches the RX socket twice, once as the driver's echo and once as the loopback copy, so `dup` equals `received`; count unique sequence numbers. `logs/cantest-can0.txt`
- Interface counters after all passes: RX packets = TX packets, 0 errors, 0 dropped, bus-errors and bus-off 0, on all three interfaces. They include the earlier passes too (counters are not reset by `down` and `up`). `logs/cantest-can0.txt`, `logs/cantest-main_mcan0.txt`, `logs/cantest-main_mcan1.txt`
- `send()` raises `ENOBUFS` when the 10-frame TX queue is full; the test skips that frame, so `sent` is below 20,000 in the long cases (about 18,700 for 64 B no BRS, 19,800 to 19,960 for 64 B BRS). `logs/cantest-can0.txt`
- A SocketCAN throughput test must keep reading the RX socket while it waits to send, and its final drain must wait until the queue is empty. The first two versions of `cantest.py` did not, and showed 0 to 12 lost frames per pass while the interface counters showed all frames received. `logs/cantest-can0-v1-sleepbug.txt`, `logs/cantest-can0-v2-shortdrain.txt`
- `net.core.rmem_max` is already 4,194,304 here, so raising the receive buffer was not the fix. `logs/cantest-can0-rmem.txt`
- `dbitrate 8000000` fails at `ip link set` with `CAN data bitrate 8000000 bps surpasses transceiver capabilities of 5000000 bps.`; the limit comes from the overlay's phy `max-bitrate`. Not tried with another overlay. `logs/cantest-can0.txt`
- Not tested: a real bus. Loopback needs no transceiver, so the TCAN1042 phys and the headers are untested. `README.md`
