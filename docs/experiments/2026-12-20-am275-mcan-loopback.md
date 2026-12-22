<!-- experiment
id: E379
board: AUDIO-AM275-EVM
date: 2026-12-20
status: works
reached: board
line: Two AM2754 MCAN controllers in internal loopback move CAN FD frames with bit-rate switch at 1, 5 and 8 Mbps data rate with no lost frame, no payload mismatch and every error counter at 0, in 3 of 3 runs. One controller moves 9,506 64-byte frames a second at 8 Mbps and 22,609 8-byte frames; both together reach 1.95 to 1.99 times one, so the R5F polling loop keeps up.
stop: none
page: none
-->
# How many CAN FD frames a second do two AM2754 MCAN controllers move at 1, 5 and 8 Mbps?

Terms: [vocab](../vocab.md) (CAN FD, MCAN, bit-rate switch, loopback). Code and image: `am275-evm/mcan-loopback/`.

## Question

The AM2754 has two MCAN controllers. In internal loopback, with no cable and no transceiver, how many CAN FD frames a second do MCAN0 and MCAN1 move, alone and together, with 64-byte and 8-byte frames at a nominal 1 Mbps and a data rate of 1, 5 and 8 Mbps? Do any frames get lost or corrupted, and do the error counters stay at 0?

## What is public

- MCU+ SDK 12.01.00.28 example `drivers/mcan/mcan_loopback_interrupt`. Our program keeps its file name and adds a second instance (`overlay/`).
- AM275x TRM, MCAN chapter.

Bit timing used: MCAN clock 80 MHz. Nominal: prescaler 8, 1 + 6 + 3 time quanta (1 Mbps). Data: prescaler 8, 2 and 1 with 10, 8 and 10 time quanta (1, 5 and 8 Mbps). At 8 Mbps the transmitter delay compensation is on with `tdco = 7`.

## Expectation (before any run)

CAN FD frame time = about 42 bits at the nominal rate (arbitration, control, delimiters, ACK, EOF, interframe) plus the data-phase bits at the data rate (64 B: about 560 bits with CRC 21 and stuff bits; 8 B: about 100 bits with CRC 17).

- 64 B: 1 Mbps about 1,650 frames/s; 5 Mbps about 6,500; 8 Mbps about 8,900.
- 8 B: 1 Mbps about 7,000; 5 Mbps about 16,000; 8 Mbps about 18,000.
- Each within 20 percent (polling overhead, interframe gap, stuff bits).
- Both controllers together: about 2 times one if the R5F keeps up. If the 8 B cases at 5 and 8 Mbps fall short of 2 times, the CPU is the limit.
- Error counters 0, no bus-off, lost 0, bad 0.

## What happened (2026-12-21)

Three runs from a clean start, R5F0-0 polling, each case 1 s. Every run printed 24 checks `ok` and `FRL END core=r5f0 prog=mcan fails=0 PASS`. All 72 controller lines read `bad=0 lost=0 tec=0 rec=0 busoff=0`. The three runs agree to within 3 frames a second.

Frames a second, median of 3 runs:

| Frame | Data rate | MCAN0 | MCAN1 | Both | Expected, one | One over expected | Both over one |
|---|---|---:|---:|---:|---:|---:|---:|
| 64 B | 1 Mbps | 1,661 | 1,661 | 3,307 | 1,650 | 1.01 | 1.99 |
| 64 B | 5 Mbps | 6,768 | 6,768 | 13,268 | 6,500 | 1.04 | 1.96 |
| 64 B | 8 Mbps | 9,506 | 9,506 | 18,489 | 8,900 | 1.07 | 1.95 |
| 8 B | 1 Mbps | 7,617 | 7,616 | 15,109 | 7,000 | 1.09 | 1.98 |
| 8 B | 5 Mbps | 19,351 | 19,347 | 37,905 | 16,000 | 1.21 | 1.96 |
| 8 B | 8 Mbps | 22,609 | 22,607 | 44,138 | 18,000 | 1.26 | 1.95 |

Rows: `am275-evm/mcan-loopback/RESULTS-ROWS.csv`. Logs: `am275-evm/logs/mcan-1.txt` to `-3.txt`.

Against the expectation:

- 8 Mbps works with `tdco = 7` in loopback: no errors at either frame size, so the fallback (trying other `tdco` values) was not needed.
- 64-byte frames are within 7 percent of the frame-time estimate. 8-byte frames run 21 and 26 percent faster than estimated at 5 and 8 Mbps, just past the 20 percent band. The estimate's fixed 42 nominal bits per frame is too high for a short frame.
- Both controllers together give 1.95 to 1.99 times one controller, so the R5F polling loop is not the limit, even at 44k frames a second. The 8-byte cases at 5 and 8 Mbps fall short of 2 times by 4 to 5 percent.
- At 8 Mbps a 64-byte frame takes 105 us, against 602 us at 1 Mbps: the data phase is what the bit-rate switch speeds up.

## If you see this

- Errors only at 8 Mbps data rate: check the transmitter delay compensation. `tdco = 7` with an 80 MHz MCAN clock and 10 time quanta per data bit works in internal loopback. A real bus with a transceiver needs its own value, which was not tested here.
- `lastErr=7` on every line is the "no change" code, not an error.
