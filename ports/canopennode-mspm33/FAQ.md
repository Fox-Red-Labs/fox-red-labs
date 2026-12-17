# CANopenNode on the LP-MSPM33C321A: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. Checked 2026-12-13.

### The build prints `warning: suggest braces around initialization of subobject [-Wmissing-braces]` and `warning: variable 'bufSrc' set but not used [-Wunused-but-set-variable]`.

Three warnings come from CANopenNode's own `301/CO_ODinterface.c` (two) and `301/CO_fifo.c` (one) under this compiler. Nothing to do: the build finishes and the checks pass; the files in `third-party/canopennode` are never edited. The warning lines and a count of zero `error:` lines are in `logs/compile-warnings.txt`.

### The Mac-clock heartbeat mean is 248.4 to 248.6 ms for a producer set to 250 ms, while the board reports 250.0 ms.

The board's microsecond counter and the heartbeat both run from its SysTick on the system oscillator, so the board agrees with itself; the Mac clock sees that tick about 0.6 % fast. Suspected cause: the internal 32 MHz oscillator with its frequency correction loop off, as measured on the G3519; not measured on this unit. The check allows the difference. The frame rates are counted on the board's tick, so the classic 500 kbit/s rate reads 4,168 here (`logs/run1.txt` to `run3.txt`).

### `FRL-E006` or `Unable to reset target` from `frl flash` or `frl restore` on this board.

Not seen in this folder: `frl flash`, `frl restore` and two `frl backup` reads all finished on the first attempt (`logs/flash.txt`, `logs/restore.txt`). The earlier MCAN runs on this board reported the two messages after a first image was running and wrote with DSLite instead (`mspm33c321a/mcan-sdk-issues/RESULT.md`, "Board, flash and restore"); that log is not repeated here. If it happens, do not retry in a loop: read the flash back and compare it with the backup before trusting any result.
