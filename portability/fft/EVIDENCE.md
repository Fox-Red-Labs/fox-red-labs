# Raw reports: 256-point FFT on ten boards

Terms: [docs/vocab.md](../../docs/vocab.md). Page: [README.md](README.md). Check: `python3 portability/fft/run_fft.py --check`.

Every report below is what the lab kept for one run of one image, with its origin in the lab's notebook. Nothing was changed except what a note says. No probe serial number appears in any report kept for this page (they were looked for and would show as `(masked)`), and no owner name or home folder appears. Boards are in the order of the f32 table on the page. Where a board has fewer reports than its result row has runs, the page says so.

How to read a report. The boards print or store one line per test, in one of four forms:

- Serial text of the shared test (`tb_fft.c`): `R,dsp,cfft_q15_256,<cycles>,ok,maxerr=...`. `<cycles>` is the fastest of 5 calls, in CPU cycles, with the cost of two back-to-back timer reads already taken off (the `I,timer_overhead` line). `cfft_q15_256` is the 256-point complex FFT in q15, `cfft_q31_256` in q31, `cfft_f32_256` in 32-bit float. `maxerr` is the largest difference from the double-precision reference (q15, q31: in least significant bits; f32: relative error times 10^9) and `mac_c_code` is what the same C code gives on a computer. `I,cpu_hz` is the CPU clock.
- The LP-MSPM33C321A and LP-AM13E230 reports are the same text read out of RAM over the debug probe (`tb_log`).
- MSPM0 boards, decoded text: `cfft q15 256   73422 cycles   max error 6 LSB`, made by the lab's run script from the memory read below it. `clk` is the CPU clock.
- MSPM0 boards, memory read: `dsp_result` as 32-bit words. Word 0 is the magic number `d59b0001` (all tests done), word 1 the CPU clock, word 2 the timer-read cost, word 3 the number of tests; then one pair (cycles, error) per test, in this order: q15 64, q15 128, q15 256, q15 512, real FFT q15 256, FIR, biquad, dot product, q31 128, q31 256, f32 256. Worked example, the LP-MSPM0L1306 float run 1: word 24 is `000c8967` = 821,607 cycles, word 25 is `0000008a` = 138; word 1 is `01e84800` = 32,000,000 Hz; 821,607 / 32,000,000 = 25.675 ms.
- LAUNCHXL-F2800137: `r_cfft256=12818` is the cycles of the 256-point complex FFT (best of 5), `r_sysclk` the clock.

Time in milliseconds = cycles / clock * 1,000.


## LAUNCHXL-F2800137 (f2800137)

### f2800137, ram, run 1

Origin: `c2000-launchpad/bench/dsp/build-RAM-O2/run.txt` in the lab's notebook. code in RAM; the scripting tool's read-out of the result words, one load, best of 5 inside it. Unchanged except that the lab's folder prefix is cut from the four path lines.

```
host_ms=89
stack_used_words=62 of 768
r_magic=3235774467
r_sysclk=120000000
r_overhead=0
r_cfft256=12818
r_cfft1024=62440
r_rfft256=6450
r_rfft1024=32086
r_cfft1024_out=36864
out_cfft256: 512 floats saved to c2000-launchpad/bench/dsp/build-RAM-O2/cfft256.json
out_rfft256: 256 floats saved to c2000-launchpad/bench/dsp/build-RAM-O2/rfft256.json
buf_b: 1024 floats saved to c2000-launchpad/bench/dsp/build-RAM-O2/rfft1024.json
*r_cfft1024_out: 2048 floats saved to c2000-launchpad/bench/dsp/build-RAM-O2/cfft1024.json
```

### f2800137, flash, run 1

Origin: `c2000-launchpad/bench/dsp/build-FLASH-O2/run.txt` in the lab's notebook. code in flash; one load, best of 5 inside it. Unchanged except that the lab's folder prefix is cut from the four path lines.

