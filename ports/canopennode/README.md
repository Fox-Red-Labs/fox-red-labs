# CANopenNode on the LP-MSPM0G3519, in internal loopback

CANopenNode v4.1 (Apache-2.0, commit `ac21407`, in `third-party/canopennode`) runs on the LP-MSPM0G3519 development kit's CAN FD controller (MCAN) with no CANopenNode file edited. One 31.7 kB image holds a CANopen device (heartbeat producer, one TPDO, SDO server) and, on the same stack, an SDO client and heartbeat consumer. The controller is in internal loopback, so the node talks to itself. A Mac script passed 21 of 21 checks in each of 3 runs. It was never on a real bus: no transceiver, no second node.

```text
ok   1,000 SDO expedited write+read pairs (u8, u16, u32), every value compared: 1000 of 1000 pairs match
ok   segmented SDO, 200 byte object written and read back, byte for byte
ok   read of missing object 0x5555 aborts with 0x06020000
ok   TPDO count at 50 ms for 10 s on the Mac clock: 201 TPDOs, counter 1..201 consecutive
CANOPEN CHECK: PASS  (21 checks passed, 0 failed)       (logs/run1.txt, run2.txt, run3.txt)
```

Terms: [vocab](../../docs/vocab.md). **CANopen** is a higher-layer protocol on CAN. **SDO** reads and writes entries of a device's object dictionary (the table of its settings and values). **TPDO** is a process-data frame a device sends by itself. **NMT** is the network state control (start, stop). 1 kB = 1,024 bytes. Checked 2026-12-05 with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, xPack OpenOCD 0.12.0-7, pyserial 3.5.

## Numbers

| What | Number | Method |
|---|---|---|
| Flash | 31.7 kB | map file, `.text`, `-Os`; includes the DriverLib calls, a small printf and the console |
| RAM | 10.9 kB | map file: 8.9 kB static plus the 2 kB stack reserved |
| Heartbeat period | 248.5 ms mean (248.6, 248.7, 248.4) | 121 heartbeats over 30 s on the Mac's clock; the board's own timestamps give 250.0 ms, because the oscillator that drives its tick runs about 0.56 % fast (see "The board's tick" below). Single intervals vary 95 to 422 ms through the USB serial port |
| SDO round trip, 4 byte read | 799 us mean (min 787, max 856) | board's microsecond counter, 1,000 per run, client and server in one loop |
| SDO round trip, 4 byte write | 817 us mean (min 725, max 918) | same |
| Segmented 200 byte read / write | 21.6 ms / 19.5 to 19.6 ms | one transfer, 29 segments, 3 runs |
| Frames per second, classic, 500 kbit/s | 4,169 | 3,000 back-to-back 8 byte frames, each returned and compared; the 3 runs agree within 3 frames a second |
| Frames per second, classic, 1 Mbit/s | 8,338 | same, identical in 3 runs |
| CAN FD, 500 kbit/s arbitration, 2 / 5 / 8 / 10 Mbit/s data | 8,622 / 11,760 / 12,938 / 13,386 | same, 8 byte payload, run 2 shown |
| CAN FD, 1 Mbit/s arbitration, 10 Mbit/s data | 18,340 | same |

The loopback accepted every rate tried, up to 10 Mbit/s data, which is 4 time quanta a bit on the 40 MHz CAN clock. Faster rates were not tried. Loopback ignores the pins, so these numbers leave out transceiver and cable delay and say nothing about a real bus at those rates. The CPU runs at 32 MHz (SysConfig default). Every row is in `RESULTS-ROWS.csv`. EXPECTATION.txt, written before the counted runs, expected 28 to 36 kB, 9 to 13 kB and 0.6 to 1.0 ms; all three held.

## What is here

- `board/CO_driver_target.h`, `board/CO_driver.c`: the CANopenNode driver for MCAN, written from upstream's `example/CO_driver_blank.c`. Standard frames only; matching against the stack's receive buffers is in software, the controller accepts every standard identifier into FIFO 0 and rejects extended ones. Transmit goes through an 8 element hardware FIFO with the stack's own queue behind it. Bit timing is calculated from a rate in kbit/s (`CO_CAN_setRates`).
- `board/canopen.syscfg`: pins PA12 (CAN TX), PA13 (CAN RX), the 40 MHz crystal as CAN clock, UART0 on PA10 and PA11, red LED PA0.
- `board/gen_od.py`, `board/OD.c`, `board/OD.h`: the object dictionary. It starts from the dictionary CANopenEditor generated for upstream's `example/DS301_profile.xpd` and adds objects in the generator's own format with a script, because CANopenEditor was not installed (it needs mono or .NET). Added: 0x1017 = 250 ms, consumer entry for node 10, TPDO1 (event driven) mapping 0x2000, and objects 0x2000 (u32 counter), 0x2001 (u8), 0x2002 (u16), 0x2003 (u32), 0x2010 (200 byte string).
- `board/main.c`: node 10, console and event log.
- `build.sh`, `host/canopen_test.py`, `logs/`, `RESULTS-ROWS.csv`, `EXPECTATION.txt`.

Changes to upstream: none. Configuration is in `CO_driver_target.h` (SDO client with segmented transfers, NMT master, heartbeat consumer, no LSS or LED object).

## Build, flash, run

```bash
cd ports/canopennode && bash build.sh        # out/canopen.out, about 20 s
python3 tools/preflight_image.py mspm0g3519 ports/canopennode/out/canopen.out
python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>
python3 tools/frl/frl.py flash --board mspm0g3519 --image ports/canopennode/out/canopen.out --probe <serial>
python3 -m venv venv && venv/bin/pip install pyserial
venv/bin/python3 host/canopen_test.py --port <port>
```

