# Results: OpenBLT on the LP-MSPM0G5187

Terms: [vocab](../../docs/vocab.md). Measured 2026-12-14, one board, three proof runs (`logs/run1.txt` to `run3.txt`). 1 kB = 1,024 bytes. The proof logs label sizes in 1,000-byte kB: 51.5 kB there is the 50.3 kB here (the byte counts are in `logs/size.txt`). Expectation written first: `EXPECTATION.txt`.

| Quantity | Value | How | Expected | Verdict |
|---|---|---|---|---|
| Bootloader flash | 7.3 kB (8 kB reserved) | `tiarmsize`, `logs/size.txt` | within 10 percent of 7.4 kB (G071 demo) | held |
| Bootloader RAM | 2.4 kB incl. 1 kB stack, +64 bytes statistics block | `tiarmsize` | not stated | n/a |
| Sector erase | 2.56 ms (51,147 to 51,183 us per 20 sectors; 7,675 to 7,682 us per 3) | SysTick on the chip | 2.56 ms | held |
| 64-bit program | 65.3 us per word (420,467 to 420,492 us (420,479, 420,492, 420,467; median 420,479) over 6442 programmed 8-byte words) | SysTick on the chip | 66 us | held |
| Flash time per 1 kB, erase plus program | 10.9 ms | computed from the two lines above | about 11 ms | held |
| Download, 50.3 kB | 5.896, 5.896, 5.905 s | BootCommander wall time on the Mac, reset to exit | 6 to 8 s | beat it: 8.5 kB/s end to end, about 9.3 kB/s on the link (82 percent of the 11.25 kB/s wire rate) after 0.47 s of flash |
| Download, 2.3 kB | 0.495, 0.496, 0.493 s | same | 0.4 to 0.7 s (plus up to 1 s) | held; the connect does not wait for the end of the window |
| Timer start to jump | 1,000,010 us in 3 of 3 | board counters | 1,000 ms plus under 1 ms | held |
| Reset end to first console byte | 0.998 to 0.999 s, 9 of 9 | Mac clock | 1.010 to 1.030 s | missed low by 11 to 32 ms; the reset call can return before the chip leaves reset, cause not checked |
| Proof | 10 of 10 checks, 3 of 3 runs | `host/proof.py` | 3 of 3 | held |
| Clock against the Mac | 0.998839 board s per Mac s (0.116 percent slow) | line fit, 330 lines over 329.4 s | not stated | outside 0.1 percent: row written |

What the checks cannot resolve: the Mac clock times include the probe's serial bridge, with a few ms of jitter, so the 0.49 s figure is good to about 10 ms. The long download erased 20 sectors (`logs/run1.txt` to `run3.txt`); why 20 is not checked (suspected: the driver erases only sectors that are not blank). A download onto a fully used application area erases up to 52 sectors, 80 ms more (computed, not run). The one 0.90 s first download (run 1, step 1) was not repeated or explained.
The interruption is a killed host process. No reset during a block write, no power cut and no image larger than the 120 kB region were run.
