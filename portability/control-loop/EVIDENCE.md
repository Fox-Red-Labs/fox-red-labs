# Raw reports: control-loop highest rate

Terms: [docs/vocab.md](../../docs/vocab.md). Page: [README.md](README.md). Check: `python3 portability/control-loop/run_control.py --check`.

Every board's row reads three runs of the -O2 build with the C library's floating-point math, code in flash. Each report below is what the lab kept for one run, with the lab's folder as its origin. All nine boards have three. Nothing was changed except what each note says, and no probe serial, owner name or home folder appears.

How to read a report. The program leaves an array of 48 32-bit words called `fom` (layout in [portability/fom/fom.h](../fom/fom.h)). Word 0 is the magic number `f0e50001`, which says the sweep finished; word 1 is the CPU clock in hertz; word 2 is the clock of the timer that sets the loop period; word 9 is `p_pass`, the shortest period that held, in timer counts; word 10 is `p_fail`, the next shorter one, which failed; words 11 and 12 are the number of trials and how many of the two confirming trials passed. The highest rate is `word 2 / word 9`. The MSPM0 and MSPM33 reports are an OpenOCD or DSLite memory dump (address, then eight words a line), the CC reports are the serial text with the words on `I,fom,` lines, and the F2800137 report is the scripting tool's `fom[i]=` list.

Worked example, the G3519 run 1 below: word 2 is `04c4b400` = 80,000,000; word 9 is `000048ce` = 18,638; 80,000,000 / 18,638 = 4,292 Hz = 4.29 kHz. `p_fail` (word 10) is `000048cd` = 18,637, which is 4.29 kHz too: the sweep ends when one timer count decides.


## LP-MSPM0G3519 (mspm0g3519)

### mspm0g3519, run 1

Origin: `mspm0g3519/bench/ctrl/results/O2-sw.run1.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 000048ce 000048cd 00000013 00000002 0000000d 0000919c 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f0ad6d 0000496f 00eea6a1 000048d3 
0x20200860: 000017c8 00eca6be 0000484f 00000000 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g3519, run 2

Origin: `mspm0g3519/bench/ctrl/results/O2-sw.run2.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 000048c7 000048c6 00000013 00000002 00000006 0000918e 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f0b7af 0000496b 00eeb1ba 000048cf 
0x20200860: 000017ae 00ecb1d1 0000484b 00000000 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g3519, run 3

Origin: `mspm0g3519/bench/ctrl/results/O2-sw.run3.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 0000497c 000048c1 00000014 00000002 00000006 000092f8 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f11875 00004974 00ef128d 000048d8 
0x20200860: 000017ca 00ed12a4 00004854 00000001 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```


## LP-MSPM0G5187 (mspm0g5187)

### mspm0g5187, run 1

Origin: `mspm0g5187/bench/ctrl/results/O2-sw.run1.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 000049c4 00004909 00000015 00000002 00000004 00009388 000003e8 
0x20200840: 00000000 00000000 00000000 000003e8 00f10dc7 00004959 00eea66c 000048bc 
0x20200860: 0000178a 00eca68f 00004838 00000001 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g5187, run 2

Origin: `mspm0g5187/bench/ctrl/results/O2-sw.run2.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 000048fa 000048f9 00000013 00000002 00000004 000091f4 000003e8 
0x20200840: 00000000 00000000 00000000 000003e7 00f0c8a5 00004959 00eeaa12 000048b8 
0x20200860: 0000174a 00ecaa1f 00004834 00000000 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g5187, run 3

Origin: `mspm0g5187/bench/ctrl/results/O2-sw.run3.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 00004900 000048ff 00000012 00000002 00000004 00009200 000003e8 
0x20200840: 00000000 00000000 00000000 000003e8 00f10fcf 0000495d 00eea82a 000048c0 
0x20200860: 00001772 00eca84b 0000483c 00000000 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```


## LP-MSPM0G3507 (mspm0g3507)

### mspm0g3507, run 1

Origin: `mspm0g3507/mcu-bench/ctrl/results/fom-2026-10-08/O2-sw.run1.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 00004893 00004892 00000013 00000002 00000006 00009126 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f062c5 00004946 00ee5cbe 000048a9 
0x20200860: 00001773 00ec64b3 00004827 00000000 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g3507, run 2

Origin: `mspm0g3507/mcu-bench/ctrl/results/fom-2026-10-08/O2-sw.run2.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 0000494c 00004892 00000015 00000002 00000006 00009298 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f0643f 00004945 00ee5d2b 000048a9 
0x20200860: 0000177b 00ec651c 00004827 00000001 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0g3507, run 3

