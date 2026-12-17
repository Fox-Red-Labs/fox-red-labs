# CANopenNode on the LP-AM13E230: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. Checked 2026-12-13.

### The build stops with `error: use of undeclared identifier 'APP_MCAN_0_INT'`.

The G3519 driver takes the interrupt number from the SysConfig output as `APP_MCAN_0_INT`. The generated header for this chip does not define that name, whether `board/canopen.syscfg` leaves the MCAN interrupt option off (as it does, because the driver registers its own interrupt) or turns it on. Use the device's interrupt number `MCAN0_INT_IRQn` and define the handler `MCAN0_IRQHandler` in `board/CO_driver.c`, as the file now does. The first build's log was not saved; `logs/build-error-repro.txt` is the same error made again in a scratch copy with the driver line changed back to `APP_MCAN_0_INT`, and the check with the option on.

### The build stops with `error: use of undeclared identifier 'DL_UART_RX_FIFO_LEVEL_ONE_ENTRY'; did you mean 'DL_UART_RX_FIFO_LEVEL_NOT_EMPTY'?`

The AM13 DriverLib names the "one byte in the receive FIFO" threshold `DL_UART_RX_FIFO_LEVEL_NOT_EMPTY`; the MSPM0 name does not exist. Use the `NOT_EMPTY` name, as `board/ti_msp_dl_config.h` does (seen at the first build, whose log was not saved; not reproduced since).

### The console stays silent, or takes no commands, when SysConfig registers the UART interrupt but the receive interrupt is never switched on.

The generated `SYSCFG_DL_UART_0_init` sets the receive FIFO threshold to one half full and enables no UART interrupt, and `SYSCFG_DL_INTERRUPT_init` only enables the vector (the generated `ti_sdk_dl_config.c`, which `build.sh` writes to `out/gen/`). `am13_console_rx_irq_enable()` in `board/ti_msp_dl_config.h` sets the threshold to `NOT_EMPTY`, enables `DL_UART_INTERRUPT_RX` and the vector, and `build.sh` makes `main.c` call it; the image was not run without it, so the silence is the expected effect, not an observed one. With it, `ping` answered `PONG` on the first try (`logs/run1.txt`, the boot and heartbeat checks).

### `Program verification successful`, then `Failed: Target is not halted`, from `flash.sh`.

The image was written and read back equal, and the board ran it: 21 of 21 checks passed afterwards. The same pair of lines ends every DSLite write with `-r 1 -u` on this board (`logs/flash.txt`, `logs/run1.txt`; `../liquid-dsp/FAQ.md`).

### `BENCH nom=500 data=8000 refused` in the host script output.

The driver finds a data bit rate by dividing the 100 MHz CAN clock by a whole prescaler and a whole count of 4 to 32 time quanta a bit; no pair makes 8 Mbit/s (100 MHz over 8 MHz is 12.5). The host script counts a refusal as a pass. The CAN clock choice sets this. 2, 4, 5 and 10 Mbit/s ran; a different CAN clock source was not tried, so another clock may allow 8 Mbit/s (`logs/run1.txt`).

### Frames a second come out at half or double the bit rate's limit.

That would mean the MCAN kernel clock is not the 100 MHz the driver assumes. The SDK's `mcan_loopback` SysConfig file sets `can_clk_freq_div` to `DL_MCAN_CLOCK_DIVIDE_2`, and the C that SysConfig generated for this folder contains no divider write. `board/CO_driver.c` writes divide-by-1 itself, and the classic rate then matched the nominal rate (4,193 frames a second at 500 kbit/s, `logs/run1.txt`); the image was not run without the write, so whether it is needed is not known.

### `unexpected manufacturer ID in DID=0x00000000` or `Timeout waiting for flash command completion` from `frl restore`.

Both are recorded for this board in `../liquid-dsp/FAQ.md`; the restore in this folder passed on the first attempt (`logs/restore.txt`: main flash and NONMAIN `MATCH`; `logs/restore-readback.txt`: a second read of the flash has the same sha256 `96eb9f409d4e28c8`, and `shasum -a 256` of both `main-flash.bin` files is equal). If it fails, read the flash again with `frl backup` and compare it with the backup before trying anything else; the DSLite route that worked is in `../liquid-dsp/FAQ.md`.

### The image is 36.6 kB of flash and 15.8 kB of RAM, 5 kB more than on the MSPM0 boards.

The linker map summary shows libc and libsysbm stdio code (4.7 kB of flash, 0.9 kB of RAM) and the SDK linker file's 4.0 kB heap. What pulls the libc stdio code in was not traced; the heap size is set in the SDK linker file `linker_m33_ti_arm_clang.cmd` (`logs/sections.txt`, `logs/size.txt`).

### `python3 -c "import serial"` says `ModuleNotFoundError: No module named 'serial'`.

pyserial is not installed for that Python. `python3 -m venv venv && venv/bin/pip install pyserial`, then run the host script with `venv/bin/python3` (`logs/run1.txt` was captured that way).

### No `BOOT t=...` line, or the host script reads nothing.

The console is on the probe's port ending in 1 (UC4, PA0 and PA1); the port ending in 4 is the other probe interface. Open `/dev/cu.usbmodem<probe serial>1` and hold it open from Python; never `stty -f` then `cat` on macOS (`logs/run1.txt`, line 1).