```
host_ms=107
stack_used_words=62 of 768
r_magic=3235774467
r_sysclk=120000000
r_overhead=0
r_cfft256=12692
r_cfft1024=61920
r_rfft256=7168
r_rfft1024=36404
r_cfft1024_out=36864
out_cfft256: 512 floats saved to c2000-launchpad/bench/dsp/build-FLASH-O2/cfft256.json
out_rfft256: 256 floats saved to c2000-launchpad/bench/dsp/build-FLASH-O2/rfft256.json
buf_b: 1024 floats saved to c2000-launchpad/bench/dsp/build-FLASH-O2/rfft1024.json
*r_cfft1024_out: 2048 floats saved to c2000-launchpad/bench/dsp/build-FLASH-O2/cfft1024.json
```

### f2800137, ram, accuracy check

Origin: `c2000-launchpad/bench/dsp/check-2026-10-07.txt` in the lab's notebook. the host program `c2000/check.py` run on the outputs that board run saved. Unchanged.

```
# FFT accuracy: dsp/check.py rerun 2026-10-07 on the outputs the board runs of 2026-10-06 saved (no board needed).
# 'relative' is the worst error divided by the largest magnitude in numpy's double-precision FFT.
# In build-RAM-O2 and build-FLASH-O2 the RFFT 1024 line is not valid: the complex FFT that runs after it reuses buf_b,
# so the saved rfft1024.json holds the complex FFT's data. The *-rfftlast builds run the real 1,024-point FFT last
# and print its check in their run.txt (relative 7.2e-07 in both).
== python3 check.py build-RAM-O2
CFFT 256: max abs error 7.26e-04, peak magnitude 134.5, relative 5.4e-06
RFFT 256: max abs error 1.08e-04, peak magnitude 134.5, relative 8.1e-07
CFFT 1024: max abs error 1.48e-02, peak magnitude 537.0, relative 2.8e-05
RFFT 1024: max abs error 5.39e+02, peak magnitude 537.0, relative 1.0e+00
== python3 check.py build-FLASH-O2
CFFT 256: max abs error 7.26e-04, peak magnitude 134.5, relative 5.4e-06
RFFT 256: max abs error 1.08e-04, peak magnitude 134.5, relative 8.1e-07
CFFT 1024: max abs error 1.48e-02, peak magnitude 537.0, relative 2.8e-05
RFFT 1024: max abs error 5.39e+02, peak magnitude 537.0, relative 1.0e+00
```


## LP-AM13E230 (am13e230)

### am13e230, fft, run 1

Origin: `am13e230/data/logs/tb/fft-O3-run1.log` in the lab's notebook. Unchanged.

```
# 2026-10-09 18:22:54 load: 2.53 2.68 3.03
flash 64.7 s
finished: True (read 22.3 s after flash end)
tb_log @0x20000000:
I,image,fft
I,build,fft-O3---200mhz
I,board,lp_am13e230
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,am13e230x_sdk_26_01_00_03_STS nortos
I,cpu_hz,200000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3251,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8287,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15093,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,37930,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,13916,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,5975,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2541,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,717,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14239,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,27166,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,23353,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```

### am13e230, fft, run 2

Origin: `am13e230/data/logs/tb/fft-O3-run2.log` in the lab's notebook. Unchanged.

```
# 2026-10-09 18:24:23 load: 2.16 2.55 2.94
flash 4.8 s
finished: True (read 22.4 s after flash end)
tb_log @0x20000000:
I,image,fft
I,build,fft-O3---200mhz
I,board,lp_am13e230
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,am13e230x_sdk_26_01_00_03_STS nortos
I,cpu_hz,200000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3251,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8287,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15093,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,37930,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,13916,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,5975,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2541,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,717,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14239,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,27166,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,23353,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```

### am13e230, fft, run 3

Origin: `am13e230/data/logs/tb/fft-O3-run3.log` in the lab's notebook. Unchanged.

