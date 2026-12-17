# Read an LP-MSPM33C321A NONMAIN image and see which fields can lock it

`host/nonmain_check.py` reads the boot configuration (NONMAIN) of an MSPM33C321A from a dump, an Intel hex file or a built image, prints all 43 BCR fields and 15 BSL fields, checks both CRCs and flags the settings that cost something. It ran on 7 inputs, 20 checks passed in each of 3 runs (0.46 to 0.57 s per run), and no board was needed. Status: **runs on a host, not run on a chip**.

Terms: [vocab](../../docs/vocab.md). **NONMAIN** is the flash region that holds boot settings. **BCR** is the boot configuration routine's structure in it (336 bytes at 0x80101800). **BSL** is the ROM bootloader's structure (80 bytes at 0x80101C00). **SWD** is the debug port. **Customer secure code (CSC)** is the setting `BC_CFG_CSC_EXIST` in the SDK header `source/ti/driverlib/.meta/nonmain/NonMain.h.xdt`; what the boot ROM does with it is not checked against a document. **SysConfig** is TI's configuration tool, which writes `boot_config.c`. **TRM** is the [MSPM33 C3-Series Technical Reference Manual, SLAU962B](https://www.ti.com/lit/pdf/slau962). 1 kB = 1,024 bytes. Checked on 2026-12-14 on an Intel Mac running macOS with MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS and Python 3.13 (`logs/tool-versions.txt`).

