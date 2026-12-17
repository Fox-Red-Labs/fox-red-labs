# Build the CC2340R5 media remote for an LP-EM-CC2755P10

Built, not yet run on the board. The HID over GATT media remote (the Bluetooth LE profile a keyboard or remote uses) of `ports/ble-hid-remote` links into `basic_ble` (TI's example Bluetooth LE app) for the LP-EM-CC2755P10 at 204.4 kB of flash and 81.0 kB of RAM (`logs/size.txt`).

| | Value | Source |
|---|---|---|
| Flash used | 209,285 bytes (204.4 kB) | `logs/size.txt` |
| RAM used | 82,927 bytes (81.0 kB) | `logs/size.txt` |
| Tools | SDK 9.21.00.36, TI Arm Clang 5.1.1.LTS | `logs/tool-versions.txt` |

1 kB = 1,024 bytes. Terms: [vocab](../../docs/vocab.md), [LP-EM-CC2755P10 FAQ](../../cc2755p10/FAQ.md).

## Build it

Run `bash ports/ble-hid-remote-cc2755p10/build.sh`. It copies TI's example from the SDK, adds the two app files and the patch of `ports/ble-hid-remote` unchanged, and builds. Set `SDK`, `SYSCFG` and `CLANG` to your install paths if they differ from the defaults in the script. The last lines print the FLASH and SRAM figures and `built: .../basic_ble.hex`.

The patch applies to the CC2755P10 example except its makefile hunk (`logs/patch.log`: 1 of 2 hunks failed). `build.sh` adds the two object rules with a short script instead (`logs/build.log`: link ok).

## Checks made before any flash

- The image's [CCFG](../../docs/vocab.md) has 128 bytes that differ from the board's backup, the first at 0x750; the [SCFG](../../docs/vocab.md) is identical (`logs/ccfg-compare.txt`). Suspected cause, not checked: the example's SysConfig defaults set the CCFG user record.
- `tools/preflight_image.py` printed `WARN (c) image writes a configuration region at 0x4e040000 (NONMAIN, BCR or BSL area)` and the same for 0x4e020000 (`logs/preflight.txt`). Not investigated.
- Back up the board before any flash with `frl backup`. Its output is saved as `logs/frl-backup.raw`, and the backup goes to the folder it prints.

## What this does not show

No flash, no scan from the Mac, no pairing and no key press were done. `app/hid_remote.c` still names the LP-EM-CC2340R5 in its header, because the file is copied unchanged.

## Next

Flash with the steps of `ports/ble-hid-remote` adapted to this board (back up first), then scan from the Mac for `FRL Remote` (service 0x1812).

## FAQ

See `BOARD-DOC-LINES.md` for the lines proposed for the board's FAQ and AGENTS files.