```
# 2026-10-09 18:24:53 load: 2.17 2.52 2.92
flash 4.7 s
finished: True (read 22.3 s after flash end)
tb_log @0x20000000:
I,image,fft
I,build,fft-O3---200mhz
I,board,lp_am13e230
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,am13e230x_sdk_26_01_00_03_STS nortos
I,cpu_hz,200000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3251,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8287,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15093,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,37930,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,13916,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,5975,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2541,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,717,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14239,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,27166,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,23353,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```


## LP-MSPM33C321A (mspm33c321a)

### mspm33c321a, fft, run 1

Origin: `mspm33c321a/bench/logs/tb/fft-O3-160-run1.log` in the lab's notebook. 160 MHz. Unchanged.

```
# 2026-10-09 16:13:47 load: 6.85 7.76 6.02
flash 22.4 s
done after 9.7 s from flash end
tb_log @0x30000000:
I,image,fft
I,build,fft-O3---160mhz
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,4585,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,12451,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,21564,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,56503,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,19512,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,16665,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2871,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1619,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,20460,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,38333,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,32582,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```

### mspm33c321a, fft, run 2

Origin: `mspm33c321a/bench/logs/tb/fft-O3-160-run2.log` in the lab's notebook. 160 MHz. Unchanged.

```
# 2026-10-09 16:14:26 load: 6.56 7.58 6.03
flash 11.7 s
done after 9.5 s from flash end
tb_log @0x30000000:
I,image,fft
I,build,fft-O3---160mhz
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,4585,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,12451,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,21564,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,56503,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,19512,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,16665,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2871,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1619,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,20460,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,38333,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,32582,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```

### mspm33c321a, fft, run 3

Origin: `mspm33c321a/bench/logs/tb/fft-O3-160-run3.log` in the lab's notebook. 160 MHz. Unchanged.

```
# 2026-10-09 16:14:54 load: 7.83 7.75 6.14
flash 11.4 s
done after 9.7 s from flash end
tb_log @0x30000000:
I,image,fft
I,build,fft-O3---160mhz
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,timer,DWT CYCCNT; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,8,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,4585,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,12451,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,21564,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,56503,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,19512,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,16665,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2871,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1619,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,20460,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,38333,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,32582,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
```


## LP-EM-CC2755P10 (cc2755p10)

### cc2755p10, fft, run 1

Origin: `cc2755p10/bench/results/fft-O3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2755p10-fft-O3-20261009090346
I,board,lp_em_cc2755p10
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,25,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3239,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8323,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15404,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,38690,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14776,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,13505,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2430,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1077,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,13449,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,25767,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,21576,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,13962608
BENCH DONE
```

### cc2755p10, fft, run 2

Origin: `cc2755p10/bench/results/fft-O3.run2.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2755p10-fft-O3-20261009090346
I,board,lp_em_cc2755p10
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,25,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3239,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8321,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15398,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,38657,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14695,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,13505,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2430,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1077,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,13449,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,25783,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,21501,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,13961686
BENCH DONE
```

### cc2755p10, fft, run 3

Origin: `cc2755p10/bench/results/fft-O3.run3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2755p10-fft-O3-20261009090346
I,board,lp_em_cc2755p10
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,25,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3239,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8316,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,15398,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,38684,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14686,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,13505,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2430,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1077,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,13449,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,25771,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,21535,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,13961794
BENCH DONE
```


## LP-CC1354P10-1 (cc1354p10)

### cc1354p10, fft, run 1

Origin: `cc1354p10/bench/results/fft-O3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc1354p10-fft-O3-20261007203503
I,board,lp_cc1354p10_1
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,28,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3469,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8889,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,16332,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,41049,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14753,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,17359,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2454,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1165,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14196,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,26776,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,22689,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,7634426
BENCH DONE
```

### cc1354p10, fft, run 2

