# TinyUSB on the LP-MSPM0G5187: questions

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md).

## Enumeration

### The image flashes but the Mac never lists a USB device, and the USB handler runs. Why?

Build with `-fno-strict-aliasing` (`build.sh` sets it). Upstream master's event queue copies events through differently typed pointers; TI Arm Clang 5.1.1.LTS at -Os and -O2 then removes the event-processing function and the descriptor code, so the stack dequeues each SETUP event and never answers. Symptoms seen with that image: the USB handler entered 12 times in 6 s, MUSB POWER 0x40 (pull-up on), the host's start-of-frame counter running, FADDR 0, and the host retrying after a bus reset about every 2 s. The same sources compiled at -O0 and -O1 keep the function. `logs/root-cause-no-enumeration.txt`, steps 1 to 4. With the flag the first flash enumerated in 0.7 s.

### `NO DEVICE: no USB device with vendor id 0xCAFE and product "TinyUSB Device" appeared within 3 s`

`host/cdc_check.py` prints this when no device with that vendor id and product name shows in the macOS USB registry within the wait (3 s in the logged run, `--wait` sets it). The log does not record what was wrong in that run, so the cause is not known. Not checked: the cable (a charge-only cable does not enumerate), the board's USB2 port against the debug port, and the image. Check each, then run `python3 ports/tinyusb/host/cdc_check.py` again without `--flash`. `logs/no-device-run.txt`.

## Echo

### Upstream's `cdc_msc` example echoes fewer bytes than sent. Why?

Its main writes what it read without checking that the transmit FIFO has room, so a fast sender loses bytes. Two runs returned 254.7 kB and 255.9 kB of the 256 kB sent (`sha256 MISMATCH`, each run ran to the 60 s limit). Use `board/echo_main.c`, which reads only what fits; it is the default in `build.sh`, and `UPSTREAM_MAIN=1` builds the original. `logs/echo-upstream-main-lossy.txt`.

### The third CDC + MSC run echoed at 269.6 kB/s instead of about 550. Why?

Cause not found. The third run took 0.95 s where the first two took 0.46 and 0.47 s, and all three returned every byte with a matching SHA-256. A Mac-side stall is suspected; the run was not repeated and no host-side log was kept. Rerun `cdc_check.py` for the speed; a stall shows as one slow run among three. `logs/cdc-msc-check.txt`.

## Mistakes to avoid

- Do not build without `-fno-strict-aliasing`; the image enumerates only with it (first question above).
- Do not read the 0.25 to 1.01 s enumeration range as USB protocol time; it includes the flash tool's reset and the registry polling (README, Enumeration).
