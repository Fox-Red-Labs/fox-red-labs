# CoreMark raw reports (scrubbed)

Terms: [docs/vocab.md](../../docs/vocab.md). Page: [README.md](README.md). Each block is one run of one image on one board. Nothing was re-run to make this file: the blocks come from the stored reports of the runs behind the rows in `data/results/<board>.csv`.

What was taken out: the flash tool's output (it names the debug probe and the lab's folders), the host's clock time and load average, the line the CC1354P10 terminal prints with the board's radio address, and terminal escape codes. Nothing else was changed, and no number was edited.

What each block shows, and the two rules it is checked against (CoreMark's README, "Run and reporting rules"):

- The run is at least 10 seconds: `Total ticks` divided by the clock is the timed seconds. The board's own `Total time (secs)` line is the same figure rounded down to a whole second (16 for a 16.4 s run), and `Iterations/Sec` on the MSPM0 boards is then a whole number (187 for 182.8). The tables use ticks and clock, not those two lines.
- The result is valid: `Correct operation validated` is printed by CoreMark's own checks (the three CRCs below equal the values CoreMark expects for the performance seeds: `crclist 0xe714`, `crcmatrix 0x1fd7`, `crcstate 0x8e3a`).

The MSPM0G3519, MSPM0G5187 and MSPM33C321A blocks can be decoded again: save one block's lines to a file and run `python3 portability/coremark/run_coremark.py --check <file>`. The `cm_result:` line holds the RAM words the board's program fills in: magic `c0de0001`, clock in Hz, clock status, cycles low, cycles high (the MSPM33C321A has no clock-status word). On the MSPM0 boards `mclkcfg:` is the `SYSCTL MCLKCFG` register, whose bits 11 to 8 are the `FLASHWAIT` field: `00010210` gives 2. The check prints `valid=False` for the MSPM33C321A blocks because their stored logs lack the validation line (explained there).

## LP-MSPM0G3519, -O3, 80 MHz, 3k iterations, flash wait states 2 (field value)

### Run 1

```
board: mspm0g3519
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e496ee8 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313435368
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

### Run 2

```
board: mspm0g3519
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e496ee8 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313435368
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

### Run 3

```
board: mspm0g3519
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e496ee8 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313435368
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

## LP-MSPM0G5187, -O3, 80 MHz, 3k iterations, flash wait states 2 (field value)

### Run 1

```
board: mspm0g5187
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e42f10d 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313009933
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

### Run 2

```
board: mspm0g5187
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e42f10f 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313009935
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

### Run 3

```
board: mspm0g5187
build: build-O3-80
cm_result: c0de0001 04c4b400 22202a10 4e42f10f 00000000
mclkcfg: 00010210
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1313009935
Total time (secs): 16
Iterations/Sec   : 187
Iterations       : 3000
Compiler version : TI Arm Clang 5.1.1.LTS
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb, bare metal, clock 80 MHz
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xcc42
Correct operation validated. See README.md for run and reporting rules.
```

## LP-MSPM33C321A, -O3, 160 MHz, 9k iterations, flash wait states 2 (from the row; not in these reports)

These three runs come from one stored loop log that kept only the RAM words and the lines from `Total ticks` to `crcfinal`. The `Correct operation validated` line, the flags line and the iterations-a-second line from the board are not in it. Validity here rests on the three seed CRCs, which equal CoreMark's expected values, and the final CRC `0x382f` repeating on all three runs. The board's `Iterations/Sec` line (544.053084) is the same figure as 9000 x 160,000,000 / 2,646,800,546.

### Run 1

```
board: mspm33c321a
build: build-O3-160
cm_result: c0de0001 09896800 9dc2f8a2 00000000 9dc2f8a2 00000000 000002c5 0006f88d 000048ea 00000000 9dc3418c 00000000 00000000 00000001 00000000 00000000
Total ticks      : 2646800546
Iterations/Sec   : 544.053084
Iterations       : 9000
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x382f
```

### Run 2

```
board: mspm33c321a
build: build-O3-160
cm_result: c0de0001 09896800 9dc2f8a2 00000000 9dc2f8a2 00000000 000002c5 0006f88d 000048ea 00000000 9dc3418c 00000000 00000000 00000001 00000000 00000000
Total ticks      : 2646800546
Iterations/Sec   : 544.053084
Iterations       : 9000
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x382f
```

### Run 3

```
board: mspm33c321a
build: build-O3-160
cm_result: c0de0001 09896800 9dc2f8a2 00000000 9dc2f8a2 00000000 000002c5 0006f88d 000048ea 00000000 9dc3418c 00000000 00000000 00000001 00000000 00000000
Total ticks      : 2646800546
Iterations/Sec   : 544.053084
Iterations       : 9000
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x382f
```

## CC boards, -O3, TI Arm Clang 5.1.1, USB power

These come from the serial reports kept in each board's `baremetal/results/` folder, which this copy does not carry. Only the header lines that give the clock and flash wait states, and the CoreMark block, are kept. The CC1354P10 reports print the board name `lp_em_cc2340r5` on their `I,board` line (the two boards build from one source file); the folder and the table row name the CC1354P10.

### LP-EM-CC2755P10, 96 MHz, 5k iterations, boot 1

```
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos, empty example + UART2
I,cpu_hz,96000000,ClockP_getCpuFreq
I,vims_flws1t,6,flash 1T wait states register
I,vims_flws2t,6,flash 2T wait states register
I,fcfg_flws1t,6,6,factory trim initial and final
I,fcfg_flws2t,12,6,factory trim initial and final
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1125936510
Total time (secs): 11.728505
Iterations/Sec   : 426.311782
Iterations       : 5000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xbd59
Correct operation validated. See README.md for run and reporting rules.
```

### LP-EM-CC2755P10, boot 2 (stored as r3)

```
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos, empty example + UART2
I,cpu_hz,96000000,ClockP_getCpuFreq
I,vims_flws1t,6,flash 1T wait states register
I,vims_flws2t,6,flash 2T wait states register
I,fcfg_flws1t,6,6,factory trim initial and final
I,fcfg_flws2t,12,6,factory trim initial and final
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1125937136
Total time (secs): 11.728512
Iterations/Sec   : 426.311545
Iterations       : 5000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xbd59
Correct operation validated. See README.md for run and reporting rules.
```

### LP-EM-CC2755P10, boot 3 (stored as r4)

```
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos, empty example + UART2
I,cpu_hz,96000000,ClockP_getCpuFreq
I,vims_flws1t,6,flash 1T wait states register
I,vims_flws2t,6,flash 2T wait states register
I,fcfg_flws1t,6,6,factory trim initial and final
I,fcfg_flws2t,12,6,factory trim initial and final
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 1125933341
Total time (secs): 11.728472
Iterations/Sec   : 426.312982
Iterations       : 5000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0xbd59
Correct operation validated. See README.md for run and reporting rules.
```

### LP-CC1354P10-1, 48 MHz, 2k iterations, run 1

```
I,board,lp_em_cc2340r5
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos, empty example + UART2
I,cpu_hz,48000000,ClockP_getCpuFreq
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 480189742
Total time (secs): 10.003953
Iterations/Sec   : 199.920972
Iterations       : 2000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x4983
Correct operation validated. See README.md for run and reporting rules.
```

### LP-CC1354P10-1, run 2

```
I,board,lp_em_cc2340r5
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos, empty example + UART2
I,cpu_hz,48000000,ClockP_getCpuFreq
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 480189565
Total time (secs): 10.003949
Iterations/Sec   : 199.921046
Iterations       : 2000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x4983
Correct operation validated. See README.md for run and reporting rules.
```

### LP-CC1354P10-1, run 3

```
I,board,lp_em_cc2340r5
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos, empty example + UART2
I,cpu_hz,48000000,ClockP_getCpuFreq
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 480190231
Total time (secs): 10.003963
Iterations/Sec   : 199.920768
Iterations       : 2000
Compiler version : TI Arm Clang 5.1.1
Compiler flags   : -O3 -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x4983
Correct operation validated. See README.md for run and reporting rules.
```

### LP-EM-CC2340R5, 48 MHz, 2k iterations, one run (Cortex-M0+)

```
I,board,lp_em_cc2340r5
I,optimization,-O3
I,compiler,TI Arm Clang TI Clang 22.1.6 (source path removed)
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos, empty example + UART2
I,cpu_hz,48000000,ClockP_getCpuFreq
I,vims_flws1t,2,flash 1T wait states register
I,vims_flws2t,2,flash 2T wait states register
I,fcfg_flws1t,2,2,factory trim initial and final
I,fcfg_flws2t,5,2,factory trim initial and final
--- CoreMark output ---
2K performance run parameters for coremark.
CoreMark Size    : 666
Total ticks      : 864141405
Total time (secs): 18.002946
Iterations/Sec   : 111.092929
Iterations       : 2000
Compiler version : TI Arm Clang TI Clang 22.1.6 (source path removed)
Compiler flags   : -O3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb
Memory location  : STACK
seedcrc          : 0xe9f5
[0]crclist       : 0xe714
[0]crcmatrix     : 0x1fd7
[0]crcstate      : 0x8e3a
[0]crcfinal      : 0x4983
Correct operation validated. See README.md for run and reporting rules.
```

