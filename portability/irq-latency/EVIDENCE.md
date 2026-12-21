# Raw reports behind the interrupt-latency rows

Each block is the RAM read-out of one loaded build, as the debugger printed it: the 11 words of `struct tm` that start at the symbol `tm`. The G3507 read printed a twelfth word that is not part of the result, and a decimal copy of the words in square brackets. Only the result lines are kept. No host paths or probe serials were in them. Terms: [docs/vocab.md](../../docs/vocab.md).

How to read a block: word 0 is `7141e001` when the program finished. Word 1 is the CPU clock in hertz. Word 7 is the cost of two back-to-back timer reads. Words 8, 9 and 10 are the best and the worst interrupt latency in cycles and the number of samples taken (200). The decoded line under each block gives those words in decimal.

What is not here, and why:

- **MSPM0C1104, MSPM0G3519 and MSPM0G5187: no raw report exists.** Their stored rows (23 to 25, 31 to 34 and 36 to 40 cycles) cite the program source or a run script, not a captured read-out. Those three rows are stored values only.
- **One report per build.** Each block is one load of one build. The L2228 row says the three loads of each build agreed; only one report per build was kept.
- **The count of three in the rows is the three builds** (-O3, -O2, -Os), one load each, for every board in the table.

## LP-MSPM0G3507, 80 MHz

### -O3

```
0x202000bc: 7141e001 04c4b400 22202a10 000009ba 0000006f 0000006f 00000064 00000002
0x202000dc: 0000001f 0000001f 000000c8 0000000e
[1900142593, 80000000, 572533264, 2490, 111, 111, 100, 2, 31, 31, 200, 14]
```

Decoded: clock 80,000,000 Hz, best 31 cycles, worst 31 cycles, samples 200.

### -O2

```
0x202000bc: 7141e001 04c4b400 22202a10 000009bb 0000006f 0000006f 00000064 00000002
0x202000dc: 00000024 00000024 000000c8 00fcc2b1
[1900142593, 80000000, 572533264, 2491, 111, 111, 100, 2, 36, 36, 200, 16564913]
```

Decoded: clock 80,000,000 Hz, best 36 cycles, worst 36 cycles, samples 200.

### -Os

```
0x202000bc: 7141e001 04c4b400 22202a10 00000ed8 00000190 00000320 00000070 00000002
0x202000dc: 0000001d 0000001d 000000c8 00f887e7
[1900142593, 80000000, 572533264, 3800, 400, 800, 112, 2, 29, 29, 200, 16287719]
```

Decoded: clock 80,000,000 Hz, best 29 cycles, worst 29 cycles, samples 200.

## LP-MSPM0L1306, 32 MHz

### -O3

```
0x20000000: 7141e001 01e84800 00000800 00000899 0000006b 00000069 00000064 00000003
0x20000020: 00000019 00000019 000000c8
```

Decoded: clock 32,000,000 Hz, best 25 cycles, worst 25 cycles, samples 200.

### -O2

```
0x20000000: 7141e001 01e84800 00000800 00000899 0000006b 00000069 00000064 00000003
0x20000020: 0000001c 0000001c 000000c8
```

Decoded: clock 32,000,000 Hz, best 28 cycles, worst 28 cycles, samples 200.

### -Os

```
0x20000000: 7141e001 01e84800 00000800 00000af0 00000190 00000514 00000070 00000002
0x20000020: 00000019 00000019 000000c8
```

Decoded: clock 32,000,000 Hz, best 25 cycles, worst 25 cycles, samples 200.

## LP-MSPM0L2228, 32 MHz

### -O3

```
7141e001
01e84800
00013800
00000709
0000006a
00000069
00000064
00000003
00000025
00000025
000000c8
```

Decoded: clock 32,000,000 Hz, best 37 cycles, worst 37 cycles, samples 200.

### -O2

```
7141e001
01e84800
00013800
000005dd
0000006a
00000069
00000064
00000003
00000021
00000022
000000c8
```

Decoded: clock 32,000,000 Hz, best 33 cycles, worst 34 cycles, samples 200.

### -Os

```
7141e001
01e84800
00013800
00000b54
00000190
00000320
00000076
00000002
00000021
00000022
000000c8
```

Decoded: clock 32,000,000 Hz, best 33 cycles, worst 34 cycles, samples 200.