Origin: `cc1354p10/bench/results/fft-O3.run2.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc1354p10-fft-O3-20261007203503
I,board,lp_cc1354p10_1
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,28,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3467,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8887,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,16345,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,41051,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14752,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,17359,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2456,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1165,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14204,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,26780,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,22696,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,7634453
BENCH DONE
```

### cc1354p10, fft, run 3

Origin: `cc1354p10/bench/results/fft-O3.run3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc1354p10-fft-O3-20261007203503
I,board,lp_cc1354p10_1
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)
I,timer_overhead,28,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3469,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,8889,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,16332,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,41049,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,14753,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,17359,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2454,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1165,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,14196,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,26776,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,22689,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,7634422
BENCH DONE
```


## LP-EM-CC2340R5 (cc2340r5)

### cc2340r5, fft, run 1

Origin: `cc2340r5/bench/results/fft-O3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2340r5-fft-O3-20261007202301
I,board,lp_em_cc2340r5
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,38,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,15435,ok,maxerr=4_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,37016,ok,maxerr=10_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,80887,ok,maxerr=6_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,186182,ok,maxerr=12_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,53454,ok,maxerr=9_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,36210,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,17185,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,3408,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,120285,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,258324,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,878416,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,16312450
BENCH DONE
```

### cc2340r5, fft, run 2

Origin: `cc2340r5/bench/results/fft-O3.run2.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2340r5-fft-O3-20261007202301
I,board,lp_em_cc2340r5
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,38,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,15435,ok,maxerr=4_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,37016,ok,maxerr=10_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,80887,ok,maxerr=6_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,186182,ok,maxerr=12_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,53454,ok,maxerr=9_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,36210,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,17185,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,3408,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,120285,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,258324,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,878416,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,16312456
BENCH DONE
```

### cc2340r5, fft, run 3

Origin: `cc2340r5/bench/results/fft-O3.run3.txt` in the lab's notebook. Unchanged.

```
BENCH START fft
I,pass,1
I,image,fft
I,build,cc2340r5-fft-O3-20261007202301
I,board,lp_em_cc2340r5
I,optimization,-O3 (harness; CMSIS-DSP prebuilt)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,38,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,15435,ok,maxerr=4_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,37016,ok,maxerr=10_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,80887,ok,maxerr=6_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,186182,ok,maxerr=12_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,53454,ok,maxerr=9_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,36210,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,17185,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,3408,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,120285,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,258324,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,878416,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,cycles_now,16312454
BENCH DONE
```


## LP-EM-CC35X1 (cc35x1)

### cc35x1, fft, run 1

Origin: `cc35x1/bench/data/speed-2026-11-02/fft-O3.run1.txt` in the lab's notebook. the one kept file; it holds the report twice, once on lines that start with `# ` and once as the BENCH block. Unchanged.

