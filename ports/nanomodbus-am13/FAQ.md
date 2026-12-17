# nanoMODBUS on the LP-AM13E230: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). **DSLite** is the command-line flasher in UniFlash. **NONMAIN** is the chip's boot configuration area. **UART** is the serial port block. Each answer names the log it comes from. Checked 2026-12-13. 1 kB = 1,024 bytes.

### `frl identify` or `frl backup` stops with `FRL-E006 FAILED: OpenOCD could not attach to the board on probe <probe serial>` while this image runs.

Put the original image back with `bash restore_dslite.sh "<backup folder>" <probe serial>`, then read the board again. While this image ran, `frl identify` and `frl backup` failed this way (`logs/restore.txt`, `logs/reader-steps-check.txt`, `logs/probe-reset-test.txt`, all 2026-12-13). OpenOCD's last lines were `Warn : Unexpected idcode after end of chain: 628 0x00000000` and `Error: Invalid ACK (0) in DAP response`. DSLite connected every time. The script makes an Intel HEX file from `main-flash.bin`, writes it with DSLite (main flash only, no reset or run flags, no erase option; `-e` is DSLite's verbose switch, `logs/sdk-and-dslite-extracts.txt`; what DSLite erases by default was not checked), reads main flash and NONMAIN back with DSLite and prints `MATCH` for each region when its sha256 equals the backup's (`logs/reader-steps-check.txt`). NONMAIN is never written. After one restore `frl backup` still failed with the same code; it read the board after a DSLite memory read of 16 bytes and a wait of 20 s (`logs/reader-steps-check.txt`). After another restore, `frl identify` answered once the probe had been reset with `xds110reset -a toggle -d 100 -s <probe serial>`, and `frl backup` then read the board (`logs/restore.txt`, step 5). Cause open.

### `Program verification successful`, then `Failed: Target is not halted`, from `flash.sh`.

The image was written and read back equal, and it ran: every check passed afterwards (README table). The same pair of lines ended every DSLite write with `-r 1 -u` here (`logs/flash.txt`, `logs/reader-steps-check.txt`).

### `# no REBOOT line in 60 s` from `run.sh`.

Run `run.sh` again. It was seen once, right after a flash (`logs/no-reboot-line.txt`, the one line it left); the captures in `logs/run1.txt`, `run2.txt`, `run3.txt` and `run-reader.txt` all show `REBOOT`. Cause open: the board state was not read at that moment.

### `IDLE t=` keeps counting after `xds110reset -a toggle -d 100`.

The probe's reset line did not restart this chip with this image in the test. After a toggle, and after `assert`, 0.3 s and `deassert`, the console counter went on from `IDLE t=13` to `IDLE t=14` and on to `IDLE t=20` with no restart (`logs/probe-reset-test.txt`). `run.sh` sends the byte `R`; the idle loop answers `REBOOT` and calls a system reset (`DL_SYSCTL_resetDevice`), which restarts the image and prints the boot again (`logs/run1.txt`, first lines).

### The log has no `READY` line, or `run.sh` writes nothing.

The console is the probe's port ending in 1 (UC4 on PA0 and PA1). `run.sh` opens `/dev/cu.usbmodem<probe serial>1` from Python and holds it open for the whole run, so the boot lines are not missed (`logs/run1.txt` starts at `REBOOT`).

### The compiler prints 10 `warning: unused parameter` lines.

They are in the AM13 SDK's own headers (`dl_flashctl.h`, `dl_unicommspi.h`, `dl_unicommuart.h`) and appear with `-Wall -Wextra`. None is in `nanomodbus.c` or `board/main.c` (`logs/size.txt`). The image is not affected.

### `NUM timeout_uart_us=50706` is above 50,000 us. Is the timeout wrong?

No. The client's read timeout is 50 ms and the 8-octet request goes out before the wait starts; the table in the README gives the request time and the pipe figure (`logs/run1.txt`).

### What is in the image's flash and RAM?

The sizes of `nanomodbus.o` (client and server with every function code), of the test code and its read-only data, of libc and libsysbm, and of the stack, the heap the SDK's linker file reserves, `.bss` and `.data` are in the Flash and RAM rows of the README table (`logs/sections.txt`). The heap size is the SDK linker file's. A server-only build with fewer function codes is smaller: 9.1 kB on the LP-MSPM0G3507 (`../nanomodbus/README.md`); it was not built for this chip.
