# TinyGo on the LP-MSPM0G3519: goroutines, channels and sleeps at 32 MHz

You get a TinyGo target for the LP-MSPM0G3519 (Cortex-M0+, 512 kB flash, 128 kB RAM). A Go program with goroutines (Go's lightweight tasks), channels, `time.Sleep`, a garbage-collector test and `println` runs on the probe's serial port. TinyGo 0.45.0 has no MSPM0 target upstream; this folder adds one as an overlay on the release.

| Measured at 32 MHz | Value |
|---|---|
| Proof image flash | 10.2 kB (2.0 % of 512 kB) |
| Proof image RAM | 4.2 kB, of which 4 kB is the stack |
| Goroutine switch | 7.921 us (253 cycles) |
| Channel round trip | 39.505 us |
| Host checks | 7 of 7 in each of 3 runs |

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-14 on an Apple-silicon Mac with TinyGo 0.45.0 (LLVM 22.1.4, Go 1.27.3).

## Warning: the flash step erases the board

Flashing writes over the board's main flash, so the program that was on it is gone. Back it up first:

```bash
python3 tools/frl/frl.py backup --board mspm0g3519 --probe <probe serial>
python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
```

The 512 kB main flash was saved and restored with a matching read-back (sha256 prefix 2d9d9140d8ef90de, `logs/restore.txt`). If the chip is resetting and restore fails, use the DSLite restore in the board FAQ (`mspm0g3519/FAQ.md`, "When the board stops answering").

## Steps

You need `gh`, a network, Go 1.27 or newer on the PATH, `pyserial`, the repo's `tools/frl`, and the board with its probe. Jumpers J12 and J13 must be fitted so UART0 (PA10, PA11, 115200 8N1) reaches the probe's serial port (`mspm0g3519/FAQ.md`).

1. Build. `build.sh` downloads the TinyGo 0.45.0 darwin-arm64 release into `TINYGO_SCRATCH` (1.2 GB; default `out/scratch`), adds `overlay/` and builds.

   ```bash
   ports/tinygo-mspm0/build.sh ports/tinygo-mspm0/board/proof.go proof
   ```

   It prints a size line and writes `out/proof.elf`.
2. Back up the board (the warning above).
3. Run. The script flashes three times (330 s, 40 s, 40 s of listening), reads the console and counts the checks:

   ```bash
   python3 ports/tinygo-mspm0/host/run_proof.py --probe <probe serial>
   ```

   It prints `run 1: 7 of 7 checks pass` and the same for runs 2 and 3. Each flash goes through `python3 tools/frl/frl.py flash --board mspm0g3519 --image <elf> --probe <probe serial>`.
4. Restore the backup if you want the board's earlier program back.

## What is here

`third-party/tinygo/` holds TinyGo 0.45.0 unchanged (BSD-3-Clause, `LICENSE` kept, commit in `PINNED.txt`). This folder adds:

- `overlay/targets/`: the two target files and the linker script.
- `overlay/src/device/ti/`: the generated device package (GPIO, UART, IOMUX registers, IRQ numbers, vector table), written by `tools/gen_device.py`.
- `overlay/src/machine/` and `overlay/src/runtime/`: pins, UART0 with a receive ring, start-up and the SysTick time base.
- `upstream-edits.patch`: `|| mspm0g351x` added to the build tag of `src/runtime/runtime_systick.go`, the only upstream change.
- `board/proof.go`, `host/run_proof.py`, and `UPSTREAM-PR.md` (draft pull request, not sent).

About 280 lines are hand-written (`machine_mspm0.go` 197, `runtime_mspm0*.go` 53, targets 26) plus a 117-line generator.

The device package is generated because TI publishes no SVD (the register description file TinyGo's device packages come from); `tools/gen_device.py` reads the SDK's C headers and SysConfig's pin data and describes only GPIO, UART and IOMUX. Details: [RESULTS.md](RESULTS.md).

## Results

LP-MSPM0G3519, CPU at SYSOSC 32 MHz, UART at 115200, three flashed runs (`logs/proof-run1.txt` to `proof-run3.txt`, `logs/summary.txt`).

| What | Value | Method and limits |
|---|---|---|
| Proof image | 9.1 kB code, 1.1 kB read-only data, 12 B data | `logs/size.txt`; the heap is the rest of the 128 kB (collector reports 121.9 kB) |
| Host checks | 7 of 7, 3 runs | banner, ping-pong (2,000 round trips, no wrong value), sleeps, allocation, switch timing, the program's own `done pass=5 fail=0` line, and one-second ticks within 1,000,000 us +- 2,000 us |
| Goroutine switch | 7.921 us | two goroutines parked before the clock starts, 20,000 switches of `runtime.Gosched` (the call that hands the CPU to the next ready goroutine), timed on the board's microsecond counter; identical in all runs |
| Channel round trip | 39.505 us | 2,000 unbuffered send and receive pairs; two switches and four channel operations each |
| `time.Sleep` | 100 ms: 100.032 ms; 20 ms: 20.032; 5 ms: 5.032; 1 ms: 1.029 | ten sleeps each (a hundred for 1 ms), board counter. The program's own check that no total falls below the request passed. The 32 us over (29 us for 1 ms) has no measured cause |
| Board clock against the Mac | about 1.0071 board seconds per Mac second (0.71 % fast) | line fit of one-second ticks against the Mac's receive time: 1.00707 from 330 ticks over 327 s (run 1, `logs/summary.txt`) and 1.00709 from 332 ticks over 329 s (`logs/clock-capture.txt`); residual about 60 ms rms from USB serial latency |
| `time.Sleep(100 ms)` in Mac time | 99.33 ms | 100.032 ms divided by 1.00707 |
| Allocation test | 400 linked nodes intact after 10,000 short-lived allocations and `runtime.GC()`; 18.8 kB live | `runtime.MemStats`, in each proof log |

The 0.71 % is probably the oscillator's frequency error (suspected, not measured); `time.Now` is board time and nothing corrects it.

### Against the expectation written before the runs

`EXPECTATION.txt` was written before any measurement. Misses:

- Flash: 14 to 22 kB expected, 10.2 kB measured, below the range. Not explained.
- RAM: 1.5 to 3 kB expected as TinyGo's data and bss count, 4.2 kB measured, because the 4 kB stack is in bss; data and bss without the stack is 180 B, below the range.
- Checks: 6 expected, 7 counted.
- STM32L031K6 build: expected within 10 % of the G3519 image, measured 24 % larger (12.7 kB against 10.2 kB).

The switch, channel, sleep and clock figures fell inside the written ranges.

Build sizes of the same program for two STM32 Cortex-M0+ targets (G0B1RE 13.2 kB, L031K6 12.7 kB, build only, no speed) are in [RESULTS.md](RESULTS.md).

## Limits

- The 80 MHz PLL is not started. Speeds are at 32 MHz and are not comparable with the 80 MHz results of other ports.
- No I2C, SPI, ADC, PWM, DMA, CAN, pin interrupts, flash writes or low-power modes. `machine.Pin` has no `SetInterrupt`.
- `tinygo flash` does not work: the target has no flash method. The ELF is written by the TI DSLite loader through `frl flash`.
- The LED pin is driven each second; nobody watched it or read it back. UART receive (the ring and its interrupt handler) is linked and never exercised by the host script.
- The heap-clearing loop is a precaution: one Zephyr image on this board stopped in the SRAM double-error NMI (`mspm0g3519/FAQ.md`), so start-up writes every heap word once. The proof program built without it (`-tags nozeroheap`) passes the same five checks (`logs/no-zeroheap-run.txt`); the loop costs 32 B (`logs/size.txt`). One run does not show that no program needs it. It runs at the start of `main`.

## What this does not show

Anything above 32 MHz, peripherals beyond GPIO and UART transmit, spread across boards or temperature, or the LED lighting.

## FAQ

Each entry has a proposed line for the board FAQ in `BOARD-DOC-LINES.md`.

- **A 1 ms sleep takes 1.029 ms.** The SysTick tick is 1 ms and the extra 29 us has no measured cause (`logs/proof-run3.txt`).
- **Everything runs about 0.7 % fast against the Mac.** The clock row in Results gives the fits and the cause.

Next: run the proof on your own board (steps 1 to 3 above), or read the board FAQ for the jumper and recovery details: [LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md).