```
 CY# tb_start: uart open
# R,dsp,cfft_q15_64,3118,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
# R,dsp,cfft_q15_128,7980,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
# R,dsp,cfft_q15_256,14771,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
# R,dsp,cfft_q15_512,36977,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
# R,dsp,rfft_q15_256,20862,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
# R,dsp,fir_q15_32x64,13484,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
# R,dsp,biquad_q15_2x64,2403,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
# R,dsp,dot_q15_256,1076,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
# R,dsp,cfft_q31_128,12759,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
# R,dsp,cfft_q31_256,24325,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
# R,dsp,cfft_f32_256,20859,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
BENCH START fft-O3-freertos-160mhz
I,image,fft
I,build,fft-O3-freertos-160mhz
I,board,lp_em_cc35x1
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_wifi_sdk_10_20_00_39 FreeRTOS, drivers/uart2echo
I,cpu_hz,160000000,ClockP_getCpuFreq
I,systick_load,159999,tick 1000 Hz
I,timer,DWT CYCCNT read 0 or did not move (0 to 0); fell back to FreeRTOS tick x LOAD + SysTick VAL; 1 tick = 1 CPU cycle
I,cmsis_dsp,arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)
I,timer_overhead,48,cycles of two back-to-back timer reads; subtracted from every row
R,dsp,cfft_q15_64,3118,ok,maxerr=3_lsb;mac_c_code=4;bound=16;net_of_timer_read
R,dsp,cfft_q15_128,7980,ok,maxerr=8_lsb;mac_c_code=10;bound=16;net_of_timer_read
R,dsp,cfft_q15_256,14771,ok,maxerr=4_lsb;mac_c_code=6;bound=16;net_of_timer_read
R,dsp,cfft_q15_512,36977,ok,maxerr=10_lsb;mac_c_code=12;bound=16;net_of_timer_read
R,dsp,rfft_q15_256,20862,ok,maxerr=6_lsb;mac_c_code=9;bound=16;net_of_timer_read
R,dsp,fir_q15_32x64,13484,ok,maxerr=1_lsb;mac_c_code=1;bound=16;net_of_timer_read
R,dsp,biquad_q15_2x64,2403,ok,maxerr=5_lsb;mac_c_code=5;bound=16;net_of_timer_read
R,dsp,dot_q15_256,1076,ok,maxerr=0_lsb;mac_c_code=0;bound=0;net_of_timer_read
R,dsp,cfft_q31_128,12759,ok,maxerr=19_lsb;mac_c_code=19;bound=64;net_of_timer_read
R,dsp,cfft_q31_256,24325,ok,maxerr=12_lsb;mac_c_code=12;bound=64;net_of_timer_read
R,dsp,cfft_f32_256,20859,ok,maxerr=138_rel_x1e9;mac_c_code=138;bound=10000;net_of_timer_read
I,results,11,0 failed
I,pass,1
BENCH DONE
```


## LP-MSPM0G3519 (mspm0g3519)

### mspm0g3519, main, run 1

Origin: `mspm0g3519/bench/gp/results/dsp_main_O3.dsp.run1.txt` in the lab's notebook. decoded by the lab's `dsp_run.sh`; the unnumbered `dsp_main_O3.dsp.txt` holds the same text. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x2020f800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14072 cycles   max error 4 LSB
cfft q15 128         34303 cycles   max error 10 LSB
cfft q15 256         73422 cycles   max error 6 LSB
cfft q15 512        171224 cycles   max error 12 LSB
fir q15 32x64        35465 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3659 cycles   max error 0 LSB
cfft q31 128        119929 cycles   max error 19 LSB
cfft q31 256        257220 cycles   max error 12 LSB
```

### mspm0g3519, main, run 2

Origin: `mspm0g3519/bench/gp/results/dsp_main_O3.dsp.run2.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x2020f800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14072 cycles   max error 4 LSB
cfft q15 128         34303 cycles   max error 10 LSB
cfft q15 256         73422 cycles   max error 6 LSB
cfft q15 512        171224 cycles   max error 12 LSB
fir q15 32x64        35465 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3659 cycles   max error 0 LSB
cfft q31 128        119929 cycles   max error 19 LSB
cfft q31 256        257220 cycles   max error 12 LSB
```

### mspm0g3519, main, run 3

Origin: `mspm0g3519/bench/gp/results/dsp_main_O3.dsp.run3.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x2020f800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14072 cycles   max error 4 LSB
cfft q15 128         34303 cycles   max error 10 LSB
cfft q15 256         73422 cycles   max error 6 LSB
cfft q15 512        171224 cycles   max error 12 LSB
fir q15 32x64        35465 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3659 cycles   max error 0 LSB
cfft q31 128        119929 cycles   max error 19 LSB
cfft q31 256        257220 cycles   max error 12 LSB
```

### mspm0g3519, main, raw words

Origin: `mspm0g3519/bench/gp/results/dsp_main_O3.dsp.ram.txt` in the lab's notebook. the OpenOCD memory read the decoded text comes from (the only raw dump kept for this image). Unchanged.

```
0x20200800: d59b0001 04c4b400 00000008 0000000b 000036f8 00000004 000085ff 0000000a 
0x20200820: 00011ece 00000006 00029cd8 0000000c 00000000 00000000 00008a89 00000001 
0x20200840: 00004717 00000005 00000e4b 00000000 0001d479 00000013 0003ecc4 0000000c 
0x20200860: 00000000 00000000 
dumped 4096 bytes in 0.020327s (196.783 KiB/s)
```

### mspm0g3519, f32, run 1

Origin: `mspm0g3519/bench/gp/results/dsp_f32_O3.dsp.txt` in the lab's notebook. decoded; the only report kept for the float image. Unchanged.

```
image dsp_f32_O3: stack 2048 bytes reserved at 0x2020f800; deepest use 580 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft f32 256        884407 cycles   max error 138 x1e-9 of full scale
```

### mspm0g3519, f32, raw words

Origin: `mspm0g3519/bench/gp/results/dsp_f32_O3.dsp.ram.txt` in the lab's notebook. the OpenOCD memory read it comes from. Unchanged.

```
0x20200800: d59b0001 04c4b400 00000008 0000000b 00000000 00000000 00000000 00000000 
0x20200820: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20200840: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20200860: 000d7eb7 0000008a 
dumped 4096 bytes in 0.016783s (238.336 KiB/s)
```


## LP-MSPM0G5187 (mspm0g5187)

### mspm0g5187, main, run 1

Origin: `mspm0g5187/bench/gp/results/dsp_main_O3.dsp.txt` in the lab's notebook. decoded by the lab's `dsp_run.sh`. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x20207800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14074 cycles   max error 4 LSB
cfft q15 128         34309 cycles   max error 10 LSB
cfft q15 256         73424 cycles   max error 6 LSB
cfft q15 512        171230 cycles   max error 12 LSB
fir q15 32x64        35469 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3578 cycles   max error 0 LSB
cfft q31 128        121987 cycles   max error 19 LSB
cfft q31 256        261832 cycles   max error 12 LSB
```

