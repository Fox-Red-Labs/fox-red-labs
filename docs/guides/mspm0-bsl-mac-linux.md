# Load an MSPM0 over its serial bootloader from a Mac or Linux machine

> **Not in this repository:** `tools/bsl/check_log.py`, `tools/bsl/mspm0_bsl.py`. The steps on this page that use them will not run from a clone.

Status: Works from macOS on the LP-MSPM0G3519 (2026-12-11), the LP-MSPM0G3507, the LP-MSPM0L2228 and the LP-MSPM0G5187 (2026-12-12): 3 of 3 flashes each, verified by CRC, and the new program answered. On Linux it has run only against a simulated bootloader over a pseudo serial port, in an arm64 container (2026-12-13, `tools/bsl/logs/linux-sim-2026-12-13/README.md`). Not run: Linux with a board, entry by the invoke pin, any other part.

`tools/bsl/mspm0_bsl.py` writes a program into an MSPM0 through the chip's ROM bootloader (BSL) and a plain serial port. It needs no debug probe, no vendor tool and no install: one Python file that uses only the standard library. It is written for macOS and Linux; it has run on macOS with Python 3.14 and has not been run on Linux.

```console
$ python3 tools/bsl/mspm0_bsl.py --port /dev/cu.usbmodemXXXX flash uart_echo.out
connected: bootloader command interpreter 0x0100, build 0x0100, buffer 32336 bytes
unlocked
erased 0x00000000 to 0x000013FF
programmed 4528 bytes in 5.3 s
verified 0x00000000 (+5120 bytes): CRC 0xA02E155D matches
application started
```

Terms: [docs/vocab.md](../vocab.md). The **BSL** (bootstrap loader) is a small program in the chip's ROM that accepts commands over UART or I2C. **NONMAIN** is the flash region at 0x41C00000 that holds the boot configuration, including the BSL password and pins. 1 KB = 1,024 bytes.

## Which parts

