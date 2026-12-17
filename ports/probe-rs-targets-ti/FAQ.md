# probe-rs target files for the MSPM33C321A and the AM13E23019: questions and fixes

Errors and questions for the two files in [README.md](README.md), host checks on 2026-12-14 with probe-rs 0.32.0. Nothing here ran on a board. Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes.

## Loading the files

### `The requested chip 'MSPM33C321A' was not found in the list of known targets`

Pass the file to a command that takes it: `read`, `download` or `verify` with `--chip-description-path targets/MSPM33C321A_Series.yaml`, or set `PROBE_RS_CHIP_DESCRIPTION_PATH`. `probe-rs chip info` has no such option in 0.32.0, and the variable did not make it find the chip (`logs/probe-rs-cli-syntax.txt`).

### Where does the file path start from?

Give a path that is right from the folder you run in, for example `targets/MSPM33C321A_Series.yaml` from this folder. A wrong path is a file-not-found error from probe-rs. Not run with a probe, so the exact text is not recorded.

### probe-rs reports a parse or schema error on the file

Use probe-rs 0.32.0, the version the files were loaded with. The YAML format changes between probe-rs releases (the `!Nvm` and `!Generic` tags, the `access:` block). Only 0.32.0 was tried (`logs/yaml-load-check.log`), so a newer or older probe-rs is untested.

## Attaching and flashing

### probe-rs cannot attach, or the board does not stop

Do not erase. Recover with the board's own steps: `mspm33c321a/FAQ.md` (wait-for-debug write of the saved main flash) or `am13e230/FAQ.md` (`VTOR_NS` fix). The files use probe-rs's default Armv8-M debug sequence. Upstream has MSPM0 sequences for reset and locked parts (`logs/upstream-search.txt`); none exists for these two chips, and attach was never tried.

### Why is there no erase-all (`probe-rs erase`, `--chip-erase`)?

Erase sector by sector instead, which `download` does for the range it writes. Not run on a board. The files drop `pc_erase_all` because the pack does not say what that entry clears (`logs/target-gen-raw-variants.txt` shows it in the raw output). Whether it would touch NONMAIN is unknown.

### Can I add NONMAIN so probe-rs can write the boot configuration?

No. A bad write there can lock the part against a debugger. `tools/check_targets.py` and `tools/negative_check.sh` fail if a writable region or an algorithm reaches NONMAIN, the factory area or data flash (`logs/host-check-negative.log`).

## Mistakes to avoid

- Running `download` without a backup. It overwrites main flash.
- Reading "2 kB" for the MSPM33 NONMAIN as the whole area. The lab's notes say 8 kB; the file protects 8 kB (README, "NONMAIN size").
