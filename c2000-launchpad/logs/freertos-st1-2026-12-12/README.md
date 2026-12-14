# FreeRTOS on the LAUNCHXL-F2800137: an interrupt inside the yield handler, 2026-12-12

With TI's FreeRTOS port for the C28x as published, a new task's first switch-in runs the end of the port's yield handler with interrupts enabled. A 50 kHz interrupt landed inside `portYIELD_ISR` 12,584 to 12,585 times per 30 s run. With one value changed in `port.c` (0x8A18 to 0x8A1B) it never did, in three runs. No task misbehaved either way. Terms: [docs/vocab.md](../../../docs/vocab.md).

| | `port.c` as published (0x8A18) | 0x8A1B |
|---|---|---|
| ST1 slot of a new task | 0x8A18 | 0x8A1B |
| ST1 slot of a task the port switched out | 0x8A1B | 0x8A1B |
| Tasks created and finished per run | 178,938 | 178,944 |
| Wrong task parameter, failed create | 0, 0 | 0, 0 |
| Timer interrupts taken per run | 1,499,514 | 1,499,514 |
| Of those, inside the port's handlers | 12,584, 12,584, 12,585 | 0, 0, 0 |
| Smallest free stack of the short tasks (of 300 words) | 214 | 234 |

Three runs of 30 s for each image. Board: LAUNCHXL-F2800137 at 120 MHz, the image loaded into RAM (flash was not written). Port: TexasInstruments/c2000ware-FreeRTOS at commit 5e9bf20, folder `kernel/FreeRTOS/Source/portable/CCS/C2000_C28x`, FPU32 stack frame. Compiler cl2000 25.11.1.LTS at `-O2`, C2000Ware 26.02.00.00 (the commit and tool versions were noted at the time; the logs do not print them).

## What the value is

`pxPortInitialiseStack` writes ST1 (the C28x status register that holds INTM, the interrupt mask bit) twice into a new task's first stack frame. The second copy (`port.c` line 138) is the one the handler loads with `POP DP:ST1` before it restores the other registers. 0x8A18 has INTM = 0, so interrupts are enabled from that instruction until `IRET` (return from interrupt). 0x8A1B also sets DBGM, the bit that holds off debug events; its effect was not looked at separately. A task that the port itself switched out holds 0x8A1B there, with INTM = 1 (read from a sleeping task's stack, line `F switched-out task` in each log). [`port-st1.diff`](port-st1.diff) is the one-line change.

## How it was measured

[`st1test.c`](st1test.c) creates and deletes short tasks all the time (about 6,000 per second), so "first switch-in of a new task" happens thousands of times. A CPU timer 0 interrupt at 50 kHz ([`st1isr.asm`](st1isr.asm)) looks at its own return address: if it lies inside the port's assembly, the interrupt was taken while the port's code ran. The link file puts `portasm.obj` in its own section so the test knows that address range. Where the CPU stores the return address is found once at start, from an interrupt taken in a loop at a known address (line `C frame` in each log).

Every counted address in the handlers lies in `portYIELD_ISR` between the instruction after `POP DP:ST1` (0xA62D) and `NASP` (0xA649); 10,755 of them are at 0xA62D, the first instruction after interrupts turn on, which fits a timer interrupt that was already waiting. The listing is `yield-tail-disassembly.log`. The `nested` number in a log also counts hits in `getSTF`, a plain function at the start of `portasm` that task code calls (0xA57B to 0xA57E in the published image, 0xA577 to 0xA57A in the other; `portasm-symbols.log`). Those are not in a handler, so the table subtracts them: 1 per run as published, and all 1,423 to 1,425 with 0x8A1B. Why the count differs so much between the images was not looked into; the test is deterministic, so the timer's phase against the task loop repeats.

## Files

| File | What |
|---|---|
| `up-run1.log` to `up-run3.log` | `port.c` as published |
| `fix-run1.log` to `fix-run3.log` | 0x8A1B |
| `yield-tail-disassembly.log` | The end of `portYIELD_ISR` in the published image |
| `portasm-symbols.log` | Where `portasm`'s functions sit in each image |
| `st1test.c`, `st1isr.asm`, `st1_ram.cmd`, `FreeRTOSConfig.h` | The test |
| `build.sh` | Builds it for RAM: `FRT=<clone of the port's repository> [ST1FIX=1] ./build.sh` |
| `st1_run.py` | Loads the image into RAM, starts it and keeps the console |

In a log, the `T` lines are one per second (`nested` counts timer interrupts taken inside `portasm`, `minfree` is the smallest free stack), the `N` lines list each return address with its count, and `F` lines show the ST1 slot of a task.

## Limits

- No failure was seen. By the handler's design a nested interrupt in that stretch saves and restores everything; the measured cost is 20 words more stack on the new task.
- One chip, one compiler version, the FPU32 frame. The no-FPU and FPU64 frames were not run.
- Only timer 0 was recorded as the nested interrupt. A tick interrupt that switches tasks inside that stretch was not isolated.
- The first task of all starts through `portRESTORE_FIRST_CONTEXT`, which uses neither ST1 slot (read from the code, not measured).
- The loader script printed an error after it had started the program in each run (first lines of each log); the program ran.
- Flash was not written. It was read before and after the runs and hashed the same; that output is not saved in this folder.