**Read this before you write anything.** The tool only reads files. A clean report does not make writing NONMAIN safe: a wrong boot configuration can leave the chip with no way back. Exit code 0 means the fields parse and the CRCs match, not "safe to write". Read the board FAQ first: [Which SDK examples can lock or rewrite the chip's boot settings](../../mspm33c321a/FAQ.md) and [NONMAIN write protection](../../mspm33c321a/FAQ.md), and the measured result in [ports/nonmain-mspm33](../nonmain-mspm33/README.md).

## What you get

```bash
python3 ports/nonmain-check-mspm33/host/nonmain_check.py <dump.bin | image.hex | image.out>
python3 ports/nonmain-check-mspm33/host/nonmain_check.py --diff <old> <new>
python3 ports/nonmain-check-mspm33/host/nonmain_check.py --map <image>.map
```

Exit code 0 means the fields parse and the CRCs match, with nothing to flag. 1 is a warning, 2 an error. The script opens no probe and writes nothing.

| Input | What the report shows | Exit | Full report |
|---|---|---|---|
| NONMAIN saved from the board (8 kB) | Both CRCs match (0x7B106534, 0xB4808AA4); debug level 0, SWD, mass erase and factory reset enabled; bank swap off; nothing write-protected; one INFO line | 0 | `logs/report-live-nonmain-8k.txt` |
| The 8-byte proposal of the write-protection run | Bank 0 sectors 0 to 31 protected, CRC 0x1D675C01 matches; 1 warning. `--diff` against the board's NONMAIN lists 2 fields | 1 | `logs/report-proposed-8k.txt`, `logs/report-diff-live-vs-proposal.txt` |
| `flashctl_nonmain_memory_write` (SDK example) | Same bytes as the board's own, CRC 0x7B106534 | 0 | `logs/report-flashctl_nonmain_memory_write.txt` |
| `aesadv_gcm_128_enc_dec`, `aesadv_gcm_auto_128_enc_dec` | Customer secure code on (0x5522); 1 warning. Same bytes in both | 1 | `logs/report-aesadv_gcm_128_enc_dec.txt` |
| `customer_secure_code` (SDK boot_manager example) | Customer secure code on and flash bank swap on; 2 warnings | 1 | `logs/report-customer_secure_code.txt` |
| `debug_unlock_L2_s` (SDK example) | Debug access level 2 (0xDDCC); 1 warning | 1 | `logs/report-debug_unlock_L2_s.txt` |

That `aesadv_gcm_*` turn customer secure code on matches what the board FAQ says of their `.syscfg` files.

## The proof

`host/run_checks.sh` runs 20 checks; `logs/check-summary.txt` shows 20 pass and 0 fail for each of 3 runs (`logs/check-run1.txt` to `check-run3.txt`). They cover:

- both CRCs of the board's NONMAIN match;
- each of the five example configurations is read and its distinguishing setting flagged;
- one bit flipped in the BCR, in a password word and in the BSL gives exit 2 (3 of 3);
- debug, mass erase and factory reset all disabled with a valid CRC gives an error and exit 2;
- a map file with bytes in `BCR_CONFIG` is flagged, one without a NONMAIN region is not;
- a missing file gives exit 2.

The 3 runs use the same files. They show the script is repeatable, not that other firmware parses, and only 5 SDK configurations were tried.

## What the flags mean

Only the first rule is checked against a TI document. For every other flag the tool names the SDK define it reads and prints "not checked against a document" for what the chip does with it.

| Flag | Rule | Source |
|---|---|---|
| ERROR | A CRC does not match: the boot ROM retries 3 times, then does not start the application until a power-on or brown-out reset | TRM SLAU962B, section 2.6.1.8 |
| ERROR | Debug or SWD off, mass erase off and factory reset off together | Derived from the setting names (`BC_CFG_DEBUG_DIS`, `BC_CFG_MASS_ERASE_DIS`, `BC_CFG_FACTORY_RESET_DIS`); not checked against a document; not run |
| ERROR | A mode field holds a value the SDK does not define | SDK `NonMain.h.xdt` defines |
| WARN | Flash bank swap on | `BC_CFG_FLASH_BS_EN`; effect not checked against a document |
| WARN | NONMAIN write protection on | `BC_CFG_NONMAIN_WRITE_PROTECT_EN`; effect not checked against a document; not run |
| WARN | Customer secure code on, secure boot on, debug level above 0, SWD off | `BC_CFG_CSC_EXIST`, `BC_CFG_SECURE_BOOT_CRC_EN` and `_HASH_EN`, `BC_CFG_DEBUG_L1` and `_L2`, `BC_CFG_SW_DP_DIS`; effects not checked against a document |
| WARN | Write or erase protection on bank 0 | Measured for sectors 0 to 31 in `ports/nonmain-mspm33/README.md`; bank 1 is a field name only |
| INFO | The BSL alert level is the factory-reset value | `BSL_CFG_SECURITY_FACTORY_RESET`; what a wrong password then erases is not checked against a document |

`SECURITY_PROTECTION` and `PRIVILEGE_PROTECTION` words are printed raw: the SDK does not say which bit value means secure, and no rule uses them.

## Sample files

`samples/` holds the board's NONMAIN (`live-nonmain-8k.bin`), the proposal (`proposed-8k.bin`) and 5 hex files, one per SDK example. Each hex file holds only the `.BCRConfig` and `.BSLConfig` bytes of the SysConfig output (1.1 kB of text each). No compiled object is kept. To rebuild them from the public SDK:

```bash
SYSCFG=<path to sysconfig_cli.sh> bash ports/nonmain-check-mspm33/host/make_samples.sh <out dir>
```

It runs SysConfig on each example's `.syscfg`, compiles `boot_config.c` with TI Arm Clang and writes `<out dir>/<name>/<name>.hex`. The result is byte-identical to `samples/` (`logs/regenerate-compare.txt`). `bash ports/nonmain-check-mspm33/build.sh` does that and then runs the checks.

First compile of `boot_config.c` stops with `DeviceFamily_XYZ undefined`. Add `-D__MSPM33C321A__`, as `host/make_samples.sh` does (`logs/compile-without-define.txt`).

## Board state

A backup came first (`logs/backup.txt`: main flash 1 MB and NONMAIN 8 kB, each read twice, identical). Nothing was written to the board. A read-back after the work matches the backup for both (`logs/verify-readback.txt`). The board's NONMAIN holds no key; its BSL password words are the stock ones from SysConfig, and the script never prints them.

## What this does not show

- What the chip does with any configuration. No flag but the bad-CRC rule is checked against the TRM.
- Anything on a chip: no board ran these configurations.
- That a clean report is safe to write.

## Questions

**Does exit 0 mean the image is safe to write?** No. It means the fields parse and the CRCs match. Read the [board FAQ](../../mspm33c321a/FAQ.md) first.

**Does the tool touch the board?** No. It reads files; `host/run_checks.sh` and `host/make_samples.sh` open no probe.

Next: run the tool on an image's `.map` with `--map` before you flash it, then read the FAQ above.

Files: `host/` (the tool, `obj_to_hex.py`, `make_samples.sh`, `run_checks.sh`), `build.sh`, `samples/`, `logs/`, `EXPECTATION.txt`, `PORT-ENTRY.json`, `RESULTS-ROWS.csv`, `BOARD-DOC-LINES.md`.