Origin: `mspm0g3507/mcu-bench/ctrl/results/fom-2026-10-08/O2-sw.run3.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20200800: f0e50001 04c4b400 04c4b400 00000320 00000038 0000003d 00000001 00000001 
0x20200820: 00000010 00004946 0000488c 00000015 00000002 00000006 0000928c 000003e8 
0x20200840: 00000000 00000000 00000000 000003e6 00f0639a 0000493b 00ee5dcb 0000489c 
0x20200860: 00001781 00ec65be 0000481a 00000001 00000000 00000000 00000000 00000000 
0x20200880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x202008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```


## LP-MSPM0L1306 (mspm0l1306)

### mspm0l1306, run 1

Origin: `mspm0l1306/bench/ctrl/build-O2/fom-2026-10-08/run1/ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20000800: f0e50001 01e84800 01e84800 00000140 00000034 00000037 00000001 00000001 
0x20000820: 00000010 0000445a 000043ac 00000016 00000002 00000006 000088b4 000003e8 
0x20000840: 00000000 00000000 00000000 000003e6 00de183e 0000445e 00dc4cce 000043d2 
0x20000860: 000015c3 00da8b7c 0000435e 00000001 00000000 00000000 00000000 00000000 
0x20000880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x200008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0l1306, run 2

Origin: `mspm0l1306/bench/ctrl/build-O2/fom-2026-10-08/run2/ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20000800: f0e50001 01e84800 01e84800 00000140 00000034 00000037 00000001 00000001 
0x20000820: 00000010 0000444d 0000439f 00000016 00000002 00000006 0000889a 000003e8 
0x20000840: 00000000 00000000 00000000 000003e7 00de50ba 0000446c 00dc42e1 000043e0 
0x20000860: 000015d7 00da818d 0000436c 00000001 00000000 00000000 00000000 00000000 
0x20000880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x200008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```

### mspm0l1306, run 3

Origin: `mspm0l1306/bench/ctrl/build-O2/fom-2026-10-08/run3/ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x20000800: f0e50001 01e84800 01e84800 00000140 00000034 00000037 00000001 00000001 
0x20000820: 00000010 000043ad 000043ac 00000014 00000002 00000004 0000875a 000003e8 
0x20000840: 00000000 00000000 00000000 000003e6 00de0fa0 0000446f 00dc4422 000043e2 
0x20000860: 000015d7 00da82c4 0000436e 00000000 00000000 00000000 00000000 00000000 
0x20000880: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x200008a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
```


## LP-MSPM33C321A (mspm33c321a)

### mspm33c321a, run 1

Origin: `mspm33c321a/bench/ctrl/results/O2-fom.run1.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x30000000: f0e50001 09896800 09896800 00000640
0x30000010: 0000001a 00000021 00000001 00000001
0x30000020: 00000010 00000383 00000382 00000011
0x30000030: 00000002 00000004 00000706 000003e8
0x30000040: 00000000 00000000 00000000 000003e6
0x30000050: 00101bc4 00000430 000db285 00000392
0x30000060: 000001cb 000c7dec 00000339 00000000
0x30000070: 00000000 00000000 00000000 00000000
0x30000080: 00000000 00000000 00000000 00000000
0x30000090: 00000000 00000000 00000000 00000000
0x300000a0: 00000000 00000000 00000000 00000000
0x300000b0: 00000000 00000000 00000000 00000000
```

### mspm33c321a, run 2

Origin: `mspm33c321a/bench/ctrl/results/O2-fom.run2.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x30000000: f0e50001 09896800 09896800 00000640
0x30000010: 0000001a 00000021 00000001 00000001
0x30000020: 00000010 00000383 00000382 00000011
0x30000030: 00000002 00000004 00000706 000003e8
0x30000040: 00000000 00000000 00000000 000003e6
0x30000050: 00101bc4 00000430 000db285 00000392
0x30000060: 000001cb 000c7dec 00000339 00000000
0x30000070: 00000000 00000000 00000000 00000000
0x30000080: 00000000 00000000 00000000 00000000
0x30000090: 00000000 00000000 00000000 00000000
0x300000a0: 00000000 00000000 00000000 00000000
0x300000b0: 00000000 00000000 00000000 00000000
```

### mspm33c321a, run 3

Origin: `mspm33c321a/bench/ctrl/results/O2-fom.run3.ram-fom.txt` in the lab's notebook. The whole read-out, unchanged (48 words of the `fom` array).

```
0x30000000: f0e50001 09896800 09896800 00000640
0x30000010: 0000001a 00000021 00000001 00000001
0x30000020: 00000010 00000383 00000382 00000011
0x30000030: 00000002 00000004 00000706 000003e8
0x30000040: 00000000 00000000 00000000 000003e6
0x30000050: 00101bc4 00000430 000db285 00000392
0x30000060: 000001cb 000c7dec 00000339 00000000
0x30000070: 00000000 00000000 00000000 00000000
0x30000080: 00000000 00000000 00000000 00000000
0x30000090: 00000000 00000000 00000000 00000000
0x300000a0: 00000000 00000000 00000000 00000000
0x300000b0: 00000000 00000000 00000000 00000000
```


## LAUNCHXL-F2800137 (f2800137)

### f2800137, run 1

Origin: `c2000-launchpad/bench/ctrl/build-flash-sw/run-fom.txt` in the lab's notebook. The report's GEL start-up lines and blank lines are left out; nothing else is changed.

```
host_ms=9143
stack_used_words=277 of 5120
r_overhead=90
r_sin=950
r_cos=928
r_atan2=7687
r_sqrt=830
r_div=2492
r_foc=3894
r_err_sin=5.960464477539063e-8
r_entry_min=65
r_entry_max=71
r_exit_min=429
r_exit_max=490
r_entry_sum=67065
r_exit_sum=480277
r_irqs=1000
fom[0]=4041539585
fom[1]=120000000
fom[2]=120000000
fom[3]=1200
fom[4]=20
fom[5]=69
fom[6]=1
fom[7]=1
fom[8]=16
fom[9]=573
fom[10]=572
fom[11]=17
fom[12]=2
fom[13]=4
fom[14]=1200
fom[15]=1000
fom[16]=0
fom[17]=0
fom[18]=0
fom[19]=1000
fom[20]=645650
fom[21]=655
fom[22]=514271
fom[23]=522
fom[24]=456
fom[25]=423279
fom[26]=431
fom[27]=0
fom[28]=0
fom[29]=0
fom[30]=0
fom[31]=0
fom[32]=0
fom[33]=0
fom[34]=0
fom[35]=0
fom[36]=0
fom[37]=0
fom[38]=0
fom[39]=0
fom[40]=0
fom[41]=0
fom[42]=0
fom[43]=0
fom[44]=0
fom[45]=0
fom[46]=0
fom[47]=0
```

### f2800137, run 2

Origin: `c2000-launchpad/bench/ctrl/build-flash-sw/run-fom2.txt` in the lab's notebook. The report's GEL start-up lines and blank lines are left out; nothing else is changed.

```
host_ms=7071
stack_used_words=277 of 5120
r_overhead=90
r_sin=950
r_cos=928
r_atan2=7687
r_sqrt=830
r_div=2492
r_foc=3894
r_err_sin=5.960464477539063e-8
r_entry_min=65
r_entry_max=71
r_exit_min=429
r_exit_max=491
r_entry_sum=67130
r_exit_sum=480319
r_irqs=1000
fom[0]=4041539585
fom[1]=120000000
fom[2]=120000000
fom[3]=1200
fom[4]=20
fom[5]=69
fom[6]=1
fom[7]=1
fom[8]=16
fom[9]=573
fom[10]=572
fom[11]=17
fom[12]=2
fom[13]=4
fom[14]=1200
fom[15]=1000
fom[16]=0
fom[17]=0
fom[18]=0
fom[19]=1000
fom[20]=645669
fom[21]=655
fom[22]=514267
fom[23]=522
fom[24]=456
fom[25]=423275
fom[26]=431
fom[27]=0
fom[28]=0
fom[29]=0
fom[30]=0
fom[31]=0
fom[32]=0
fom[33]=0
fom[34]=0
fom[35]=0
fom[36]=0
fom[37]=0
fom[38]=0
fom[39]=0
fom[40]=0
fom[41]=0
fom[42]=0
fom[43]=0
fom[44]=0
fom[45]=0
fom[46]=0
fom[47]=0
```

### f2800137, run 3

Origin: `c2000-launchpad/bench/ctrl/build-flash-sw/run-fom3.txt` in the lab's notebook. The report's GEL start-up lines and blank lines are left out; nothing else is changed.

```
host_ms=9145
stack_used_words=277 of 5120
r_overhead=90
r_sin=950
r_cos=928
r_atan2=7687
r_sqrt=830
r_div=2492
r_foc=3894
r_err_sin=5.960464477539063e-8
r_entry_min=65
r_entry_max=71
r_exit_min=429
r_exit_max=491
r_entry_sum=67182
r_exit_sum=480393
r_irqs=1000
fom[0]=4041539585
fom[1]=120000000
fom[2]=120000000
fom[3]=1200
fom[4]=20
fom[5]=69
fom[6]=1
fom[7]=1
fom[8]=16
fom[9]=578
fom[10]=572
fom[11]=19
fom[12]=2
fom[13]=4
fom[14]=1200
fom[15]=1000
fom[16]=0
fom[17]=0
fom[18]=0
fom[19]=1000
fom[20]=645644
fom[21]=655
fom[22]=514246
fom[23]=522
fom[24]=456
fom[25]=423254
fom[26]=431
fom[27]=1
fom[28]=0
fom[29]=0
fom[30]=0
fom[31]=0
fom[32]=0
fom[33]=0
fom[34]=0
fom[35]=0
fom[36]=0
fom[37]=0
fom[38]=0
fom[39]=0
fom[40]=0
fom[41]=0
fom[42]=0
fom[43]=0
fom[44]=0
fom[45]=0
fom[46]=0
fom[47]=0
```


## LP-EM-CC2755P10 (cc2755p10)

### cc2755p10, run 1

Origin: `cc2755p10/bench/results/fom-2026-10-17/foc-O2.txt` in the lab's notebook. The whole report, unchanged.

```
BENCH START foc
I,pass,1
I,image,foc
I,build,cc2755p10-foc-O2-20261017144357
I,board,lp_em_cc2755p10
I,optimization,-O2 code in flash
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,foc_sha1,c69a210d662be671410039acd9b949c564faa1c4,foc.c and foc.h checked against c2000-launchpad/bench/ctrl at build time
I,math,M0+ soft float: every float op and sinf/cosf is a C library call; no FPU; no divide instruction; no math accelerator
R,foc,overhead,2,ok,value 2.4 cycles per call; best of 5 passes over 256 inputs; loop overhead included; empty loop
R,foc,sinf,61,ok,value 61.2 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 60e-9
R,foc,cosf,391,ok,value 390.7 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 60e-9
R,foc,atan2f,165,ok,value 164.5 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 238e-9
R,foc,sqrtf,22,ok,value 22.2 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 0e-9
R,foc,fdiv,19,ok,value 18.8 cycles per call; best of 5 passes over 256 inputs; loop overhead included; float divide
R,foc,math_sincos,452,ok,value 451.9 cycles; sinf 61.2 plus cosf 390.7; best of 5 over 256 inputs; loop overhead included in each
R,foc,math_divide,19,ok,value 18.8 cycles; float divide; best of 5 over 256 inputs; loop overhead 2.4 included
R,foc,foc_step,594,ok,value 593.7 cycles per step; foc.c sha1 c69a210d; best of 5 over 256 inputs; loop overhead included
I,stack_partB,1536 of 4096 bytes
I,adc,clock divider field 0x3000000; sample 16 ADC clocks; ref 3; channel 1; DIO23 header pin 23
I,adc_first,4095,one ADC_convert() through TI's driver before Part C (ok)
R,foc,timer_clock,0,ok,PWM timer counted 5005 in 10000 CPU cycles (interrupts off; reads included); 4950 to 5100 = the board table's timer clock
I,loop_try,50000,Hz; period 960; irqs 1000; exit max 1238 (limit 1536); wraps 0; missed 0; extra 0; mean gap 1920; accepted
I,loop_rate_hz,50000,highest rate tried with every loop inside 80% of the period
I,loop_adc,last 4095; min 4095; max 4095; last da x1000 156
R,foc,isr_entry,362,ok,value 3.772 us mean; max 3.791 us; 360 to 364 cycles; mean 362.1; 1000 irqs at 50000 Hz; ADC end-of-conversion interrupt
R,foc,control_loop,1010,ok,value 10.524 us mean; max 12.895 us; 860 to 1238 cycles; mean 1010.3; 1000 irqs at 50000 Hz
R,foc,control_loop_first,860,ok,first interrupt (angle 0) 860 cycles; smallest of the others 998
I,stack_total,1784 of 4096 bytes
R,foc,worst_control_loop,1238,ok,129.0 percent of a 100 kHz period; best 860; jitter 378 cycles
I,fom_progress,sweep math done; p_pass 532; p_fail 516; trials 21; confirm 2
I,fom_progress,load math done; period 1064; irqs 1000; gaps 1000
I,fom,0x00000000: f0e50001 05b8d800 02dc6c00 000001e0 00000016 00000049 00000001 00000001
I,fom,0x00000020: 00000010 00000214 00000204 00000015 00000002 00000004 00000428 000003e8
I,fom,0x00000040: 00000000 00000000 00000000 000003e8 000c9907 000003d5 000add64 00000361
I,fom,0x00000060: 000001c3 000a121e 00000326 00000003 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,90226,ok,p_pass 532 counts; p_fail 516; trials 21; confirm 2 of 2; steps 3; why_fail 4
R,foc,cpu_load_math,783,ok,at 45113 Hz; away from main mean 825.6 worst 981 cycles incl. entry and return; handler first to last line mean 712.0 worst 865; loop work mean 660.0 worst 806
I,cpu_load_math_more,poll 22 to 73; gaps 1000 of 1000; late 0; late writes 0; overflow 0
I,results,16,0 failed
I,cycles_now,60633466
BENCH DONE
```

### cc2755p10, run 2

Origin: `cc2755p10/bench/results/fom-2026-10-17/foc-O2.run2.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc2755p10-foc-O2-20261017144357
I,cpu_hz,96000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 526; p_fail 515; trials 19; confirm 2
I,fom_progress,load math done; period 1052; irqs 1000; gaps 1000
I,fom,0x00000000: f0e50001 05b8d800 02dc6c00 000001e0 00000016 00000049 00000001 00000001
I,fom,0x00000020: 00000010 0000020e 00000203 00000013 00000002 00000004 0000041c 000003e8
I,fom,0x00000040: 00000000 00000000 00000000 000003e8 000c9a92 000003df 000adda4 0000036f
I,fom,0x00000060: 000001c1 000a125c 00000332 00000002 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,91255,ok,p_pass 526 counts; p_fail 515; trials 19; confirm 2 of 2; steps 2; why_fail 4
```

### cc2755p10, run 3

Origin: `cc2755p10/bench/results/fom-2026-10-17/foc-O2.run3.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc2755p10-foc-O2-20261017144357
I,cpu_hz,96000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 533; p_fail 517; trials 21; confirm 2
I,fom_progress,load math done; period 1066; irqs 1000; gaps 999
I,fom,0x00000000: f0e50001 05b8d800 02dc6c00 000001e0 00000016 00000049 00000001 00000001
I,fom,0x00000020: 00000010 00000215 00000205 00000015 00000002 00000004 0000042a 000003e8
I,fom,0x00000040: 00000000 00000000 00000000 000003e7 000c94dd 000003c1 000add5c 0000034d
I,fom,0x00000060: 000001b7 000a1218 00000318 00000003 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,90056,ok,p_pass 533 counts; p_fail 517; trials 21; confirm 2 of 2; steps 3; why_fail 4
```


## LP-CC1354P10-1 (cc1354p10)

### cc1354p10, run 1

Origin: `cc1354p10/bench/results/fom-2026-10-08-fix/ctrl-O2.txt` in the lab's notebook. The whole report, unchanged.

```
BENCH START ctrl
I,pass,1
I,image,ctrl
I,build,cc1354p10-ctrl-O2-20261008124839
I,board,lp_cc1354p10_1
I,optimization,-O2 code in flash
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cycle_counter,DWT CYCCNT; two back-to-back reads 1 cycles apart
I,foc_sha1,c69a210d662be671410039acd9b949c564faa1c4,foc.c and foc.h checked against c2000-launchpad/bench/ctrl at build time
R,ctrl,overhead,2,ok,value 2.3 cycles per call; best of 5 passes over 256 inputs; loop overhead included; empty loop
R,ctrl,sinf,75,ok,value 75.2 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 60e-9
R,ctrl,cosf,447,ok,value 447.4 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 60e-9
R,ctrl,atan2f,189,ok,value 188.7 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 238e-9
R,ctrl,sqrtf,22,ok,value 22.1 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 0e-9
R,ctrl,fdiv,19,ok,value 18.8 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst relative error 56e-9
R,ctrl,math_sincos,523,ok,value 522.6 cycles; sinf 75.2 plus cosf 447.4; C library on the FPU; loop overhead included in each
R,ctrl,math_divide,19,ok,value 18.8 cycles; float divide on the FPU (VDIV); loop overhead 2.3 included
R,ctrl,foc_step,672,ok,value 672.4 cycles per step; foc.c sha1 c69a210d; best of 5 over 256 inputs; loop overhead included
I,stack_partB,1552 of 4096 bytes
I,adc,AUX ADC sync mode; sample time code 3 (2.7 us = 3); ref 0; scaling 1; DIO23 header pin 2; first ADC_convert 2971 (ok)
I,loop,period 960 cycles (50000 Hz); GPT0 counts per 100000 cycles 100000; TAILR 959; irqs 1000; timeout 0; most periods spanned 1; triggers dropped 0; extra F
R,ctrl,isr_entry,281,ok,value 5.857 us mean; max 15.500 us; 277 to 744 cycles; mean 281.1; 1000 irqs at 50000 Hz; AUX ADC FIFO interrupt
R,ctrl,control_loop,1026,ok,value 21.368 us mean; max 24.437 us; 1009 to 1173 cycles; mean 1025.6; 1000 irqs at 50000 Hz; dropped=0; span_max=1
R,ctrl,control_loop_first,1143,ok,first interrupt (angle 0) 1143 cycles; smallest of the others 1009
I,stack_total,1800 of 4096 bytes
I,mdw,0x00000000: c0de1354 02dc6c00 00000000 00000017 000002f0 0000117a 0000075f 000000dd
I,mdw,0x00000020: 000000bc 00001a44 00000000 00000000 00000000 33800000 33800000 34800000
I,mdw,0x00000040: 00000000 33711a05 000186a0 000003c0 000003bf 00000115 000002e8 000003f1
I,mdw,0x00000060: 00000495 00044a40 000fa690 000003e8 00000001 00000000 00000000 00000285
I,mdw,0x00000080: 3f6e57f6 00000477 000003f1
R,ctrl,worst_control_loop,1173,ok,244.4 percent of a 100 kHz period; best 1009; jitter 164 cycles
I,fom_progress,sweep math done; p_pass 1039; p_fail 1038; trials 16; confirm 2
I,fom_progress,load math done; period 1039; irqs 5; gaps 5
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000010 0000002d 00000001 00000001
I,fom,0x00000020: 00000010 0000040f 0000040e 00000010 00000002 00000001 0000040f 00000005
I,fom,0x00000040: 00000002 00000002 00000000 00000005 000011af 0000040c 00000f6b 00000395
I,fom,0x00000060: 000001cc 00000e1e 00000351 00000000 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,ctrl,max_rate_math,46198,ok,p_pass 1039 counts; p_fail 1038; trials 16; confirm 2 of 2; steps 0; why_fail 1
R,ctrl,cpu_load_math,1714,FAIL,at 46198 Hz; away from main mean 905.4 worst 1036 cycles incl. entry and return; handler first to last line mean 789.4 worst 917; loop work mean 722.8 worst 849
I,cpu_load_math_more,poll 16 to 45; gaps 5 of 1000; late 2; late writes 2; overflow 0
I,results,15,1 failed
I,cycles_now,45970949
BENCH DONE
```

### cc1354p10, run 2

Origin: `cc1354p10/bench/results/fom-2026-10-08-fix/ctrl-O2.run2.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc1354p10-ctrl-O2-20261008124839
I,cpu_hz,48000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 1039; p_fail 1038; trials 16; confirm 2
I,fom_progress,load math done; period 1039; irqs 1000; gaps 999
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000010 0000002d 00000001 00000001
I,fom,0x00000020: 00000010 0000040f 0000040e 00000010 00000002 00000001 0000040f 000003e8
I,fom,0x00000040: 00000002 00000002 00000000 000003e7 000e9d47 00000402 000cdd9d 00000387
I,fom,0x00000060: 000001bf 000bdfa1 00000343 00000000 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,ctrl,max_rate_math,46198,ok,p_pass 1039 counts; p_fail 1038; trials 16; confirm 2 of 2; steps 0; why_fail 1
```

### cc1354p10, run 3

Origin: `cc1354p10/bench/results/fom-2026-10-08-fix/ctrl-O2.run3.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc1354p10-ctrl-O2-20261008124839
I,cpu_hz,48000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 1039; p_fail 1038; trials 16; confirm 2
I,fom_progress,load math done; period 1039; irqs 5; gaps 5
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000010 0000002d 00000001 00000001
I,fom,0x00000020: 00000010 0000040f 0000040e 00000010 00000002 00000001 0000040f 00000005
I,fom,0x00000040: 00000002 00000002 00000000 00000005 0000118b 000003fb 00000f4e 0000038a
I,fom,0x00000060: 000001b8 00000e03 00000346 00000000 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,ctrl,max_rate_math,46198,ok,p_pass 1039 counts; p_fail 1038; trials 16; confirm 2 of 2; steps 0; why_fail 1
```


## LP-EM-CC2340R5 (cc2340r5)

### cc2340r5, run 1

Origin: `cc2340r5/bench/results/fom-2026-10-08/foc-O2.txt` in the lab's notebook. The whole report, unchanged.

```
BENCH START foc
I,pass,1
I,image,foc
I,build,cc2340r5-foc-O2-20261008120412
I,board,lp_em_cc2340r5
I,optimization,-O2 code in flash
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,foc_sha1,c69a210d662be671410039acd9b949c564faa1c4,foc.c and foc.h checked against c2000-launchpad/bench/ctrl at build time
I,math,M0+ soft float: every float op and sinf/cosf is a C library call; no FPU; no divide instruction; no math accelerator
R,foc,overhead,7,ok,value 7.1 cycles per call; best of 5 passes over 256 inputs; loop overhead included; empty loop
R,foc,sinf,3884,ok,value 3883.6 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 0e-9
R,foc,cosf,3895,ok,value 3894.7 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 0e-9
R,foc,atan2f,3307,ok,value 3307.2 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 238e-9
R,foc,sqrtf,598,ok,value 598.2 cycles per call; best of 5 passes over 256 inputs; loop overhead included; worst error vs double 0e-9
R,foc,fdiv,520,ok,value 520.4 cycles per call; best of 5 passes over 256 inputs; loop overhead included; float divide
R,foc,math_sincos,7778,ok,value 7778.3 cycles; sinf 3883.6 plus cosf 3894.7; best of 5 over 256 inputs; loop overhead included in each
R,foc,math_divide,520,ok,value 520.4 cycles; float divide; best of 5 over 256 inputs; loop overhead 7.1 included
R,foc,foc_step,13975,ok,value 13974.5 cycles per step; foc.c sha1 c69a210d; best of 5 over 256 inputs; loop overhead included
I,stack_partB,1676 of 4096 bytes
I,adc,clock divider field 0x3000000; sample 16 ADC clocks; ref 3; channel 8; DIO23 header pin 23
I,adc_first,3028,one ADC_convert() through TI's driver before Part C (ok)
R,foc,timer_clock,0,ok,PWM timer counted 10016 in 10000 CPU cycles (interrupts off; reads included); 9900 to 10200 = CPU clock
I,loop_try,50000,Hz; skipped: Part B step 13975 cycles > 80% of 960
I,loop_try,40000,Hz; skipped: Part B step 13975 cycles > 80% of 1200
I,loop_try,30000,Hz; skipped: Part B step 13975 cycles > 80% of 1600
I,loop_try,25000,Hz; skipped: Part B step 13975 cycles > 80% of 1920
I,loop_try,20000,Hz; skipped: Part B step 13975 cycles > 80% of 2400
I,loop_try,15000,Hz; skipped: Part B step 13975 cycles > 80% of 3200
I,loop_try,10000,Hz; skipped: Part B step 13975 cycles > 80% of 4800
I,loop_try,8000,Hz; skipped: Part B step 13975 cycles > 80% of 6000
I,loop_try,5000,Hz; skipped: Part B step 13975 cycles > 80% of 9600
I,loop_try,4000,Hz; skipped: Part B step 13975 cycles > 80% of 12000
I,loop_try,3000,Hz; skipped: Part B step 13975 cycles > 80% of 16000
I,loop_try,2000,Hz; period 24000; irqs 1000; exit max 19650 (limit 19200); wraps 0; missed 0; extra 0; mean gap 24012; rejected
I,loop_try,1000,Hz; period 48000; irqs 1000; exit max 19601 (limit 38400); wraps 0; missed 0; extra 0; mean gap 48012; accepted
I,loop_rate_hz,1000,highest rate tried with every loop inside 80% of the period
I,loop_adc,last 1214; min 1174; max 1612; last da x1000 952
R,foc,isr_entry,198,ok,value 4.133 us mean; max 4.229 us; 197 to 203 cycles; mean 198.4; 1000 irqs at 1000 Hz; ADC end-of-conversion interrupt
R,foc,control_loop,16297,ok,value 339.513 us mean; max 408.354 us; 6400 to 19601 cycles; mean 16296.6; 1000 irqs at 1000 Hz
R,foc,control_loop_first,6400,ok,first interrupt (angle 0) 6400 cycles; smallest of the others 14649
I,stack_total,1932 of 4096 bytes
R,foc,worst_control_loop,19601,ok,4083.5 percent of a 100 kHz period; best 6400; jitter 13201 cycles
I,fom_progress,sweep math done; p_pass 19796; p_fail 19599; trials 22; confirm 2
I,fom_progress,load math done; period 19796; irqs 1000; gaps 999
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000016 0000004f 00000001 00000001
I,fom,0x00000020: 00000010 00004d54 00004c8f 00000016 00000002 00000004 00004d54 000003e8
I,fom,0x00000040: 00000000 00000000 00000000 000003e7 00f94fd2 00004cec 00f74214 00004c53
I,fom,0x00000060: 00001887 00f5ea47 00004bfb 00000001 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,2425,ok,p_pass 19796 counts; p_fail 19599; trials 22; confirm 2 of 2; steps 1; why_fail 4
R,foc,cpu_load_math,33844,ok,at 2425 Hz; away from main mean 16355.3 worst 19692 cycles incl. entry and return; handler first to last line mean 16204.3 worst 19539
I,cpu_load_math_more,loop work mean 16116.3 worst 19451; poll 22 to 79; gaps 999 of 1000; late 0; late writes 0; overflow 0
I,results,16,0 failed
I,cycles_now,79961350
BENCH DONE
```

### cc2340r5, run 2

Origin: `cc2340r5/bench/results/fom-2026-10-08/foc-O2.run2.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc2340r5-foc-O2-20261008120412
I,cpu_hz,48000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 19818; p_fail 19621; trials 22; confirm 2
I,fom_progress,load math done; period 19818; irqs 1000; gaps 999
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000016 0000004f 00000001 00000001
I,fom,0x00000020: 00000010 00004d6a 00004ca5 00000016 00000002 00000004 00004d6a 000003e8
I,fom,0x00000040: 00000000 00000000 00000000 000003e7 00f94890 00004ccd 00f73b26 00004c32
I,fom,0x00000060: 00001887 00f5e359 00004bda 00000001 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,2422,ok,p_pass 19818 counts; p_fail 19621; trials 22; confirm 2 of 2; steps 1; why_fail 4
```

### cc2340r5, run 3

Origin: `cc2340r5/bench/results/fom-2026-10-08/foc-O2.run3.txt` in the lab's notebook. Only the build, clock, sweep-progress and rate lines are kept (the full report has the same layout as run 1).

```
I,build,cc2340r5-foc-O2-20261008120412
I,cpu_hz,48000000,ClockP_getCpuFreq
I,fom_progress,sweep math done; p_pass 19615; p_fail 19614; trials 20; confirm 2
I,fom_progress,load math done; period 19615; irqs 1000; gaps 995
I,fom,0x00000000: f0e50001 02dc6c00 02dc6c00 000001e0 00000016 0000004f 00000001 00000001
I,fom,0x00000020: 00000010 00004c9f 00004c9e 00000014 00000002 00000004 00004c9f 000003e8
I,fom,0x00000040: 00000000 00000001 00000000 000003e3 00f98ec8 00009942 00f73869 00004c45
I,fom,0x00000060: 0000186c 00f5e098 00004be9 00000000 00000000 00000000 00000000 00000000
I,fom,0x00000080: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
I,fom,0x000000a0: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000
R,foc,max_rate_math,2447,ok,p_pass 19615 counts; p_fail 19614; trials 20; confirm 2 of 2; steps 0; why_fail 4
```

## What has no report here

Nothing in the nine rows. The reports for the -O3 and -Os builds, the MATHACL, fixed-point and TMU variants, the early-interrupt F2800137 builds and the CPU-load figures are in the lab's folders and are not copied here.