### mspm0g5187, main, run 2

Origin: `mspm0g5187/bench/gp/results/dsp_main_O3.dsp.run2.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x20207800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14074 cycles   max error 4 LSB
cfft q15 128         34309 cycles   max error 10 LSB
cfft q15 256         73424 cycles   max error 6 LSB
cfft q15 512        171230 cycles   max error 12 LSB
fir q15 32x64        35469 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3578 cycles   max error 0 LSB
cfft q31 128        121987 cycles   max error 19 LSB
cfft q31 256        261832 cycles   max error 12 LSB
```

### mspm0g5187, main, run 3

Origin: `mspm0g5187/bench/gp/results/dsp_main_O3.dsp.run3.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_main_O3: stack 2048 bytes reserved at 0x20207800; deepest use 684 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft q15 64          14074 cycles   max error 4 LSB
cfft q15 128         34309 cycles   max error 10 LSB
cfft q15 256         73424 cycles   max error 6 LSB
cfft q15 512        171230 cycles   max error 12 LSB
fir q15 32x64        35469 cycles   max error 1 LSB
biquad q15 2x64      18199 cycles   max error 5 LSB
dot q15 256           3578 cycles   max error 0 LSB
cfft q31 128        121987 cycles   max error 19 LSB
cfft q31 256        261832 cycles   max error 12 LSB
```

### mspm0g5187, main, raw words

Origin: `mspm0g5187/bench/gp/results/dsp_main_O3.dsp.ram.txt` in the lab's notebook. the OpenOCD memory read (one kept). Unchanged.

```
0x20200800: d59b0001 04c4b400 00000008 0000000b 000036fa 00000004 00008605 0000000a 
0x20200820: 00011ed0 00000006 00029cde 0000000c 00000000 00000000 00008a8d 00000001 
0x20200840: 00004717 00000005 00000dfa 00000000 0001dc83 00000013 0003fec8 0000000c 
0x20200860: 00000000 00000000 
dumped 4096 bytes in 0.015560s (257.069 KiB/s)
```

