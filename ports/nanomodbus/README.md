# nanoMODBUS, a Modbus RTU server, on the LP-MSPM0G3507 with the library unchanged

Yes. nanoMODBUS v1.23.0 (MIT, two C files) runs as a Modbus RTU server on the LP-MSPM0G3507 over the probe's USB serial port, with no library file edited. A Mac with pymodbus reads and writes the board's LED, button, die temperature and uptime: 22 of 22 checks pass, and a 10-register read takes a median 6.13 ms through pymodbus and 3.43 ms with raw bytes (2.9 ms of that is the bytes on the wire). The server needs 9.1 kB of flash and 0.9 kB of RAM plus a 1 kB stack.

```text
ok   05 write coil 0 (red) on
ok   15 write coils 0..2 = [0,1,1]
ok   04 read input registers 0..3, die temperature 0.1 C between 0 and 80 C: 18.9 C
ok   16 write holding registers 1..16
ok   exception 2 (bad address) for 03 at address 100: 2
ok   bad CRC: no reply
MODBUS CHECK: PASS          (22 of 22; full log in logs/g3507-test-and-latency.txt)
```

Terms: [vocab](../../docs/vocab.md). Errors and fixes: [FAQ](FAQ.md) and the [LP-MSPM0G3507 FAQ](../../mspm0g3507/FAQ.md). **Modbus RTU** is a request and reply protocol for sensors and drives, framed with a CRC. A **coil** is one read-write bit, a **discrete input** one read-only bit, an **input register** a read-only 16-bit word, a **holding register** a read-write 16-bit word. 1 kB = 1,024 bytes. Checked 2026-11-14 on macOS 26.5.1 (Apple silicon) with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, xPack OpenOCD 0.12.0 and pymodbus 3.16.2.

This is RTU over a plain UART, not RS-485. The Mac talks to the chip's UART through the probe's USB serial port. On a real RS-485 bus you need a transceiver chip, and its direction pin has to be switched in `uart_write` in `app/nmbs_platform.c` (set before the first byte, cleared after the last one has left).

## What it does on the board

