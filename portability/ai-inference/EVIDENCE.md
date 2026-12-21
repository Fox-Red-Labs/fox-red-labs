# Raw reports behind the room-occupancy timings

Every number on [README.md](README.md) was decoded from a report below by `python3 portability/ai-inference/run_occ.py --check`. Each block has a heading `### <board>, <row variant>, <which run>`, the file it was copied from, and the text unchanged except that probe serials are masked as `<probe>`. Where a file holds more than the result (the PQC lines of the AM243x program, the flash tool's log, the per-call cycles of the NPU images), the note under the heading says what was left out. A row variant is the `variant` column of `data/results/<board>.csv` (test `ai_occ_latency`).

How to read them:

- **MSPM0 result blocks** (MSPM0G3507, G3519, G5187, L1306, L2228) are words read from RAM after the run. Word 0 `0cc00001` means finished, word 1 is the CPU clock in Hz, word 2 the cost of two back-to-back timer reads in cycles. Each model then has eight words: mismatches, windows with the right class (`14` hex is 20), network cycles (fewest, most), quantize-input cycles (fewest, most), and the whole call in cycles (fewest, most). The row value is the fewest whole-call cycles divided by the clock. A fewest is the best of 5 calls on the best of the 20 test windows; the most is the same on the slowest window.
- **CC and AM243x reports** are text. `R,occ,<model>_run,<n>` is the whole-call cycles (fewest of the 20 windows, best of 5) and `max=` is the slowest window.
- **NPU and NNC CPU images** (MSPM0G5187) hold: magic `0cc0a0b1` (NPU) or `0cc0a001` (CPU), clock, timer cost, windows right (`14` is 20), then the fewest and most cycles of the model call.
- **AM13E230 NNC lines** are the decoded line of each run: `min` and `max` are the fewest and most cycles over the 20 windows.

Cycles are ticks of the CPU's own clock. Each board's clock and compiler are in the README table.


### am243x, occ_cnn_500-c-o3, run 1
Source: `am243x/bench/occupancy/occ-occ_cnn_500-o3-r1.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
BENCH START pqc-am243x
I,pass,12
I,build,am243x-pqc-both-o3
I,optimization,-O3
I,compiler,TI Arm Clang 4.0.4
I,cpu_hz,800000000,nominal 799.98 MHz by the README fit
I,timer,R5F PMU CCNT, 1 tick = 1 CPU cycle, extended to 64 bit
I,rand,fixed-seed generator
I,stack_size_bytes,98304
I,results,kat pass
BENCH DONE
OCC model=occ_cnn_500 class_ok=20/20 bad=0 overhead=7 runq=89229..89229 quant=6263..6263 run=95661..95664
OCC DONE
```

### am243x, occ_cnn_500-c-o3, run 2
Source: `am243x/bench/occupancy/occ-occ_cnn_500-o3-r2.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_500 class_ok=20/20 bad=0 overhead=7 runq=89229..89237 quant=6263..6263 run=95661..95672
OCC DONE
```

### am243x, occ_cnn_500-c-o3, run 3
Source: `am243x/bench/occupancy/occ-occ_cnn_500-o3-r3.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_500 class_ok=20/20 bad=0 overhead=7 runq=89229..89229 quant=6263..6263 run=95661..95664
OCC DONE
```

### am243x, occ_cnn_2k-c-o3, run 1
Source: `am243x/bench/occupancy/occ-occ_cnn_2k-o3-r1.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_2k class_ok=20/20 bad=0 overhead=7 runq=254559..254559 quant=6230..6230 run=260800..260802
OCC DONE
```

### am243x, occ_cnn_2k-c-o3, run 2
Source: `am243x/bench/occupancy/occ-occ_cnn_2k-o3-r2.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_2k class_ok=20/20 bad=0 overhead=7 runq=254559..254566 quant=6223..6230 run=260800..260802
OCC DONE
```

### am243x, occ_cnn_2k-c-o3, run 3
Source: `am243x/bench/occupancy/occ-occ_cnn_2k-o3-r3.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_2k class_ok=20/20 bad=0 overhead=7 runq=254559..254559 quant=6230..6230 run=260800..260802
OCC DONE
```

### am243x, occ_cnn_8k-c-o3, run 1
Source: `am243x/bench/occupancy/occ-occ_cnn_8k-o3-r1.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_8k class_ok=20/20 bad=0 overhead=7 runq=1075360..1075462 quant=6237..6287 run=1094832..1094999
OCC DONE
```

### am243x, occ_cnn_8k-c-o3, run 2
Source: `am243x/bench/occupancy/occ-occ_cnn_8k-o3-r2.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_8k class_ok=20/20 bad=0 overhead=7 runq=1075351..1075455 quant=6237..6287 run=1094860..1094999
OCC DONE
```

### am243x, occ_cnn_8k-c-o3, run 3
Source: `am243x/bench/occupancy/occ-occ_cnn_8k-o3-r3.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_8k class_ok=20/20 bad=0 overhead=7 runq=1075399..1075491 quant=6231..6287 run=1094939..1095018
OCC DONE
```

### am243x, occ_cnn_30k-c-o3, run 1
Source: `am243x/bench/occupancy/occ-occ_cnn_30k-o3-r1.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_30k class_ok=20/20 bad=0 overhead=7 runq=4022733..4025216 quant=6342..6910 run=4072488..4075223
OCC DONE
```

### am243x, occ_cnn_30k-c-o3, run 2
Source: `am243x/bench/occupancy/occ-occ_cnn_30k-o3-r2.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_30k class_ok=20/20 bad=0 overhead=7 runq=4021937..4026345 quant=6344..6960 run=4071787..4074912
OCC DONE
```

### am243x, occ_cnn_30k-c-o3, run 3
Source: `am243x/bench/occupancy/occ-occ_cnn_30k-o3-r3.log`. Lines `R,pqc,...` of the same program (a different test) are left out.

```
OCC model=occ_cnn_30k class_ok=20/20 bad=0 overhead=7 runq=4021277..4025086 quant=6289..6870 run=4072258..4076530
OCC DONE
```

### cc1354p10, occ_cnn_all-c-o3, run 1
Source: `cc1354p10/bench/results/ai_occ_c-O3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc1354p10-ai_occ_c-O3-20261007203551
I,board,lp_cc1354p10_1
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,33,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,111631,ok,max=111740;runq_min=106118;runq_max=106172;quant_min=5648;quant_max=5702;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,298766,ok,max=298868;runq_min=293262;runq_max=293360;quant_min=5675;quant_max=5739;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1240286,ok,max=1240372;runq_min=1234667;runq_max=1234735;quant_min=5754;quant_max=5777;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,4629151,ok,max=4629284;runq_min=4625108;runq_max=4625250;quant_min=5765;quant_max=5794;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1386687310
BENCH DONE
```

### cc1354p10, occ_cnn_all-c-o3, run 2
Source: `cc1354p10/bench/results/ai_occ_c-O3.run2.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc1354p10-ai_occ_c-O3-20261007203551
I,board,lp_cc1354p10_1
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,33,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,111631,ok,max=111740;runq_min=106121;runq_max=106172;quant_min=5652;quant_max=5702;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,298768,ok,max=298861;runq_min=293289;runq_max=293328;quant_min=5672;quant_max=5742;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1240289,ok,max=1240381;runq_min=1234635;runq_max=1234740;quant_min=5749;quant_max=5775;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,4629175,ok,max=4629353;runq_min=4625090;runq_max=4625270;quant_min=5765;quant_max=5784;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1386687741
BENCH DONE
```

### cc1354p10, occ_cnn_all-c-o3, run 3
Source: `cc1354p10/bench/results/ai_occ_c-O3.run3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc1354p10-ai_occ_c-O3-20261007203551
I,board,lp_cc1354p10_1
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,33,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,111631,ok,max=111740;runq_min=106118;runq_max=106172;quant_min=5648;quant_max=5702;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,298766,ok,max=298868;runq_min=293262;runq_max=293360;quant_min=5675;quant_max=5739;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1240286,ok,max=1240372;runq_min=1234667;runq_max=1234735;quant_min=5754;quant_max=5777;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,4629151,ok,max=4629284;runq_min=4625108;runq_max=4625250;quant_min=5765;quant_max=5794;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1386687310
BENCH DONE
```

### cc2340r5, occ_cnn_all-c-o3, run 1
Source: `cc2340r5/bench/results/ai_occ_c-O3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2340r5-ai_occ_c-O3-20261007202524
I,board,lp_em_cc2340r5
I,optimization,model archives from mcu-bench/edgeai (-O3, TI Arm Clang 4.0.4); harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,43,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,337592,ok,max=347174;runq_min=240465;runq_max=240481;quant_min=103366;quant_max=111808;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,796239,ok,max=799468;runq_min=682569;runq_max=682572;quant_min=110143;quant_max=112313;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,3031746,ok,max=3037021;runq_min=2916412;runq_max=2916435;quant_min=106692;quant_max=111282;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,10985010,ok,max=10987685;runq_min=10848575;runq_max=10848581;quant_min=110441;quant_max=112732;class_ok=20_of_20;bad=0
I,stack_used,1492,of 4096
I,results,4,0 failed
I,cycles_now,3337738510
BENCH DONE
```

### cc2340r5, occ_cnn_all-c-o3, run 2
Source: `cc2340r5/bench/results/ai_occ_c-O3.run2.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2340r5-ai_occ_c-O3-20261007202524
I,board,lp_em_cc2340r5
I,optimization,model archives from mcu-bench/edgeai (-O3, TI Arm Clang 4.0.4); harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,43,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,337592,ok,max=347174;runq_min=240465;runq_max=240481;quant_min=103366;quant_max=111808;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,796239,ok,max=799468;runq_min=682569;runq_max=682572;quant_min=110143;quant_max=112313;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,3031746,ok,max=3037021;runq_min=2916412;runq_max=2916435;quant_min=106692;quant_max=111282;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,10985010,ok,max=10987685;runq_min=10848575;runq_max=10848581;quant_min=110441;quant_max=112732;class_ok=20_of_20;bad=0
I,stack_used,1492,of 4096
I,results,4,0 failed
I,cycles_now,3337738510
BENCH DONE
```

### cc2340r5, occ_cnn_all-c-o3, run 3
Source: `cc2340r5/bench/results/ai_occ_c-O3.run3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2340r5-ai_occ_c-O3-20261007202524
I,board,lp_em_cc2340r5
I,optimization,model archives from mcu-bench/edgeai (-O3, TI Arm Clang 4.0.4); harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,43,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,337592,ok,max=347174;runq_min=240465;runq_max=240481;quant_min=103366;quant_max=111808;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,796239,ok,max=799468;runq_min=682569;runq_max=682572;quant_min=110143;quant_max=112313;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,3031746,ok,max=3037021;runq_min=2916412;runq_max=2916435;quant_min=106692;quant_max=111282;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,10985010,ok,max=10987685;runq_min=10848575;runq_max=10848581;quant_min=110441;quant_max=112732;class_ok=20_of_20;bad=0
I,stack_used,1492,of 4096
I,results,4,0 failed
I,cycles_now,3337738510
BENCH DONE
```

### cc2755p10, occ_cnn_all-c-o3, run 1
Source: `cc2755p10/bench/results/ai_occ_c-O3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2755p10-ai_occ_c-O3-20261009083252
I,board,lp_em_cc2755p10
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,38,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,97076,ok,max=97328;runq_min=91769;runq_max=91939;quant_min=5430;quant_max=5550;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,249643,ok,max=249842;runq_min=244254;runq_max=244429;quant_min=5527;quant_max=5667;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1012137,ok,max=1012368;runq_min=1006514;runq_max=1006742;quant_min=5692;quant_max=5773;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,3747128,ok,max=3747524;runq_min=3741744;runq_max=3742003;quant_min=5757;quant_max=5785;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1133009647
BENCH DONE
```

### cc2755p10, occ_cnn_all-c-o3, run 2
Source: `cc2755p10/bench/results/ai_occ_c-O3.run2.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2755p10-ai_occ_c-O3-20261009083252
I,board,lp_em_cc2755p10
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,38,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,97050,ok,max=97319;runq_min=91779;runq_max=91951;quant_min=5408;quant_max=5553;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,249649,ok,max=249824;runq_min=244218;runq_max=244428;quant_min=5497;quant_max=5669;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1012157,ok,max=1012333;runq_min=1006521;runq_max=1006730;quant_min=5698;quant_max=5786;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,3747343,ok,max=3747551;runq_min=3741747;runq_max=3741965;quant_min=5762;quant_max=5811;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1133011417
BENCH DONE
```

### cc2755p10, occ_cnn_all-c-o3, run 3
Source: `cc2755p10/bench/results/ai_occ_c-O3.run3.txt`. One report holds all four models.

```
BENCH START ai_occ_c
I,pass,1
I,image,ai_occ_c
I,build,cc2755p10-ai_occ_c-O3-20261009083252
I,board,lp_em_cc2755p10
I,optimization,model C compiled -O3 with TI Arm Clang 5.1.1; harness -O2
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,timer_overhead,38,cycles of two back-to-back timer reads; not subtracted
R,occ,occ_cnn_500_run,97065,ok,max=97319;runq_min=91748;runq_max=91922;quant_min=5408;quant_max=5565;class_ok=20_of_20;bad=0
R,occ,occ_cnn_2k_run,249627,ok,max=249881;runq_min=244261;runq_max=244376;quant_min=5510;quant_max=5662;class_ok=20_of_20;bad=0
R,occ,occ_cnn_8k_run,1012141,ok,max=1012315;runq_min=1006549;runq_max=1006744;quant_min=5694;quant_max=5789;class_ok=20_of_20;bad=0
R,occ,occ_cnn_30k_run,3747357,ok,max=3747518;runq_min=3741785;runq_max=3741988;quant_min=5756;quant_max=5791;class_ok=20_of_20;bad=0
I,stack_used,1408,of 4096
I,results,4,0 failed
I,cycles_now,1133011331
BENCH DONE
```

### mspm0g3519, occ_cnn_500-c-o3, run 1
Source: `mspm0g3519/bench/occupancy/results/c-occ_cnn_500-O3-80.txt`.

```
0x2020053c: 0cc00001 04c4b400 00000009 00000000 00000014 00037837 00037847 000175e4 
0x2020055c: 000190c2 0004c65b 0004e559 
```

### mspm0g3519, occ_cnn_2k-c-o3, run 1
Source: `mspm0g3519/bench/occupancy/results/c-occ_cnn_2k-O3-80.txt`.

```
0x2020053c: 0cc00001 04c4b400 00000009 00000000 00000014 0009dd36 0009dd36 000188d6 
0x2020055c: 00019178 000b09ce 000b174b 
```

### mspm0g3519, occ_cnn_8k-c-o3, run 1
Source: `mspm0g3519/bench/occupancy/results/c-occ_cnn_8k-O3-80.txt`.

```
0x2020093c: 0cc00001 04c4b400 00000009 00000000 00000014 0029e860 0029e888 00018029 
0x2020095c: 00018e8a 002b0cae 002b1dac 
```

### mspm0g3519, occ_cnn_30k-c-o3, run 1
Source: `mspm0g3519/bench/occupancy/results/c-occ_cnn_30k-O3-80.txt`.

```
0x2020113c: 0cc00001 04c4b400 00000009 00000000 00000014 0099a6fe 0099a716 000189b9 
0x2020115c: 00019169 009df3d2 009dfdc3 
```

### mspm0g5187, occ_cnn_500-c-o3, run 1
Source: `mspm0g5187/bench/ai/results/c-occ_cnn_500-O3-80.txt`.

```
0x2020053c: 0cc00001 04c4b400 00000009 00000000 00000014 00037837 00037847 00017727 
0x2020055c: 000193c1 0004c85e 0004e873 
```

### mspm0g5187, occ_cnn_2k-c-o3, run 1
Source: `mspm0g5187/bench/ai/results/c-occ_cnn_2k-O3-80.txt`.

```
0x2020053c: 0cc00001 04c4b400 00000009 00000000 00000014 0009dd36 0009dd36 000189ce 
0x2020055c: 00019469 000b0b86 000b1a57 
```

### mspm0g5187, occ_cnn_8k-c-o3, run 1
Source: `mspm0g5187/bench/ai/results/c-occ_cnn_8k-O3-80.txt`.

```
0x2020093c: 0cc00001 04c4b400 00000009 00000000 00000014 0029e860 0029e888 000181c9 
0x2020095c: 000191bb 002b0eae 002b20f8 
```

### mspm0g5187, occ_cnn_30k-c-o3, run 1
Source: `mspm0g5187/bench/ai/results/c-occ_cnn_30k-O3-80.txt`.

```
0x2020113c: 0cc00001 04c4b400 00000009 00000000 00000014 0099a6fe 0099a716 00018ab9 
0x2020115c: 00019269 009df592 009e0103 
```

### mspm0g3507, occ_cnn_all-c-o3, run 1
Source: `result block kept beside the build in the lab folder (build-O3/ram.txt), not in the repository`. Three header words, then eight words for each of the four models, in the order 500, 2k, 8k, 30k.

```
0x202020bc: 0cc00001 04c4b400 00000008 00000000 00000014 0003783f 0003784f 00017721 
0x202020dc: 000193bb 0004e382 00050485 00000000 00000014 0009dd3b 0009dd3b 000189c5 
0x202020fc: 00019460 000b0b82 000b1a53 00000000 00000014 0029e866 0029e88e 000181c2 
0x2020211c: 000191b4 002b0eae 002b20f8 00000000 00000014 0097cf74 0097cf74 00018ab9 
0x2020213c: 00019269 009df590 009e0101 
```

### mspm0l1306, occ_cnn_500-c-o3, run 1
Source: `mspm0l1306/bench/edgeai/build-occ_cnn_500-O3/ram.txt`.

```
0x20000480: 0cc00001 01e84800 00000009 00000000 00000014 00034206 00034212 00015b06 
0x200004a0: 00017516 00048ccd 0004aad8 
```

### mspm0l1306, occ_cnn_2k-c-o3, run 1
Source: `mspm0l1306/bench/edgeai/build-occ_cnn_2k-O3/ram.txt`.

```
0x20000480: 0cc00001 01e84800 00000009 00000000 00000014 00098b47 00098b4a 00016e61 
0x200004a0: 000175d4 000aacb3 000ab8af 
```

### mspm0l1306, occ_cnn_8k-c-o3, run 1
Source: `mspm0l1306/bench/edgeai/build-occ_cnn_8k-O3/ram.txt`.

```
0x20000880: 0cc00001 01e84800 00000009 00000000 00000014 00281942 00281960 000164cc 
0x200008a0: 0001730f 0028e01c 0028f10d 
```

### mspm0l2228, occ_cnn_500-c-o3, run 1
Source: `run log kept on an external disk, not in the repository (occ_cnn_500.txt)`. One word per line.

```
0cc00001
01e84800
00000009
00000000
00000014
00033170
0003317c
00017951
0001937d
00049c8e
0004baae
```

### mspm0l2228, occ_cnn_2k-c-o3, run 1
Source: `run log kept on an external disk, not in the repository (occ_cnn_2k.txt)`. One word per line.

```
0cc00001
01e84800
00000009
00000000
00000014
00092d4f
00092d52
00018ccc
0001943e
000a7629
000a8225
```

### mspm0l2228, occ_cnn_8k-c-o3, run 1
Source: `run log kept on an external disk, not in the repository (occ_cnn_8k.txt)`. One word per line.

```
0cc00001
01e84800
00000009
00000000
00000014
00261b1c
00261b3a
00018317
00019177
0027d7e7
0027e8e7
```

### mspm0l2228, occ_cnn_30k-c-o3, run 1
Source: `run log kept on an external disk, not in the repository (occ_cnn_30k.txt)`. One word per line.

```
0cc00001
01e84800
00000009
00000000
00000014
008d09af
008d09eb
00018daf
000194df
008fc911
008fd17e
```

### mspm0g5187, occ_cnn_500-nnc-cpu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-cpu-occ_cnn_500-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x20200720: 0cc0a001 04c4b400 00000008 00000014 00060734 000610c4 00000000 00000000 
0x20200720: 0cc0a001 04c4b400 00000008 00000014 00060734 000610c4 00000000 00000000 
0x20200720: 0cc0a001 04c4b400 00000008 00000014 00060734 000610c4 00000000 00000000 
```

### mspm0g5187, occ_cnn_2k-nnc-cpu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-cpu-occ_cnn_2k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x20200820: 0cc0a001 04c4b400 00000008 00000014 000e9f26 000eae7d 00000000 00000000 
0x20200820: 0cc0a001 04c4b400 00000008 00000014 000e9f26 000eae7d 00000000 00000000 
0x20200820: 0cc0a001 04c4b400 00000008 00000014 000e9f26 000eae7d 00000000 00000000 
```

### mspm0g5187, occ_cnn_8k-nnc-cpu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-cpu-occ_cnn_8k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x20201020: 0cc0a001 04c4b400 00000008 00000014 0037b7c0 0037c191 00000000 00000000 
0x20201020: 0cc0a001 04c4b400 00000008 00000014 0037b7c0 0037c191 00000000 00000000 
0x20201020: 0cc0a001 04c4b400 00000008 00000014 0037b7c0 0037c191 00000000 00000000 
```

### mspm0g5187, occ_cnn_30k-nnc-cpu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-cpu-occ_cnn_30k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x20201e20: 0cc0a001 04c4b400 00000008 00000014 00c25c17 00c26511 00000000 00000000 
0x20201e20: 0cc0a001 04c4b400 00000008 00000014 00c25c17 00c26511 00000000 00000000 
0x20201e20: 0cc0a001 04c4b400 00000008 00000014 00c25c17 00c26511 00000000 00000000 
```

### mspm0g5187, occ_cnn_500-nnc-npu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-npu-occ_cnn_500-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x202003c0: 0cc0a0b1 04c4b400 00000008 00000014 000193d9 00019d69 00000000 00000000 
0x202003c0: 0cc0a0b1 04c4b400 00000008 00000014 000193d9 00019d69 00000000 00000000 
0x202003c0: 0cc0a0b1 04c4b400 00000008 00000014 000193d9 00019d69 00000000 00000000 
```

### mspm0g5187, occ_cnn_2k-nnc-npu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-npu-occ_cnn_2k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x20200450: 0cc0a0b1 04c4b400 00000008 00000014 0001c55e 0001d079 00000000 00000000 
0x20200450: 0cc0a0b1 04c4b400 00000008 00000014 0001c55e 0001d079 00000000 00000000 
0x20200450: 0cc0a0b1 04c4b400 00000008 00000014 0001c55e 0001d079 00000000 00000000 
```

### mspm0g5187, occ_cnn_8k-nnc-npu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-npu-occ_cnn_8k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x202006a0: 0cc0a0b1 04c4b400 00000008 00000014 0002954f 0002a192 00000000 00000000 
0x202006a0: 0cc0a0b1 04c4b400 00000008 00000014 0002954f 0002a192 00000000 00000000 
0x202006a0: 0cc0a0b1 04c4b400 00000008 00000014 0002954f 0002a192 00000000 00000000 
```

### mspm0g5187, occ_cnn_30k-nnc-npu, runs 1 to 3
Source: `mspm0g5187/bench/ai/results/nnc-npu-occ_cnn_30k-80.run1.txt to run3.txt`. First line of each run's file, one line per run; the other lines of each file hold the cycles of every timed call and are left out.

```
0x202013a0: 0cc0a0b1 04c4b400 00000008 00000014 0054b622 0054c325 00000000 00000000 
0x202013a0: 0cc0a0b1 04c4b400 00000008 00000014 0054b622 0054c325 00000000 00000000 
0x202013a0: 0cc0a0b1 04c4b400 00000008 00000014 0054b622 0054c325 00000000 00000000 
```

### am13e230, occ_cnn_500-nnc-cpu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_500-soft run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 99831 (0.4992 ms) max 99834 (0.4992 ms) overhead 1
occ_cnn_500-soft run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 99831 (0.4992 ms) max 99832 (0.4992 ms) overhead 1
occ_cnn_500-soft run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 99831 (0.4992 ms) max 99832 (0.4992 ms) overhead 1
```

### am13e230, occ_cnn_2k-nnc-cpu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_2k-soft run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 275262 (1.3763 ms) max 275262 (1.3763 ms) overhead 1
occ_cnn_2k-soft run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 275262 (1.3763 ms) max 275262 (1.3763 ms) overhead 1
occ_cnn_2k-soft run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 275262 (1.3763 ms) max 275262 (1.3763 ms) overhead 1
```

### am13e230, occ_cnn_8k-nnc-cpu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_8k-soft run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1108815 (5.5441 ms) max 1108815 (5.5441 ms) overhead 1
occ_cnn_8k-soft run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1108815 (5.5441 ms) max 1108815 (5.5441 ms) overhead 1
occ_cnn_8k-soft run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1108815 (5.5441 ms) max 1108815 (5.5441 ms) overhead 1
```

### am13e230, occ_cnn_30k-nnc-cpu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_30k-soft run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 4581829 (22.9091 ms) max 4581830 (22.9092 ms) overhead 1
occ_cnn_30k-soft run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 4581829 (22.9091 ms) max 4581830 (22.9092 ms) overhead 1
occ_cnn_30k-soft run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 4581829 (22.9091 ms) max 4581830 (22.9092 ms) overhead 1
```

### am13e230, occ_cnn_500-nnc-npu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_500-npu run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 21344 (0.1067 ms) max 21344 (0.1067 ms) overhead 1
occ_cnn_500-npu run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 21344 (0.1067 ms) max 21344 (0.1067 ms) overhead 1
occ_cnn_500-npu run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 21333 (0.1067 ms) max 21344 (0.1067 ms) overhead 1
```

### am13e230, occ_cnn_2k-nnc-npu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_2k-npu run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 41020 (0.2051 ms) max 41020 (0.2051 ms) overhead 1
occ_cnn_2k-npu run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 41020 (0.2051 ms) max 41020 (0.2051 ms) overhead 1
occ_cnn_2k-npu run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 41020 (0.2051 ms) max 41020 (0.2051 ms) overhead 1
```

### am13e230, occ_cnn_8k-nnc-npu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_8k-npu run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 125943 (0.6297 ms) max 125943 (0.6297 ms) overhead 1
occ_cnn_8k-npu run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 125943 (0.6297 ms) max 125943 (0.6297 ms) overhead 1
occ_cnn_8k-npu run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 125943 (0.6297 ms) max 125943 (0.6297 ms) overhead 1
```

### am13e230, occ_cnn_30k-nnc-npu, runs 1 to 3
Source: `am13e230/bench/occupancy-nnc/results/runs.log`. Decoded line of each run; the raw result block of each run is in the same folder.

```
occ_cnn_30k-npu run1 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1906969 (9.5348 ms) max 1906969 (9.5348 ms) overhead 1
occ_cnn_30k-npu run2 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1906969 (9.5348 ms) max 1906969 (9.5348 ms) overhead 1
occ_cnn_30k-npu run3 magic 0cc0a0b1 clk 200000000 class_ok 20/20 min 1906969 (9.5348 ms) max 1906969 (9.5348 ms) overhead 1
```

### mspm0g5187, occ_cnn_500-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_500/nnc_g5187_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            2
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### mspm0g5187, occ_cnn_2k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_2k/nnc_g5187_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            4
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### mspm0g5187, occ_cnn_8k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_8k/nnc_g5187_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            4
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### mspm0g5187, occ_cnn_30k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_30k/nnc_g5187_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
WARNING:ti_mcu_nnc:GCONV layer NOT offloaded to TI-NPU
WARNING:ti_mcu_nnc:GCONV layer config: 8-bit input [20, 1, 64], 8-bit output [16, 1, 64], 8-bit kernel [5, 1], strides [1, 1], padding [(0, 0), (0, 0)], data layout NHWC, kernel layout HWIO
WARNING:ti_mcu_nnc:Weights and bias in this GCONV layer could potentially cause internal 18-bit accumulator to overflow or underflow. Please use less number of bits for bias and/or reduce the size of input channels, kernel height and kernel width.
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            3
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
INFO:ti_mcu_nnc: qnn.conv2d                                       1
```

### am13e230, occ_cnn_500-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_500/nnc_am13e230_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            2
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### am13e230, occ_cnn_2k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_2k/nnc_am13e230_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            4
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### am13e230, occ_cnn_8k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_8k/nnc_am13e230_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            4
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
```

### am13e230, occ_cnn_30k-nnc-npu, compile log
Source: `mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_30k/nnc_am13e230_npu/compile.log`. The warnings and the layer counts of the NNC offloading report (layers offloaded, then operators not offloaded); the rest of the log is left out.

```
WARNING:ti_mcu_nnc:GCONV layer NOT offloaded to TI-NPU
WARNING:ti_mcu_nnc:GCONV layer config: 8-bit input [20, 1, 64], 8-bit output [16, 1, 64], 8-bit kernel [5, 1], strides [1, 1], padding [(0, 0), (0, 0)], data layout NHWC, kernel layout HWIO
WARNING:ti_mcu_nnc:Weights and bias in this GCONV layer could potentially cause internal 18-bit accumulator to overflow or underflow. Please use less number of bits for bias and/or reduce the size of input channels, kernel height and kernel width.
INFO:ti_mcu_nnc: PAD                                              1
INFO:ti_mcu_nnc: GCONV                                            3
INFO:ti_mcu_nnc: MAXPOOL                                          1
INFO:ti_mcu_nnc: AVGPOOL                                          1
INFO:ti_mcu_nnc: FC                                               1
INFO:ti_mcu_nnc: qnn.conv2d                                       1
```
