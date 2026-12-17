# ChibiOS on the LP-AM13E230: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). **PAL** is ChibiOS's pin layer. **SERIAL** is its interrupt-driven UART driver. Checked 2026-12-14. Each answer names its log.

### `Program verification successful`, then `Failed: Target is not halted`, from `flash.sh`.

The image was written and read back equal, and it ran (`logs/flash-rt.txt`, `logs/flash-hal.txt`). The pair ended every DSLite write here (`logs/flash-rt.txt`).

### A pin reads the old level right after it is written.

Wait a few cycles before the read. A pad reads its new level up to 29 core cycles after the write; the longest wait measured was 29 cycles (`logs/hal3.txt`).

### The serial echo loses bytes in a burst.

Raise `SERIAL_BUFFERS_SIZE` to 256 and subscribe to `SD_QUEUE_FULL_ERROR`. The queue size is a build setting. With 256-byte queues 5.25 kB came back unchanged in 3 runs, including a 4 kB burst, and the line error flags stayed empty (`logs/hal3.txt`).

### The semaphore benchmark is lower than the published STM32G4 number.

It scored about half the per-MHz rate (`logs/compare-g4.txt`); a cycle count (`logs/rt3.txt`, `MICRO` line) gave 41.5 cycles for a wait and signal pair, and a faster build with `-flto` was slower (`logs/compare-g4-lto.txt`). Cause open.