`tools/frl/` is in this repository. `<port>` is the probe's first serial port. The console is the probe's serial port at 115200 baud. Events print as `BOOT`, `HB`, `TPDO`, `STATE`, `EMCY` lines. Commands: `help`, `info`, `log 0|1|2`, `nmt start|stop|pre|rcomm|rnode`, `rd <index> <sub>` (hex), `wr <index> <sub> <hex bytes>`, `rate <ms>` (TPDO rate), `rtt r|w <n>`, `bench <nominal kbps> <data kbps> <frames>`, `raw <id> <hex>`, `reboot`.

## The line

MSPM0 SDK 2.11.00.07 has MCAN examples for this board (`mcan_loopback`, `mcan_single_message_tx`, `mcan_message_rx`); no CANopen example was found in it. What was done: took the loopback example's SysConfig and register set-up, wrote the CANopenNode driver around it. What broke: (1) every frame with an identifier of 0x600 or above vanished, so SDO never answered. Cause: SysConfig's init leaves a one-element standard filter list at message RAM address 0, `DL_MCAN_msgRAMConfig` skips the filter registers when the list size is 0, and the driver had put the receive FIFO on the same address, so the filter was garbage. Fix: give the filter lists their own addresses and write an accept-all filter element. Cost: about 40 minutes. (2) The TPDO never went out: writing the mapped object does not request it; the application calls `OD_requestTPDO`. Verdict: works in loopback; the driver's receive and transmit paths on a real bus, error handling, bus-off recovery and sleep are untested.

## What a real two-node bus needs

The LaunchPad has no CAN transceiver (the user guide SLAU947 lists none; the SDK's MCAN examples say to wire the pins to a TCAN1042DEVM evaluation module). CAN0 TX is PA12 on header J4 pin 32 and CAN0 RX is PA13 on J4 pin 31 (also named so in the SDK README: `J4_32`, `J4_31`); no CANH or CANL pin exists on the board. J13 is the jumper block that routes PA10 and PA11 to the probe, and these CAN pins are not on it. Two nodes need a 3.3 V transceiver board on each (TX to J4 pin 32, RX to J4 pin 31, 3.3 V and ground), CANH to CANH and CANL to CANL, and 120 ohm termination at both ends. The driver would then run with `lpbkModeEnable` left off. This was not tried.

## The board's tick

The 1 ms tick comes from SysTick on SYSOSC, the chip's internal 32 MHz oscillator, with its frequency correction loop (FCL) off, which is how SysConfig leaves it. Against the 32.768 kHz crystal, SysTick runs 0.559 percent fast over 840 s (ratio 1.005592, 1.69k samples, nothing lost). A timer on the bus clock gives the same ratio, so the 32k-cycle tick arithmetic is right and the oscillator itself is fast. The 40 MHz crystal agrees with the 32.768 kHz crystal to 0.0075 percent, and the Mac clock agrees with the 32.768 kHz crystal to 0.007 percent, so the reference is good. The data sheet (SLASFA2C, section 7.9.1, SYSOSC, footnote 5) allows -2.6 to +1.8 percent for the factory-trimmed 32 MHz oscillator with the loop off, over -40 to 125 C, so +0.56 percent is inside the limit. Rows are in `RESULTS-ROWS.csv`; method and raw lines are in `tickcheck/`.

With the loop on, the tick got worse, not better: SysTick ran 0.970 percent fast against the 32.768 kHz crystal over 660 s (ratio 1.009701). The set-up: the public schematic of the board (LP-MSPM0G3519 user's guide, SLAU947) shows R2, 100 kohm 0.1 percent, between the ROSC pin (PA2) and ground, as the data sheet asks (section 7.9.1 footnote 1: 100 kohm to VSS); the test program sets the loop and the external-resistor bit together (`SETUSEFCL` and `SETUSEEXRES` in `SYSOSCFCLCTL`), nothing else uses PA2, and the status register read back loop mode on. The unit's own R2 was not looked at, and the room and die temperature were not logged. The data sheet's 25 C figure for a 0.1 percent, 25 ppm resistor is -0.7 to +0.78 percent, so +0.970 is outside it (it is inside the -40 to 105 C figure of +1.4 percent, which is the wrong comparison at a bench temperature). The cause is not explained. One more unexplained reading: the chip's frequency clock counter, which counts SYSOSC against the 32.768 kHz crystal, read the oscillator 0.12 percent above what the timers show with the loop off (+0.683 percent against +0.559) and 0.54 percent below with it on (+0.430 against +0.970).

A second set of 10-minute line fits against the Mac clock (same image; rows in `RESULTS-ROWS-secondlook-2026-12-07.csv`, logs `../armink-libs/logs/g3519-secondlook-tick-fit*.txt`): loop off +0.498 percent, loop on with the ROSC pin +0.968, loop on with the internal resistor (after a boot reset) +0.934. The 32.768 kHz crystal's timer reads +0.006 to +0.013 against the Mac in each. The loop raises the tick by 0.44 to 0.47 percent whichever resistor it uses, so the board's ROSC resistor is not what makes it fast; the loop's own result on this unit is. Loop off read +0.56 percent on 2026-12-05 and +0.50 on 2026-12-07 (temperature not logged).

The frequency counter still disagrees with the timers in both loop states: +0.125 percent above them with the loop off, and 0.53 and 0.54 percent below them with it on (external and internal resistor). Which instrument is wrong was not settled.
