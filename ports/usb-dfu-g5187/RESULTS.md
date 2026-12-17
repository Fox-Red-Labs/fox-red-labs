# Results: USB DFU bootloader on the LP-MSPM0G5187

Measured 2026-12-14 with `dfu-util` 0.11, three runs of `host/dfu_proof.sh`, 26 checks each, 78 of 78 passed (`logs/dfu-proof-3runs.txt`). Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes; sizes in the tables are bytes. Times are wall seconds from `dfu-util` start to exit (it includes the 300 ms the bootloader waits before it resets), not the bus rate.

## Transfer time

| File | Bytes | Run 1 s | Run 2 s | Run 3 s | Log |
|---|---|---|---|---|---|
| app-v1.dfu download | 10080 | 1.17 | 1.17 | 1.17 | `logs/dfu-proof-3runs.txt` |
| app-v2.dfu download | 10064 | 1.17 | 1.18 | 1.17 | `logs/dfu-proof-3runs.txt` |
| app-v3.dfu download (payload 113600, trailer 16) | 113616 | 2.53 | 2.56 | 2.55 | `logs/dfu-proof-3runs.txt` |
| app-v3.dfu upload (`-U`) | 113616 | 6.35 | 6.37 | 6.38 | `logs/dfu-proof-3runs.txt` |

From the two download sizes, the added 101.1 kB took about 1.38 s, or 73 kB per second; the fixed part is about 1.1 s. The upload is 111.0 kB in about 6.4 s, 17 kB per second. The expectation was 30 to 80 kB per second for download (`EXPECTATION.txt`), so the download is inside it; the upload speed was not predicted and its cause was not investigated.

## Detach and enumeration

`dfu-util -e` on the running application, then the time until 0xCAFE:0x4011 is listed (25 ms polling of `ioreg`): 15 detaches, 0.56 to 0.78 s. Three more detach calls found the bootloader already running after an upload (0.02 s). Source: `logs/dfu-proof-3runs.txt`.

## Refusals and the interrupted download

| Test | dfu-util text | Bootloader after | Log |
|---|---|---|---|
| One payload byte flipped (file 10064) | `DFU state(10) = dfuERROR, status(7) = Programmed memory failed verification` | stays, 0x4011 | `logs/dfu-util-corrupt-run1.txt` (runs 2 and 3 alike) |
| File cut to 6144 | `DFU state(10) = dfuERROR, status(2) = File is for this device but fails some vendor-specific test` | stays, 0x4011 | `logs/dfu-util-trunc-run1.txt` (runs 2 and 3 alike) |
| dfu-util killed 0.8 s into the 113616 download | last progress line 60416 (run 1), 55296 (runs 2 and 3) bytes | stays, 0x4011; after a probe reset it is still the bootloader | `logs/dfu-util-interrupted-run1.txt`, `logs/ocd-reset-interrupted-run1.txt` |
| Full download of app-v1.dfu after the interruption | Download done | application v1 ticks on the serial port | `logs/dfu-util-recover-run1.txt` |

## Read-back

`dfu-util -U` of the 10080 image equals app-v1.dfu (`cmp`), and of the 113616 image equals app-v3.dfu, in all three runs (`logs/dfu-proof-3runs.txt`; raw `logs/dfu-util-upload-run1.txt`, `logs/dfu-util-upload-v3-run1.txt`).

## Board state

Backed up before the runs (main flash 128 kB, sha256 f09c5d6f9c4136a5; `logs/backup-before.txt` is the earlier backup, same hash), read twice and unchanged after 60 s. The first image was written with the probe (`logs/flash-host-runs.txt`). Restored afterwards with a read-back: main flash and NONMAIN hashes match the backup (`logs/restore-2.txt`, `logs/restore-compare-2.txt`). NONMAIN was never written.
