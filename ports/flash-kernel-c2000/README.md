# Update a LAUNCHXL-F2800137 over its serial port from a Mac with TI's flash kernel

TI's SCI flash kernel for the F2800137 runs unchanged, and a 301-line Python host (pyserial only) drives it over the LaunchPad kit's USB serial port: erase, program, verify and run an application, with a checksum after every 128-word chunk. Status: partial. Applications A then B were written at 115200 baud and each read back identical through the debug probe (0 of 128k flash words differ). A flipped bit in a chunk was caught before the next chunk. The kernel was loaded into RAM through the probe each time; the ROM boot-mode path was **not** run.

| What | Number | Conditions | Source |
|---|---|---|---|
| Kernel build | No source change; 11627 words (22.7 kB) of RAM | C2000Ware 26.02.00.00 RAM settings; versions in `logs/toolchain.txt` | `logs/size.txt` |
| Update to application A | Erase, program and kernel verify NO_ERROR; read-back 0 of 128k words differ from the model | 1.9k flash words, 115200 baud, from TI's demo image | `logs/run1-appA-compare.txt` |
| Update A to B | The same; the serial port then prints `APP B version 2.0.0` | 115200 baud | `logs/run2-appB-serial.txt` |
| Corrupted chunk | Host stops with exit 3 (`kernel 0x3d75, host 0x3d74`). Flash holds one wrong word at `0x82140`; a kernel verify reports `VERIFY_ERROR` there; a clean update repairs it | One bit flipped in chunk 3 after the host summed it | `logs/run3-corrupt-update.txt`, `logs/run3b-verify.txt` |
| Time, 1.9k words | Erase 0.120 s, program 0.511 s, verify 0.486 s | Mac clock around each command | `logs/run1-appA-update.txt` |
| Sectors 48 to 63 | Update with 5.3k words, 3.4k of them in sectors 48 to 56 (one block crosses from 55 into 56): 3 of 3 runs, 0 of 128k words differ, program 1.198 to 1.205 s | 115200 baud | `logs/high-sector-1-compare.txt` to `logs/high-sector-3-compare.txt` |
| `--no-erase` | Update to B over flash that already held A with those blocks, no erase command: 3 of 3 runs, 0 of 128k words differ, program 1.212 to 1.214 s. Suspected, not tested: the kernel erases each sector before its first write | 115200 baud | `logs/no-erase-2-compare.txt`, `logs/no-erase-4-compare.txt`, `logs/no-erase-5-compare.txt` |

More runs: [RESULTS.md](RESULTS.md). Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md). The **flash kernel** is a RAM program that writes flash on serial commands. **Autobaud** is the kernel measuring the bit time from the host's first character. The **probe** is the board's XDS110 debugger. The **model** is the flash before the update with the image written and erased sectors at 0xFFFF. 1 kB = 1,024 bytes. Checked on 2026-12-14 on macOS 26.5.1 with Apple Python 3.9.6, pyserial 3.5 and probe firmware 3.0.0.43 (`logs/versions.txt`); only macOS was run. The compiler is cl2000 v25.11.1.LTS and CCStudio is 21.0.1, both read after the runs (`logs/toolchain.txt`).

## What you get

`host/fkhost.py` does autobaud, erase, program, verify and run (`info` lists the sectors a boot table touches). `kernel/build.sh` builds TI's kernel sources unedited. `host/compare_flash.py` checks a probe read-back against the model; the kernel's verify only proves the chip holds what the kernel received. The link is SCI-A on GPIO28 (RX) and GPIO29 (TX) through the probe's serial port. The protocol was read from the kernel source, not from TI's flash programming guide.

## Steps

You need CCStudio, cl2000, C2000Ware with the flash examples, Python 3 with pyserial and one LAUNCHXL-F2800137. Run from `ports/flash-kernel-c2000`. `FRL_C2000WARE` and `FRL_C2000_CGT` name the C2000Ware and compiler folders if they are not under `/Applications/ti`. `PROBE` is your XDS110 probe serial (`python3 ../../tools/frl/frl.py detect` lists it); `PY` is a Python with pyserial.