### mspm0g5187, f32, run 1

Origin: `mspm0g5187/bench/gp/results/dsp_f32_O3.dsp.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_f32_O3: stack 2048 bytes reserved at 0x20207800; deepest use 580 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft f32 256        876261 cycles   max error 138 x1e-9 of full scale
```

### mspm0g5187, f32, run 2

Origin: `mspm0g5187/bench/gp/results/dsp_f32_O3.dsp.run2.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_f32_O3: stack 2048 bytes reserved at 0x20207800; deepest use 580 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft f32 256        876261 cycles   max error 138 x1e-9 of full scale
```

### mspm0g5187, f32, run 3

Origin: `mspm0g5187/bench/gp/results/dsp_f32_O3.dsp.run3.txt` in the lab's notebook. decoded. Unchanged.

```
image dsp_f32_O3: stack 2048 bytes reserved at 0x20207800; deepest use 580 bytes; within the reserved stack
magic 0xd59b0001 (want 0xd59b0001)  clk 80000000  timer overhead 8 cycles (already subtracted)  n_tests 11
cfft f32 256        876261 cycles   max error 138 x1e-9 of full scale
```

### mspm0g5187, f32, raw words

Origin: `mspm0g5187/bench/gp/results/dsp_f32_O3.dsp.ram.txt` in the lab's notebook. the OpenOCD memory read (one kept). Unchanged.

```
0x20200800: d59b0001 04c4b400 00000008 0000000b 00000000 00000000 00000000 00000000 
0x20200820: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20200840: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20200860: 000d5ee5 0000008a 
dumped 4096 bytes in 0.015478s (258.431 KiB/s)
```


## LP-MSPM0L1306 (mspm0l1306)

### mspm0l1306, main, run 1

Origin: `mspm0l1306/bench/dsp/build-main-O3-32/ram.txt` in the lab's notebook. the OpenOCD memory read, 2026-10-06; the only run of this image; word 3 is 10, the result table had 10 rows then (11 now). Unchanged.

```
0x20000800: d59b0001 01e84800 00000008 0000000a 00003584 00000004 00008209 0000000a 
0x20000820: 000119b4 00000006 00028dc8 0000000c 00000000 00000000 00007edb 00000001 
0x20000840: 00003cf9 00000005 00000d49 00000000 0001be2a 00000013 0003c077 0000000c 
dumped 4096 bytes in 0.029627s (135.012 KiB/s)
```

### mspm0l1306, f32, run 1

Origin: `mspm0l1306/bench/dsp/build-f32-O3-32/run1/ram.txt` in the lab's notebook. the OpenOCD memory read. Unchanged.

```
0x20000800: d59b0001 01e84800 00000008 0000000b 00000000 00000000 00000000 00000000 
0x20000820: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000840: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000860: 000c8967 0000008a 
dumped 4096 bytes in 0.030222s (132.354 KiB/s)
```

### mspm0l1306, f32, run 2

Origin: `mspm0l1306/bench/dsp/build-f32-O3-32/run2/ram.txt` in the lab's notebook. the OpenOCD memory read. Unchanged.

```
0x20000800: d59b0001 01e84800 00000008 0000000b 00000000 00000000 00000000 00000000 
0x20000820: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000840: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000860: 000c8967 0000008a 
dumped 4096 bytes in 0.030911s (129.404 KiB/s)
```

### mspm0l1306, f32, run 3

Origin: `mspm0l1306/bench/dsp/build-f32-O3-32/run3/ram.txt` in the lab's notebook. the OpenOCD memory read. Unchanged.

```
0x20000800: d59b0001 01e84800 00000008 0000000b 00000000 00000000 00000000 00000000 
0x20000820: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000840: 00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
0x20000860: 000c8967 0000008a 
dumped 4096 bytes in 0.028993s (137.964 KiB/s)
```
