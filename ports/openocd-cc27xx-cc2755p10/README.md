# OpenOCD cc23xx driver on the LP-EM-CC2755P10: read, sector write and whole-image write-back

The OpenOCD driver from `ports/openocd-cc23xx` reads, erases and writes the main flash of an LP-EM-CC2755P10. It dumped the board's main flash and CCFG equal to UniFlash's reads, and wrote the board's own 928 kB backup image back in 3 runs of 26.4 to 29.6 s. The read-back of run 3 was identical to the image. The read-back files of runs 1 and 2 were not kept, so those two are not compared. A Zephyr `west flash` was not run.

Terms: [vocab](../../docs/vocab.md), [LP-EM-CC2755P10 FAQ](../../cc2755p10/FAQ.md). 1 kB = 1,024 bytes. **CCFG** and **SCFG** are the chip's two boot configuration areas. **SACI** is its device management interface. **PROG_MAIN_SECTOR** is the SACI command that programs one flash sector. **DSLite** is UniFlash's command-line tool. **HSM** is the security unit whose firmware sits above 0xE8000. **DPIDR** is the debug port's ID register.

## Warning before you run anything

`build.sh` erases and writes the board's whole main flash (0 to 0xE7FFF, 928 kB) through OpenOCD, and the sector tests write sectors 0xE7800 and 0xE6800. The driver never writes CCFG or SCFG. The lab's restore step did: it ran a DSLite chip erase, which clears CCFG and SCFG, then wrote both back from the backup. Their hashes matched afterward and main flash differed only in sector 0xE7000, the program's own settings (`logs/frl-restore.raw`, and again after the SACI tests in `logs/frl-restore-job2.raw`). On this chip a chip erase that is not undone closes the debug port, because both areas are blank (see the [FAQ](../../cc2755p10/FAQ.md)). Back up main flash, CCFG and SCFG first; to get back, write the backup back.

## Source and license

The driver is the lab's patch, built on `ports/openocd-cc23xx`. It is not in upstream OpenOCD and the chip vendor does not ship it. You apply `ports/openocd-cc23xx/0001-flash-nor-cc23xx-ti-cc23xx-cc27xx.patch` to OpenOCD commit `bb5a52da599c3dac61ddc51d2fa8c1166ee795d0` (master, 2026-10-16) and build it; `ports/openocd-cc23xx/README.md` gives the steps. Nothing from upstream OpenOCD is copied into this folder, and no `third-party/` folder holds OpenOCD.

The patch and `ports/openocd-cc23xx/src/cc23xx.c` carry `SPDX-License-Identifier: GPL-2.0-or-later`, and `ports/openocd-cc23xx/LICENSE` states GPL version 2 or later. `host/*.tcl` and `build.sh` are the lab's scripts, run by OpenOCD, and have no license header of their own. A product that ships this driver distributes code under that license, and its maker reads the license terms.

## Setup

Board: LP-EM-CC2755P10 on a standalone LP-XDS110, picked by serial. Versions read from `logs/tool-versions.txt`: OpenOCD 0.12.0+dev (commit bb5a52da5) with the patch, UniFlash 9.6.0 (DSLite 9.6.0.5764), LP-XDS110 firmware 1.2.0 at 4 MHz, macOS 26.5.1 on an Intel Mac, 2026-12-14.

The board was backed up first with the lab's backup tool (not published; it drives DSLite): main flash, CCFG and SCFG were each read twice, and CCFG and SCFG were identical (`logs/frl-backup.raw`, `logs/gate-backup.txt`). OpenOCD sent no chip erase: the driver erases one 2 kB sector at a time (`ports/openocd-cc23xx/README.md`). The only chip erase was the restore step above.

## Results