The server answers unit id 1 at 115200 8N1 on UART0 (PA10 transmit, PA11 receive, the probe's serial port ending in 1; on the Mac that is `/dev/cu.usbmodem<probe serial>1`; jumper J21 as shipped). No wires, no BoosterPack.

| Table | Address | Meaning |
|---|---|---|
| Coils (01, 05, 15) | 0, 1, 2 | RGB LED red (PB26), green (PB27), blue (PB22); 1 is on |
| Discrete input (02) | 0 | Button S1 (PA18, active high); 1 while pressed |
| Input registers (04) | 0 | Die temperature in 0.1 C, signed (internal sensor on ADC channel 11, mean of 8 readings every 200 ms) |
| | 1, 2 | Uptime in seconds, low then high 16 bits |
| | 3 | Count of frames received with a bad CRC |
| Holding registers (03, 06, 16) | 0 | Blink period in ms: 0 is steady, otherwise 10 to 60000 (lit colors flash, half on and half off); anything else gets exception 3 |
| | 1 to 16 | Scratch words, read and write, start at 0 |

An address outside a table gets exception 2. A function code the server does not offer gets exception 1 (tested with 0x11). A request for another unit id, or one with a bad CRC, gets no reply.

## Build and run

Run every command from the repository root. The paths below are the macOS defaults; set `SDK`, `TC` and `SYSCFG` to use other copies. `build.sh` looks for the SDK in `/Applications/ti/mspm0_sdk_2_11_00_07`.

```bash
bash ports/nanomodbus/build.sh   # writes ports/nanomodbus/out/g3507/modbus.out
```

The build took about 10 s (observed, not saved in a log).

`build.sh` runs SysConfig on `app/modbus_server.syscfg`, compiles `app/main.c` (the register map), `app/nmbs_platform.c` (the UART and timer glue), `third-party/nanomodbus/nanomodbus.c` and the SDK's startup file, and links with the SDK's linker file with the stack raised from 512 B to 1 kB. The library is configured by compiler flags only: `-DNMBS_CLIENT_DISABLED` and the `NMBS_SERVER_*_DISABLED` flags for the functions the test does not use. `FULL=1 bash build.sh` keeps every server function.

Back up the board, then flash. With the lab's tool (it reads main flash twice and never writes the boot configuration area):

```bash
python3 tools/frl/frl.py backup --board mspm0g3507 --probe <serial>
python3 tools/frl/frl.py flash --board mspm0g3507 --image ports/nanomodbus/out/g3507/modbus.out --probe <serial>
python3 tools/frl/frl.py verify-image --board mspm0g3507 --image ports/nanomodbus/out/g3507/modbus.out --probe <serial>
```

Start the program with a reset (unplug and replug USB, or `reset run` in OpenOCD), then test from the Mac. Use a Python virtual environment, not the system Python:

```bash
python3 -m venv ~/.venvs/modbus && ~/.venvs/modbus/bin/pip install pymodbus pyserial
~/.venvs/modbus/bin/python3 ports/nanomodbus/modbus_test.py --port /dev/cu.usbmodem<probe serial>1
```

The test prints one line per check, then three runs of 1,000 reads for each of two clients, and ends `MODBUS CHECK: PASS`. It leaves the LED dark and steady. Hold the port open for the whole run; nothing else may use it. Only pymodbus and raw pyserial bytes were used as clients.

## How the glue works

- **Receive.** The UART interrupt moves every byte into a 512-byte ring. The server can be busy with a reply or the ADC while the next request starts to arrive, and the 4-byte hardware FIFO alone would overflow.
- **Send.** Blocking, one byte at a time, then a wait until the shifter is empty.
- **Time.** SysTick at 1 ms. nanoMODBUS needs two timeouts and the glue implements them in `uart_read`: wait 2 ms for the first byte of a request (then the main loop updates the LED and temperature and polls again), and allow at most 5 ms between two bytes of one frame.
- **Framing at 115200.** One byte takes 87 us, so the RTU rule of a 1.75 ms silence between frames (fixed above 19200 baud) is 20 byte times. nanoMODBUS does not time that silence. It reads the function code, knows from it how long the frame is, reads that many bytes and then the CRC. A 5 ms gap limit inside a frame is generous on purpose: the probe's USB-to-UART bridge hides the line timing, and the test never saw a request split by it. A bad frame ends with a flush of whatever is in the ring.

## Results

All numbers are rows in `data/results/mspm0g3507.csv`. Chip clock 32 MHz (SysConfig default). Sizes come from the linker map.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash, server with function codes 01 02 03 04 05 06 15 16 | 9.1 kB | `bash build.sh`, TI Arm Clang -O2, includes DriverLib and the register map | measured | `logs/g3507-build-size.txt` |
| RAM, same image | 1.9 kB | 0.9 kB of data and a 1 kB stack reserved by the linker | measured | `logs/g3507-build-size.txt` |
| Flash, every server function code | 14.4 kB | `FULL=1 bash build.sh`, built, not run | measured | `logs/g3507-build-size.txt` |
| Checks passed | 22 of 22 | pymodbus 3.16.2, all 8 function codes (01, 02, 03, 04, 05, 06, 15, 16), 4 exception replies (codes 1, 2 and 3), 2 no-reply cases | measured | `logs/g3507-test-and-latency.txt` |
| Round trip, 10 holding registers, pymodbus | median 6,132 us, 99th percentile 13,224 us | 3 runs of 1,000 reads, median of the three runs; run medians 6,134, 6,113 and 6,132 | measured | `logs/g3507-test-and-latency.txt` |
| Round trip, same read, raw bytes (pyserial) | median 3,426 us, 99th percentile 5,274 us | same runs of 1,000; run medians 3,423, 3,427 and 3,426 | measured | `logs/g3507-test-and-latency.txt` |
| Request errors | 0 of 3,000 for each client | no reply, short reply, wrong length or bad CRC counted; pymodbus retries off | measured | `logs/g3507-test-and-latency.txt` |

Method. The request is 8 bytes and the reply 25, so the wire alone takes 33 x 10 bits / 115200 = 2.87 ms. The raw client finishes 0.56 ms after that. The rest of the pymodbus figure, about 2.7 ms, is the client (Python and pymodbus's own frame handling and waits), not the board. The board answers about 160 pymodbus reads a second and about 290 raw reads a second.

Limits.

- One board, one Mac, one cable. The Mac was busy with other jobs (load average 12 to 16), which most likely widens the 99th percentile; the medians barely moved between runs.
- The latency is the Mac's view through the probe's USB serial bridge, which adds its own buffering. It is not the time the chip takes to compute a reply.
- The die temperature read 18.9 C. No reference thermometer was used, so only the range 0 to 80 C was checked, not the accuracy.
- Button S1 was not pressed during the run: discrete input 0 was checked for 0 only.
- The RGB LED followed the coils in the code, and nobody watched it; the check reads the registers, not the light.
- nanoMODBUS answers an unknown function code with exception 1 and then discards the rest of the frame without checking its CRC (read from `nanomodbus.c`; the test sent a valid CRC).
- The server was run for the length of the test (a few minutes), not for hours.

## If you see this

Each row has its cause tag; the full entries are in [FAQ.md](FAQ.md).

| What you see | Do this | Cause |
|---|---|---|
| The link ends `undefined symbol: interruptVectors` | Compile the SDK's `startup_mspm0g350x_ticlang.c` with the program; SysConfig's output does not include it | Our mistake |
| The board never answers and a debugger shows the program stuck in the temperature read | Keep the ADC's repeat mode on in SysConfig, start the conversion, wait for the result flag, then stop the conversion, as TI's `adc12_internal_temp_sensor_mathacl` does (SDK 2.11.00.07, `examples/nortos/LP_MSPM0G3507/driverlib/adc12_internal_temp_sensor_mathacl`). With repeat mode off SysConfig leaves out `DL_ADC12_initSingleSample` and the conversion never finishes | Our mistake |
| `FRL-E032 FAILED: programming did not verify`, and OpenOCD says `error executing cortex_m crc algorithm` | Run `frl verify-image` on the same image. On 2026-11-14 it said the flash holds exactly the image each time, so the write was good and only the first read-back helper failed | Tool or docs |
| pymodbus raises `unexpected keyword argument 'slave'` | pymodbus 3.16.2 (the version used here) takes `device_id`; the older name `slave` raises this error. The version where the name changed is not documented in this repo | Third-party behavior |
| pymodbus hides a failure by trying again | The client retries 3 times by default; pass `retries=0` to count each failure | Third-party behavior |
| No reply right after `frl flash` or `frl verify-image` | The debugger leaves the chip stopped (observed once after `verify-image`, no reply until a `reset run`; not saved in a log). Reset the chip with `reset run` in OpenOCD or replug USB | Setup or handling |
| The uptime register starts again from 0 | OpenOCD connections restarted the program (observed, not saved in a log), so read uptime only without a debugger attached | Setup or handling |
| No reply from any client | Use the probe's port ending in 1, not the one ending in 4 (the port ending in 4 gave no reply to the same request; observed, not saved in a log), at 115200 with 8 data bits, no parity and 1 stop bit | Setup or handling |

## Before it goes on a shared bus

Two input checks in nanoMODBUS v1.23.0 (the latest release, 2026-02-01) come too late. This image is fine on a bench cable to your own Mac; do not connect it to a bus where someone else can send frames until they are fixed.

| Request | What happens | In this image | Fix | Cause |
|---|---|---|---|---|
| Write Multiple Registers (function 16) declaring 255 data bytes | `handle_write_multiple_registers` reads the bytes, then checks the 246-byte limit; the 260-byte frame buffer overruns by 2 bytes first | Enabled | Move `if (registers_bytes > 246) return NMBS_ERROR_INVALID_REQUEST;` above `recv(nmbs, registers_bytes)`, as the coil handler already does | Third-party behavior |
| Write File Record (function 21) with a record length longer than the request | The remaining-size counter wraps below zero and the loop reads past the request | Turned off (`NMBS_SERVER_WRITE_FILE_RECORD_DISABLED` in `build.sh`); on in the `FULL=1` host build | Keep it off, or check `7 + 2 * record_length <= size` before each pass | Third-party behavior |

Neither fix was applied or tested here; the measurements above are for the unchanged library.

## Using it for another register map

Change the tables and callbacks in `app/main.c`; the glue in `app/nmbs_platform.c` does not depend on them. For another MSPM0 LaunchPad, change the SysConfig file's pins and the startup and linker file names in `build.sh`. A client (a Modbus master on the chip) needs the same glue and `nmbs_client_create`; it was not built here.

## Where these facts come from

Run 2026-11-14 on one LP-MSPM0G3507 (backed up first with `frl backup`, main flash read twice and identical), macOS 26.5.1 on Apple silicon, Python 3.13, pymodbus 3.16.2, pyserial 3.5. nanoMODBUS v1.23.0, commit `91d6782930ee263bc760f27b0cbc5b82773c5f0d`, in `third-party/nanomodbus/`. Logs: `logs/`. Rows: `data/results/mspm0g3507.csv`. Run page: `docs/experiments/2026-11-14-nanomodbus-g3507.md`. Board facts: `mspm0g3507/AGENTS.md` and `mspm0g3507/FAQ.md`.