Parts with the ROM bootloader: the MSPM0G and MSPM0L families (MSPM0 Bootloader User's Guide, SLAU887, Table 2-1). Run here: the LP-MSPM0G3519, LP-MSPM0G3507, LP-MSPM0L2228 and LP-MSPM0G5187 only. The MSPM0C1104 has no ROM bootloader; its flash-based one uses a different packet checksum and this tool does not talk to it.

## 1. Wire the serial port

The bootloader listens on the UART pins set in the chip's boot configuration. The factory defaults for two LaunchPad development kits (application note SLAAE88, Table 4-1):

| Kit | Chip transmits on | Chip receives on | Invoke pin |
|---|---|---|---|
| LP-MSPM0G3507 | PA10 | PA11 | PA18 |
| LP-MSPM0L1306 | PA23 | PA22 | PA18 |
| LP-MSPM0L2228 (read from the chip) | PA10 | PA11 | not read |
| LP-MSPM0G5187 (read from the chip) | PA10 | PA11 | not read |

On the LP-MSPM0L2228 and the LP-MSPM0G5187 those two pins reach the kit's own USB serial port with the backchannel jumpers on (J14 pins 7-8 and 9-10 on the LP-MSPM0L2228, J101 RXD and TXD on the LP-MSPM0G5187). For another part, read the pins from its data sheet. Any 3.3 V USB serial adapter works: adapter RX to the chip's transmit pin, adapter TX to the chip's receive pin, ground to ground. On a LaunchPad development kit whose debug probe serial port already reaches those pins, the USB cable is enough.

Find the port name:

```bash
ls /dev/cu.usbmodem* /dev/cu.usbserial*       # macOS: use the cu. name, not the tty. one
ls /dev/ttyACM* /dev/ttyUSB*                  # Linux
```

On Linux, a permission error on the port means your user is not in the `dialout` group: `sudo usermod -aG dialout $USER`, then log in again.

## 2. Put the chip in its bootloader

Any one of these (SLAU887, section 3.2):

- **Invoke pin.** Hold the invoke pin high, pulse reset (NRST), then release the pin. On the LP-MSPM0G3507 that is: hold S1 (PA18), tap NRST (S3), let go of S1. This way in has not been run here; with no button held the tool got no answer, as it should.
- **Blank chip.** A chip whose first two flash words are erased enters the bootloader by itself.
- **From your program.** A program can ask for the bootloader with a reset at the bootloader-entry level; the SDK's `bsl_software_invoke_app_demo_uart` example shows it. The SDK has no such example for the LP-MSPM0G5187; the same sequence (clear SRAM, then the bootloader-entry reset), in `tools/bsl/bench/app_bsl_jump.c`, worked unchanged on both the LP-MSPM0G5187 and the LP-MSPM0L2228.

The bootloader waits 10 seconds for a connection (SLAU887, section 3.1.1). After that it goes to standby and needs another reset, so run the command right after the reset. The tool sends the connection packet about once a second for 8 seconds, so starting it a moment early is fine. The second packet was the one accepted in every recorded run on the four kits. On one run each on the LP-MSPM0L2228 (0x6F) and the LP-MSPM0G3519 (0x23) the first packet got a single stray byte back, a refusal; the tool sent the packet again and the second was accepted.

To leave the bootloader without flashing: `python3 tools/bsl/mspm0_bsl.py --port <port> start`, or pulse NRST.

## 3. Flash

`flash` erases the sectors the image covers and keeps no copy of what was there; with `--mass-erase` it erases all of main flash. Save the old program first if you need it. Do not guess a password: the third wrong one can erase the whole chip (see "What it will not do").

```bash
python3 tools/bsl/mspm0_bsl.py --port <port> info                # connect and print the bootloader's version and buffer size
python3 tools/bsl/mspm0_bsl.py --port <port> flash app.hex       # unlock, erase, program, verify, start
```

`flash` takes an Intel HEX file, a TI-TXT file, an ELF file (`.out`, `.elf`) or a raw binary with `--address`. It does this, in order:

1. Connects at 9,600 baud, 8 data bits, no parity, one stop bit.
2. Unlocks with the password: 32 bytes of 0xFF unless you give one.
3. Erases only the 1 KB sectors the image covers.
4. Programs the image, 256 bytes a packet.
5. Asks the chip for the CRC-32 of each range it wrote and compares it with the image. If the first answer differs, it asks once more, and fails if the second answer differs too. On the LP-MSPM0G3507 the first CRC answer after entering the bootloader was wrong on every entry (two attempts that stopped at it, then the three runs) and the second was right; a probe read the flash back correct. The cause is not known. On the LP-MSPM0L2228 and LP-MSPM0G5187 the first answer was right in 3 of 3 runs each.
6. Starts the application. It does not start it if a CRC differs.

| Option | Effect |
|---|---|
| `--baud 115200` | After connecting, switch both ends to a faster rate. The bootloader offers 4,800 to 3,000,000 baud; your adapter sets the practical limit. |
| `--password <64 hex digits>` or `--password-file <file>` | Unlock with your own password. Global options go before the word `flash`. |
| `--mass-erase` | Erase all of main flash first, instead of just the image's sectors. |
| `--no-erase` | Skip the erase. The range must already be blank or the CRC check fails. |
| `--no-start` | Leave the chip in the bootloader afterwards. |
| `--chunk <bytes>` | Data bytes in each program packet (default 256). |
| `--address <addr>` | Load address of a `.bin` image, for example `--address 0x0`. |
| `--initial-baud <rate>` | Rate the bootloader starts at (default 9600). Goes before the word `flash`. |
| `--log run.jsonl` | Goes before the word `flash`. Record every packet and step, except the password: the unlock packet is logged without its data or CRC. `python3 tools/bsl/check_log.py run.jsonl` then says whether the log shows a complete flash with matching CRCs. |

A range shorter than 1 KB cannot be checked by CRC. After an erase the tool checks the whole erased sector instead; with `--no-erase` it reads the range back and compares it, and fails if the chip refuses the read. Nothing is reported as written without a comparison.

Other commands: `verify <image>` compares the chip's CRC with an image and writes nothing, `start` starts the application, and `mass-erase --yes` erases all of main flash.

## What it will not do

- **It never writes NONMAIN.** A bad boot configuration can lock a chip for good. If the image holds NONMAIN data, the tool skips it and says so. Change NONMAIN with a debug probe.
- **It mass erases only when told**, with `--mass-erase` or `mass-erase --yes`.
- **It does not guess a password.** The third wrong password makes the bootloader take the security action in the chip's boot configuration, which can be a factory reset that erases the chip (SLAU887, section 4.5.1). After one "password error", stop and check the password.

## If you see this

| Message | Cause | Do this |
|---|---|---|
| `no answer to connection within 1 s (connection tried N times over 8 s)` | The chip is not in its bootloader, the bootloader timed out, or the wires are swapped | Reset into the bootloader again and run the command within 10 seconds; swap TX and RX; close any serial monitor on the port |
| `bootloader answered 0x51, header incorrect` or `0x52, checksum incorrect` | Bytes were damaged on the wire | Check ground and wiring; drop `--baud` to a lower rate |
| `bootloader answered 0x54, packet size too big` | The packet is larger than the bootloader's buffer | Use a smaller `--chunk`; `info` prints the buffer size |
| `bootloader answered 0x56, unknown baud rate` | This bootloader does not offer the rate asked for | Leave `--baud` off, or pick a lower rate |
| `bootloader says: password error` | The chip's password is not the one sent | Stop. Find the right password before another try |
| `bootloader says: bootloader is locked` | The bootloader was not unlocked: a wrong password was sent earlier, or 10 idle seconds passed and it locked again | Run `flash` again (it unlocks first); after a wrong password, reset into the bootloader first |
| `bootloader says: invalid memory range` | The image has data past the end of this part's flash | Check the image was built for this part |
| `bootloader says: flash program failed` | The range was not blank, or the sector is write-protected in the boot configuration | Flash without `--no-erase`; check the boot configuration |
| `verify failed at 0x...` | Flash does not hold the image | Run `flash` again; if it repeats at the same address, the sector may be protected or worn |
| `cannot open <port>: Resource busy` | Another program has the port | Close the serial monitor or IDE terminal |

## How it was checked

On one kit of each part, from a Mac, through each kit's own USB serial port (on the LP-MSPM0G3519, jumpers J12 and J13 on the XDS side put PA10 and PA11 on that port):

| Board | Run | Rate | Image | Whole command | Result |
|---|---|---|---|---|---|
| LP-MSPM0G3519 | 1 | 9,600 baud | 4.4 kB | 8.4 s | CRC matched; the new program echoed a test line |
| LP-MSPM0G3519 | 2 | 9,600 baud | 4.4 kB | 6.7 s | same |
| LP-MSPM0G3519 | 3 | 115,200 baud (`--baud 115200`) | 4.4 kB | 3.0 s | same |
| LP-MSPM0G3507 | 1 | 9,600 baud | 4.9 kB | 7.61 s | CRC matched on the second ask; the new program echoed a test line |
| LP-MSPM0G3507 | 2 | 9,600 baud | 4.9 kB | 7.33 s | same |
| LP-MSPM0G3507 | 3 | 115,200 baud | 4.9 kB | 2.14 s | same |
| LP-MSPM0L2228 | 1 | 9,600 baud | 5.8 kB | 7.76 s | CRC matched on the first ask; the new program echoed a test line |
| LP-MSPM0L2228 | 2 | 9,600 baud | 5.8 kB | 8.51 s | same |
| LP-MSPM0L2228 | 3 | 115,200 baud | 5.8 kB | 2.21 s | same |
| LP-MSPM0G5187 | 1 | 9,600 baud | 5.3 kB | 8.09 s | CRC matched on the first ask; the new program echoed a test line |
| LP-MSPM0G5187 | 2 | 9,600 baud | 5.3 kB | 7.75 s | same |
| LP-MSPM0G5187 | 3 | 115,200 baud | 5.3 kB | 2.15 s | same |

On the LP-MSPM0G3507, two attempts before these three stopped at the CRC check, which is how the wrong first answer was found (`tools/bsl/logs/mspm0g3507/series-backup-flash-restore.txt`).

Every chip was put in its bootloader from a program written with a debug probe (the third way above), not with the invoke pin. Each run erased the sectors its image covers (5 sectors, 0x0000 to 0x13FF, on the G3519 and G3507; 6 sectors, 0x0000 to 0x17FF, on the L2228 and G5187) and left the rest of flash alone. The bootloader reported a 15.7 kB buffer on the LP-MSPM0L2228 and 7.4 kB on the LP-MSPM0G5187. Each board's previous program was put back afterwards and read back equal to its backup, with the boot configuration unchanged. The logs are in `tools/bsl/logs/<part>/` (`mspm0g3519`, `mspm0g3507`, `mspm0l2228`, `mspm0g5187`); `check_log.py` passes each one, the last line of each log holds the time of the whole command, and the `-echo.json` file beside it holds the bytes sent to the new program and the bytes it returned. `tools/bsl/bench/g3519_cycle.sh`, `g3507_cycle.sh`, `mspm0l2228_cycle.sh` and `mspm0g5187_cycle.sh` are the scripts that ran them. That is the whole of the board evidence: four parts (one board of each), one Mac, the kit's own serial port, the default password.

**A probe's soft reset does not leave the bootloader.** While the chip sat in its bootloader, a debug probe could still write flash, but the program did not start after OpenOCD's `reset run`. The bootloader's own start command (`mspm0_bsl.py --port <port> start`), a pulse on NRST or a power cycle starts it.

Without a board, `tools/tests/test_mspm0_bsl.py` checks that the tool builds, byte for byte, each of the 11 example packets printed in SLAU887 (connection, device information, unlock, program, fast program, read back, range erase, mass erase, verification, start application, change baud rate), parses the guide's example responses, and follows the rules of the bootloader source in the MSPM0 SDK (lock, 8-byte alignment, the 1 KB minimum and 64 KB maximum for a CRC) against a simulated chip. Run it with `python3 -m pytest tools/tests/test_mspm0_bsl.py`.

## Packet format, for your own host

| Part | Bytes | Value |
|---|---|---|
| Header | 1 | 0x80 from the host, 0x08 from the chip |
| Length | 2 | Length of command plus data, low byte first |
| Command and data | 1 or more | For example 0x12 for a connection |
| CRC-32 | 4 | Over command plus data, low byte first |

The chip answers each packet with one byte first: 0x00 for accepted, 0x51 to 0x56 for a packet it could not use. The CRC-32 uses polynomial 0xEDB88320 with start value 0xFFFFFFFF and no final inversion. Most libraries invert at the end, so use `zlib.crc32(data) ^ 0xFFFFFFFF`. With the library's own value the bootloader stays silent.