| Step | Result | Log |
|---|---|---|
| DSLite reads, twice | CCFG and SCFG identical; main flash differs in 36 bytes starting at 0xE7438, in sector 0xE7000, where the restore log says the running program writes its settings | `logs/gate-backup.txt`, `logs/compare-after-runs.txt` |
| OpenOCD read-only session (no halt, no write) | DPIDR 0x6ba02477, Cortex-M33 r1p0, DEVICEID 0x6bb9802f, PARTID 0x80e66301; CCFG dump identical to DSLite; main flash dump identical to DSLite's second read and different from its first | `logs/ocd-readonly-session.log`, `logs/ocd-readonly.txt`, `logs/compare-after-runs.txt` |
| Reset halt through SACI | 27 ms, PC 0x0f00090c, DEVICESTATUS 0x030dc105 | `logs/sector-test.txt` |
| Sector 0xE7800: erase, blank, write 0x0F pattern | erase 15 ms, write 69 ms (Tcl clock, 1 ms resolution), pattern read back | `logs/sector-test.txt` |
| Write the 928 kB backup image back, read back | 26,357, 28,486 and 29,579 ms to write; read-back 7.0 to 7.6 s; run 3 read back identical to the image (compared after the runs) | `logs/ocd-write-back-run1.txt` to `run3.txt`, `logs/compare-after-runs.txt` |
| Restore from the backup (DSLite) | CCFG and SCFG hashes match; main flash differs only in sector 0xE7000; ran twice | `logs/frl-restore.raw`, `logs/frl-restore-job2.raw` |
| `PROG_MAIN_SECTOR` on blank sector 0xE6800 | 3 of 3 runs: result 0x00, first 16 bytes 0xF0, rest of the sector blank, blank again after erase | `logs/saci-prog-run1.txt` to `run3.txt` |
| SACI blank check and CRC check | blank sector 0xE6800 answered `SUCCESS` in 2 of 2 runs; non-blank sector 0x800 answered `BLANK_CHECK_FAILED` in 1 run; CRC32 on 0x800 answered `SUCCESS` with the matching value and `CRC32_MISMATCH` with a wrong one, 1 run each | `logs/j2-blank-0xE6800-try2.txt`, `logs/j2-blank-0xE6800-try3.txt`, `logs/j2-blank-0x800-nonblank.txt`, `logs/j2-crc-0x800-good.txt`, `logs/j2-crc-0x800-bad.txt` |

`host/saci-prog-blank-sector.tcl` programs 16 bytes of 0xF0 into sector 0xE6800, reads them back and erases it. Programming a blank sector cannot show whether the command erases first; the CC2340R5 result (it does not, it ANDs) is not repeated here.

## Errors you may see and what they mean

- **`BLANK_CHECK_FAILED` from `cc23xx saci_verify <addr> 0x800`.** The sector is not blank. The first sector-test run printed it on sector 0xE7800 after the test had written the 0x0F pattern there (`logs/sector-test.txt`). **Cause tag: Our mistake** (the test checked a sector it had just written).
- **`Error: [cc27xx.cpu] Cortex-M CPUID: 0x0 is unrecognized`, then `Examination failed`.** It appeared in all 3 starts that followed a session ended without `reset run` (`logs/j2-after-saci-immediate.txt`, `j2-after-immediate-again.txt`, `j2-after-saci-3s.txt`, the last after a 3 s wait), and in no start after a session that ended with `reset run` (2 of 2: `logs/j2-blank-0xE6800-try3.txt`, `logs/j2-noop-init.txt`). The first write-back start printed it too (`logs/ocd-write-back-run1.txt`); what preceded that start is not logged. Workaround: end every session with `reset run`. **Cause tag: Tool or docs**, suspected: the chip stays in SACI.
- **`Error connecting DP: cannot read IDR`.** One start printed it (`logs/j2-blank-0xE6800.txt`). The cause is not known and it was seen once. **Cause tag: Unknown.**
- **A SACI script that waits and never gets an answer.** `host/saci-prog-blank-sector.tcl` enters SACI first with a `cc23xx saci_verify`; a script that sends SACI words without entering it has nothing to answer. No log of a hung script is kept. **Cause tag: Unknown (suspected: Our mistake).**
- **An odd result, not explained:** DSLite's two reads of main flash disagree in 36 bytes from 0xE7438 (`logs/compare-after-runs.txt`). The program on the board is the likely writer; no run proves it.

## Not done

`PROG_MAIN_SECTOR` over non-blank data (erase first, or AND), debug-port lockout and recovery with this driver, the SCFG and HSM refusals, a `west flash` run, and power numbers (they need a meter).

Next: run `west flash` against this driver and the non-blank `PROG_MAIN_SECTOR` case; `ports/openocd-cc23xx/README.md` describes the driver.

## Reproduce

This writes the board's main flash. Read the warning above first.

```
SERIAL=<probe serial> OPENOCD=<built OpenOCD folder> R=<scratch folder> ports/openocd-cc27xx-cc2755p10/build.sh <backup folder>
```

`<backup folder>` holds `main-flash.bin` from the backup tool. After each of the three runs, `build.sh` prints `run <n>: read-back equal` when the read-back matches and logs the write time in `logs/ocd-write-back-run<n>.txt`.

## FAQ

The proposed lines for the board's FAQ and AGENTS file are in BOARD-DOC-LINES.md.

- **Does the OpenOCD driver run a chip erase?** No. It erases one 2 kB sector at a time; the restore step did a DSLite chip erase (`logs/frl-restore.raw`).
