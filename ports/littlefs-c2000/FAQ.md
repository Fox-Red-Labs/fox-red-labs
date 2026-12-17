# littlefs on the LAUNCHXL-F2800137: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. Checked 2026-12-13.

### The build stops with `error: identifier "uint8_t" is undefined`. What now?

cl2000's `<stdint.h>` has no 8-bit types. Build with `bash build.sh`, which patches a copy of the library; the stock source gives 66 errors in `lfs.c` (`logs/control-stock.txt`, `logs/compile-probes.txt`).

### With the two typedefs added it builds, but `format returned -28` and then `mount returned -84`.

The typedefs are not enough. From reading `lfs.c`: the library uses `sizeof` as an on-disk size and native structs as octet buffers, which are words on this chip (`sizeof: char=1 uint32=2` in the log). Format fails before anything is stored; which place fails first was not isolated. Use the patch (`logs/control-naive-run.txt`).

### The library takes its byte-pointer endian code. Is that a problem here?

cl2000 defines `__LITTLE_ENDIAN__` but not `__BYTE_ORDER__`, `__BYTE_ORDER` or `__GNUC__` (`logs/compile-probes.txt`), so `lfs_util.h` takes its fallback that reads through a byte pointer, which on this chip reads words, not octets. The patch makes the 32-bit helpers plain identity and packs octets at the block device. With only the typedefs added the run failed at `format` (`logs/control-naive-run.txt`); whether this place or another caused it was not isolated.

### A tag's signed delta comes out wrong after a cast to `int8_t`.

On a 16-bit char the cast does not sign-extend. The patch sign-extends by hand in `lfs_tag_splice`. No failing run of this was saved.

### A print shows `cut 1/4294967291` for a small number.

A 16-bit value went to a printf that took a 32-bit one. Cast to `unsigned long` before printing (`logs/dev-first-run.txt`).

### The stress tests fail with `LFS_ERR_NOSPC` (-28) on a file that should fit.

The device was already about 26 of 30 blocks full from the earlier tests. Format fresh before the fill and power-cut tests and keep the earlier files small (`logs/dev-first-run.txt`).

### A check that an older file survived the fill returns -2 (`LFS_ERR_NOENT`).

The test had formatted the device first, which removed the file. Write the file after the fresh format (`logs/dev-second-run.txt`).

### preflight says `REFUSE (c) segment run range 0x00008000-0x0000d288 is outside this chip's flash and SRAM`.

An old copy of `tools/preflight_image.py` added each C28x ELF segment's size in bytes to its start address as if it were words. A RAM segment starting at 0x8000 with a size above 16,376 bytes (16.0 kB) then ended past the end of RAMLS0 plus RAMLS1, which is 16,376 words (32.0 kB); this one was 21,128 bytes (20.6 kB). Update the tool: the current one measures words and gives `SAFE` for the final image (`logs/preflight-fixed-tool.txt`); the refusal is in `logs/preflight.txt`.

### A write or reset prints `Error: Module Closed` and the run log has no board output.

Another script was using CCStudio's scripting host at the same time. Wait for it to end and retry; `flash_run.sh` and `host/capture.py` wait and retry (`logs/flash-and-backup.txt`).

### How much stack does it need?

1,504 of 2,048 words (4.0 kB) in use after the full run, including the power-cut sweep and the timing loops. The deepest call was not traced (`logs/run3.txt`).

### `Error: Unable to open file: out/bak/main-flash.bin` from the restore command.

The CCStudio scripting runner does not resolve file names against the folder the command was typed in. Give `host/flash.js` absolute paths, for example `"$PWD/out/bak/main-flash.bin"`. The error text was seen on the sibling port's check of the same runner and script (`../nanomodbus-c2000/logs/reader-steps-check.txt`); this port's restore step ran as written with absolute paths (`logs/reader-steps-check.txt`, step 6).