1. Set both once: `export PROBE=<probe serial> PY=<python with pyserial>`
2. Back up the flash: `python3 ../../tools/frl/frl.py backup --board f2800137 --probe $PROBE`. Keep the backup folder for step 9.
3. Build the kernel: `bash kernel/build.sh`. It prints `ram_used_words=11627`. The repository's image check refuses it for flash (`logs/preflight.txt`); it runs from RAM.
4. Build the applications: `bash apps/build.sh app_a A 1.0.0 250` and `bash apps/build.sh app_b B 2.0.0 100`.
5. Update to A: `bash proof.sh run1 out/app_a/app_a.txt`. It reads the flash, loads the kernel, updates, reads back, compares and listens. Expect `host exit 0`, `differing words: 0` and `APP A version 1.0.0`.
6. Update to B: `bash proof.sh run2 out/app_b/app_b.txt`. The serial line changes to `APP B version 2.0.0`.
7. See a bad chunk caught, then repair it: `bash proof.sh run3 out/app_a/app_a.txt --corrupt-chunk 3` ends `host exit 3` after `DETECTED: checksum mismatch after chunk 3`. `python3 host/check_partial.py out/runs/run3-after.bin out/app_a/app_a.txt 3` shows the one wrong word. `CMD=verify bash update.sh out/app_a/app_a.txt logs/verify.txt` shows `VERIFY_ERROR at address 0x82140`. `bash proof.sh run3c out/app_a/app_a.txt` repairs it.
8. Reach sectors 48 to 63: `python3 host/add_blocks.py out/app_a/app_a.txt out/app_a/app_a-hs.txt 0x8C000:3000 0x8DF00:512`, then `bash proof.sh high-sector-1 out/app_a/app_a-hs.txt`. Expect `host exit 0` and `differing words: 0`. Add the same blocks to B: `python3 host/add_blocks.py out/app_b/app_b.txt out/app_b/app_b-hs.txt 0x8C000:3000 0x8DF00:512`, then `bash proof.sh no-erase-2 out/app_b/app_b-hs.txt --no-erase`. Expect the same plus no `TIME erase` line.
9. Restore the board: `python3 ../../tools/frl/frl.py restore <backup folder> --probe $PROBE`. Expect `MATCH` and `OK: restored and read back`.

## What the runs showed

5 of 18 kernel loads at 115200 baud got no autobaud echo (`logs/run1-appA-update.txt.attempts`, `high-sector-1`, `no-erase-1`, `no-erase-3` and `no-erase-4`); `update.sh` loads it again. Erase never read under 0.12 s (suspected: a fixed 0.1 s wait before every reply). Sectors touched: 0, 8, 9 (A and B); 0 and 8 to 25 (17.9k words); 0, 8, 9 and 48 to 63 (5.3k words with blocks). A smaller application leaves old words in the sectors the host does not erase.

## Changes to TI's kernel

None to the sources. Two things differ from TI's flow: the `.out` goes into RAM through the probe (`host/kernel_load.js`), not the ROM serial boot loader; and `kernel_load.js` writes zeros to 0x0002 to 0x0081 before it starts the kernel (`logs/run1-appA-update.txt.kernel`). Suspected, not tested: the kernel entry skips C start-up, so `erasedAlready` would hold whatever the RAM held.

## What this does not show

The ROM SCI boot path (switches not moved), a field update with no probe, CAN, Linux, Windows, a second board, the kernel's unlock commands (the chip was unlocked as shipped), sectors 64 and up, two program commands in one kernel session, a power cut during an update.

## If you see this

| What you see | Cause | Do this |
|---|---|---|
| `ERROR: no autobaud echo after 12 tries` | Kernel not running, wrong port, or first character lost (suspected) | Load the kernel again (`update.sh` does it up to 3 times); use 115200 |
| `DETECTED: checksum mismatch after chunk N` | Host and kernel sums differ (logged only for the deliberate flip) | Send the whole update again; the flash holds chunks 0 to N until then |

## FAQ

**Why does a probe command stop with `Error: Module Closed`?** TI's debug server closed its module while the script was connecting. Cause: not found (Unknown, suspected: Tool or docs). It shows once in the logs (`logs/no-erase-1-update.txt.kernel`); three probe read-backs failed with only `readback failed` (`logs/no-erase-1-readback-before.txt`, `no-erase-1-readback-after.txt`, `no-erase-3-readback-before.txt`). Run the command again; `update.sh` retries the kernel load up to 6 times.

Both restores read back equal to their backups (sha256 338feba16c599500 in `logs/restore.txt` and `logs/restore-readback.txt`; 151767ad795d0c73 in `logs/high-sector-restore.txt`). The flash holds TI's demo image again.

Next step: start the kernel without the probe and repeat step 5.
