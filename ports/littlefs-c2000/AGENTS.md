# What should an assistant know before porting littlefs (or any 8-bit-char library) to the LAUNCHXL-F2800137?

Short answer: `char` is 16 bits (`CHAR_BIT` is 16, `logs/compile-probes.txt`) and `sizeof` counts words, so a file system that writes native structs or uses `sizeof` as an on-disk size breaks with no compiler warning (`logs/control-naive-run.txt`: 0 warnings, then `format returned -28`). Every line below comes from a log in this folder. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with cl2000 25.11.1.LTS and C2000Ware 26.02.00.00 (`logs/versions.txt`).

## Do this

- Build with `bash build.sh`; it patches a copy of `third-party/littlefs` and leaves the original alone (`logs/size.txt`, `logs/build-warnings.txt`).
- Keep one octet per 16-bit word on the disk and pack at the block device boundary; the dump then mounts on the Mac with unmodified littlefs (`logs/mac-mount.txt`).
- Run preflight before every write (`flash_run.sh` does); it reported SAFE for the final image and, with the fixed tool, for the rebuilt one (`logs/preflight.txt`, `logs/preflight-fixed-tool.txt`).
- Back up the flash twice and compare before the first write; restore and compare after (`logs/flash-and-backup.txt`, `logs/restore.txt`).
- Hold the serial port open before the reset with `host/capture.py` (`logs/run1.txt`).
- Wait while another script uses CCStudio's scripting host, then retry (`logs/flash-and-backup.txt`).

## Do not do this

- Do not assume `uint8_t` exists; cl2000 has none (`logs/control-stock.txt`).
- Do not stop at adding the typedefs; the library then fails at format with -28 (`logs/control-naive-run.txt`).
- Do not raise the block count to 32 without a bigger block-device area: `RAMLS_B` is 7,936 words (15.5 kB) and 32 blocks of 256 octets are 8,192 (16.0 kB) (`board/f2800137_littlefs.cmd`). An old copy of the preflight tool also refuses one large RAM segment (`logs/preflight.txt`).
- Do not print a 16-bit value with a 32-bit format (`logs/dev-first-run.txt`).

## Numbers

- 88 of 88 checks in 3 resets; 120 power cuts, 0 failed to mount (`logs/run1.txt` to `run3.txt`).
- Flash 47.2 kB (flash_words=24148), RAM 20.1 kB (ram_words=10280, which includes 88 words of code run from RAM), stack 1,504 of 2,048 words (4.0 kB) (`logs/size.txt`, `logs/sections.txt`, `logs/run3.txt`).
- Mac mount of the dump: 14 of 14 entries equal (`logs/mac-mount.txt`).
- Not tried: the chip's flash as storage, real power loss, an image written by the Mac (`README.md`, Limits).
