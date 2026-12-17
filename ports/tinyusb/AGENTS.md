# AI assistant notes: TinyUSB on the LP-MSPM0G5187

Terms: [docs/vocab.md](../../docs/vocab.md), [FAQ](FAQ.md). Each line comes from a run or a build file; the log is named.

- Build with `-fno-strict-aliasing`. Without it TI Arm Clang 5.1.1.LTS drops the event-processing and descriptor code at -Os and -O2 and the board never enumerates; -O0 and -O1 keep it (`logs/root-cause-no-enumeration.txt`, step 4).
- Use `board/echo_main.c`, not upstream's `cdc_msc` main: upstream's returned 254.7 kB and 255.9 kB of 256 kB in two runs (`logs/echo-upstream-main-lossy.txt`).
- 20 MUSB register offsets in TI's `USB_REGISTERS_Regs` equal TinyUSB's `musb_regs_t`; the compiler checks them in `board/regcheck.c` (`logs/register-compare.txt`).
- The interrupt wrapper (IIDX 0x1020, IMASK 0x1028, RIS 0x1030, MIS 0x1038, ICLR 0x1048) and PWREN, USBMODE (0x1100) are not MUSB registers; the patch's hooks act on them (`logs/register-compare.txt`).
- Clock for USB: 80 MHz from the system PLL, USB FLL on start-of-frame, USB clock source USBFLL (`logs/root-cause-no-enumeration.txt`, step 1).
- Check from the Mac with `python3 ports/tinyusb/host/cdc_check.py --flash <image> --probe <probe serial>`; a pass prints three `sha256 match` lines and `RESULT: PASS` (`logs/cdc-check-fifo64.txt`).
- Enumeration after flash took 0.25 to 1.01 s over seven flashes; the figure includes the flash tool's reset and the registry polling (`logs/enumeration-time.txt`, `logs/cdc-check-fifo64.txt`).
- Echo of 256 kB: 558.5 to 559.8 kB/s each way with 64-byte FIFOs; 537.0 to 554.8 with 512-byte FIFOs (`logs/cdc-check-fifo64.txt`, `logs/cdc-check-fifo512.txt`).
- One CDC + MSC run in three took 0.95 s (269.6 kB/s); cause not found (`logs/cdc-msc-check.txt`).
- `board_init` ends 880 to 904 cycles and `tusb_init` 3.5k cycles (3469 to 3493) after SysTick start at 80 MHz (`logs/ready-time.txt`).
- Sizes at -Os: CDC only 12.5 kB flash and 1.8 kB RAM; CDC + MSC 16.6 kB and 10.4 kB (`logs/size.txt`).
- The serial string is the chip's 32-bit trace id (`board/board.c`); the host script finds the port from it (`logs/cdc-check-fifo64.txt`).
- Not run: mounting the MSC volume or writing to the RAM disk from a host.
