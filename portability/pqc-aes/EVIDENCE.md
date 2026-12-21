# Raw reports behind the key-exchange and AES rows

Each block is one captured report, as the board printed it, from the runs the rows in [README.md](README.md) cite. Three loads or runs per board, so you can see the spread the stored value (the median) came from. Only host paths and probe serials were removed. Terms: [docs/vocab.md](../../docs/vocab.md).

How to read a line: `R,<test>,<name>,<cycles>,<ok|FAIL>,<note>` is one result in CPU cycles; `I,...` lines are setup facts; the known-answer lines (`kat_...`) must say `ok` before any timing counts.

What is left out, and why:

- The CC2755P10 key-exchange files hold earlier output of another image before the report; only the first complete `BENCH START pqc` to `BENCH DONE` block is kept.
- No raw report exists for the MSPM0G3519 key exchange (its row cites the board's write-up) or for the single-run MSPM33C321A, AM13E230 and MSPM0G3507 AES rows. Those rows are stored values only.
- The stamps files (host time per line) are not included.

## AES

### CC2755P10, run 1

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2755p10-aes-O2-20261009083119
I,board,lp_em_cc2755p10
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,226909,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_ecb_dec_1k,434211,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_enc_1k,232771,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_dec_1k,441071,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,memcpy_1k,7216,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,2460,ok,matches_sw;AESECB_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,2910,ok,matches_sw;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,642,ok,one_16_byte_block;driver_call_overhead;key_setup_inside
R,aes,hw_cbc_enc_16b,1144,ok,one_16_byte_block;F.2.1_block1_checked;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,sw_ecb_enc_16b,3462,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_outside
R,aes,sw_ecb_enc_16b_key,4621,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_inside
R,aes,sw_key_expand,1217,ok,tiny-AES-c_key_expansion
I,results,19,0 failed
I,cycles_now,20211169
BENCH DONE
```

### CC2755P10, run 2

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2755p10-aes-O2-20261009083119
I,board,lp_em_cc2755p10
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,226910,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_ecb_dec_1k,434200,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_enc_1k,232765,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_dec_1k,441078,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,memcpy_1k,7216,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,2445,ok,matches_sw;AESECB_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,2919,ok,matches_sw;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,643,ok,one_16_byte_block;driver_call_overhead;key_setup_inside
R,aes,hw_cbc_enc_16b,1156,ok,one_16_byte_block;F.2.1_block1_checked;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,sw_ecb_enc_16b,3463,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_outside
R,aes,sw_ecb_enc_16b_key,4621,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_inside
R,aes,sw_key_expand,1215,ok,tiny-AES-c_key_expansion
I,results,19,0 failed
I,cycles_now,20211257
BENCH DONE
```

### CC2755P10, run 3

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2755p10-aes-O2-20261009083119
I,board,lp_em_cc2755p10
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,226909,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_ecb_dec_1k,434211,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_enc_1k,232771,ok,tiny-AES-c;includes_1k_memcpy;key_setup_outside
R,aes,sw_cbc_dec_1k,441083,ok,roundtrip;includes_1k_memcpy;key_setup_outside
R,aes,memcpy_1k,7216,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,2428,ok,matches_sw;AESECB_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,2908,ok,matches_sw;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,644,ok,one_16_byte_block;driver_call_overhead;key_setup_inside
R,aes,hw_cbc_enc_16b,1155,ok,one_16_byte_block;F.2.1_block1_checked;AESCBC_oneStepEncrypt_polling;key_setup_inside
R,aes,sw_ecb_enc_16b,3462,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_outside
R,aes,sw_ecb_enc_16b_key,4621,ok,tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_inside
R,aes,sw_key_expand,1214,ok,tiny-AES-c_key_expansion
I,results,19,0 failed
I,cycles_now,20210902
BENCH DONE
```

### CC2340R5, run 1

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2340r5-aes-O2-20261007202333
I,board,lp_em_cc2340r5
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,416706,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,747572,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,423741,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,771088,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,9312,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,3250,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,4081,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,1178,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1967,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,13287133
BENCH DONE
```

### CC2340R5, run 2

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2340r5-aes-O2-20261007202333
I,board,lp_em_cc2340r5
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,416706,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,747572,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,423741,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,771088,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,9312,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,3250,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,4081,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,1178,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1967,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,13287136
BENCH DONE
```

### CC2340R5, run 3

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc2340r5-aes-O2-20261007202333
I,board,lp_em_cc2340r5
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,hw_not_supported;status=-7
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,416706,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,747572,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,423741,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,771087,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,9312,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,3250,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_cbc_enc_1k,4081,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,0,ok,hw_not_supported;status=-7
R,aes,hw_ecb_enc_16b,1178,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1967,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,13287130
BENCH DONE
```

### CC1354P10, run 1

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc1354p10-aes-O2-20261007203511
I,board,lp_cc1354p10_1
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,243419,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,450592,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,249272,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,457449,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,8241,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,4759,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,4806,ok,roundtrip;AESECB_oneStepDecrypt_polling
R,aes,hw_cbc_enc_1k,5414,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,5404,ok,roundtrip;AESCBC_oneStepDecrypt_polling
R,aes,hw_ecb_enc_16b,1466,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1340,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,10327448
BENCH DONE
```

### CC1354P10, run 2

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc1354p10-aes-O2-20261007203511
I,board,lp_cc1354p10_1
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,243416,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,450591,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,249270,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,457452,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,8241,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,4760,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,4806,ok,roundtrip;AESECB_oneStepDecrypt_polling
R,aes,hw_cbc_enc_1k,5414,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,5402,ok,roundtrip;AESCBC_oneStepDecrypt_polling
R,aes,hw_ecb_enc_16b,1465,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1339,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,10327473
BENCH DONE
```

### CC1354P10, run 3

```
BENCH START aes
I,pass,1
I,image,aes
I,build,cc1354p10-aes-O2-20261007203511
I,board,lp_cc1354p10_1
I,optimization,-O2 (as the MSPM0G3507 run)
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,aes_driver_open,ecb_ok,cbc_ok
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block_enc,0,ok,enc
R,aes,hw_fips197_block_dec,0,ok,dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1_enc
R,aes,sw_ecb_enc_1k,243416,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_ecb_dec_1k,450591,ok,roundtrip;includes_1k_memcpy
R,aes,sw_cbc_enc_1k,249270,ok,tiny-AES-c;includes_1k_memcpy
R,aes,sw_cbc_dec_1k,457452,ok,roundtrip;includes_1k_memcpy
R,aes,memcpy_1k,8241,ok,subtract_from_the_sw_rows_if_wanted
R,aes,hw_ecb_enc_1k,4760,ok,matches_sw;AESECB_oneStepEncrypt_polling
R,aes,hw_ecb_dec_1k,4806,ok,roundtrip;AESECB_oneStepDecrypt_polling
R,aes,hw_cbc_enc_1k,5414,ok,matches_sw;AESCBC_oneStepEncrypt_polling
R,aes,hw_cbc_dec_1k,5402,ok,roundtrip;AESCBC_oneStepDecrypt_polling
R,aes,hw_ecb_enc_16b,1465,ok,one_16_byte_block;driver_call_overhead
R,aes,sw_key_expand,1339,ok,tiny-AES-c_key_expansion
I,results,16,0 failed
I,cycles_now,10327473
BENCH DONE
```

### MSPM0G3519, run 1

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431651,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757981,ok,roundtrip
R,aes,sw_cbc_enc_1k,438838,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780863,ok,roundtrip
R,aes,hw_ecb_enc_1k,9555,ok,matches_sw
R,aes,hw_ecb_dec_1k,9586,ok,roundtrip
R,aes,hw_cbc_enc_1k,9576,ok,matches_sw
R,aes,hw_cbc_dec_1k,9607,ok,roundtrip
R,aes,sw_key_expand,1880,ok,tiny-AES-c_key_expansion
BENCH DONE
```

### MSPM0G3519, run 2

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431651,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757981,ok,roundtrip
R,aes,sw_cbc_enc_1k,438838,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780863,ok,roundtrip
R,aes,hw_ecb_enc_1k,9555,ok,matches_sw
R,aes,hw_ecb_dec_1k,9586,ok,roundtrip
R,aes,hw_cbc_enc_1k,9576,ok,matches_sw
R,aes,hw_cbc_dec_1k,9607,ok,roundtrip
R,aes,sw_key_expand,1880,ok,tiny-AES-c_key_expansion
BENCH DONE
```

### MSPM0G3519, run 3

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431651,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757981,ok,roundtrip
R,aes,sw_cbc_enc_1k,438838,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780863,ok,roundtrip
R,aes,hw_ecb_enc_1k,9555,ok,matches_sw
R,aes,hw_ecb_dec_1k,9586,ok,roundtrip
R,aes,hw_cbc_enc_1k,9576,ok,matches_sw
R,aes,hw_cbc_dec_1k,9607,ok,roundtrip
R,aes,sw_key_expand,1880,ok,tiny-AES-c_key_expansion
BENCH DONE
```

### MSPM0G5187, run 1

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431528,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757980,ok,roundtrip
R,aes,sw_cbc_enc_1k,438836,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780862,ok,roundtrip
R,aes,hw_ecb_enc_1k,9620,ok,matches_sw
R,aes,hw_ecb_dec_1k,9660,ok,roundtrip
R,aes,hw_cbc_enc_1k,9641,ok,matches_sw
R,aes,hw_cbc_dec_1k,9681,ok,roundtrip
R,aes,sw_key_expand,1871,ok,tiny-AES-c_key_expansion
BENCH DONE
```

### MSPM0G5187, run 2

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431528,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757980,ok,roundtrip
R,aes,sw_cbc_enc_1k,438836,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780862,ok,roundtrip
R,aes,hw_ecb_enc_1k,9620,ok,matches_sw
R,aes,hw_ecb_dec_1k,9660,ok,roundtrip
R,aes,hw_cbc_enc_1k,9641,ok,matches_sw
R,aes,hw_cbc_dec_1k,9681,ok,roundtrip
R,aes,sw_key_expand,1871,ok,tiny-AES-c_key_expansion
BENCH DONE
```

### MSPM0G5187, run 3

```
BENCH START aes
R,aes,sw_fips197_block,0,ok,enc_and_dec
R,aes,hw_fips197_block,0,ok,enc_and_dec
R,aes,sw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,hw_sp800_38a_cbc,0,ok,F.2.1_block1
R,aes,sw_ecb_enc_1k,431528,ok,tiny-AES-c
R,aes,sw_ecb_dec_1k,757980,ok,roundtrip
R,aes,sw_cbc_enc_1k,438836,ok,tiny-AES-c
R,aes,sw_cbc_dec_1k,780862,ok,roundtrip
R,aes,hw_ecb_enc_1k,9620,ok,matches_sw
R,aes,hw_ecb_dec_1k,9660,ok,roundtrip
R,aes,hw_cbc_enc_1k,9641,ok,matches_sw
R,aes,hw_cbc_dec_1k,9681,ok,roundtrip
R,aes,sw_key_expand,1871,ok,tiny-AES-c_key_expansion
BENCH DONE
```

## ML-KEM-768 key exchange

### CC2755P10, load 1

```
BENCH START pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,961264,ok,runs 961871/961264/961258
R,pqc,stack_keygen,15096,ok,net of caller frames
mlkem768_keygen cycles 961871 961264 961258 median 961264 (10013 us at 96 MHz) stack 15096 B
R,pqc,mlkem768_encaps,1110465,ok,runs 1110675/1110465/1110335
R,pqc,stack_encaps,20504,ok,net of caller frames
mlkem768_encaps cycles 1110675 1110465 1110335 median 1110465 (11567 us at 96 MHz) stack 20504 B
R,pqc,mlkem768_decaps,1348845,ok,runs 1348797/1349342/1348845
R,pqc,stack_decaps,19192,ok,net of caller frames
mlkem768_decaps cycles 1348797 1349342 1348845 median 1348845 (14050 us at 96 MHz) stack 19192 B
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
ML-DSA-44 KAT keygen PASS, sign hedged PASS, sign deterministic PASS, verify valid PASS, invalid PASS, round trip PASS
ML-DSA-44 KAT PASS
R,pqc,mldsa44_keygen,2294250,ok,runs 2294741/2293929/2294250
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
mldsa44_keygen cycles 2294741 2293929 2294250 median 2294250 (23898 us at 96 MHz) stack 32792 B
R,pqc,mldsa44_sign,4766767,ok,runs 4766632/4766890/4766767
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
mldsa44_sign cycles 4766632 4766890 4766767 median 4766767 (49653 us at 96 MHz) stack 51320 B
R,pqc,mldsa44_verify,2329896,ok,runs 2329896/2329814/2330123
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
mldsa44_verify cycles 2329896 2329814 2330123 median 2329896 (24269 us at 96 MHz) stack 30904 B
R,pqc,mldsa44_sign16,5991787,ok,16 messages: min 3559244 max 16689604 mean 7124019
mldsa44_sign over 16 messages: min 3559244 median 5991787 mean 7124019 max 16689604 cycles
I,results,kat pass

BENCH REPEAT pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,961264,ok,runs 961871/961264/961258
R,pqc,stack_keygen,15096,ok,net of caller frames
R,pqc,mlkem768_encaps,1110465,ok,runs 1110675/1110465/1110335
R,pqc,stack_encaps,20504,ok,net of caller frames
R,pqc,mlkem768_decaps,1348845,ok,runs 1348797/1349342/1348845
R,pqc,stack_decaps,19192,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,2294250,ok,runs 2294741/2293929/2294250
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
R,pqc,mldsa44_sign,4766767,ok,runs 4766632/4766890/4766767
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
R,pqc,mldsa44_verify,2329896,ok,runs 2329896/2329814/2330123
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
R,pqc,mldsa44_sign16,5991787,ok,16 messages: min 3559244 max 16689604 mean 7124019
I,results,kat pass
BENCH DONE
```

### CC2755P10, load 2

```
BENCH START pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,961256,ok,runs 961502/961210/961256
R,pqc,stack_keygen,15096,ok,net of caller frames
mlkem768_keygen cycles 961502 961210 961256 median 961256 (10013 us at 96 MHz) stack 15096 B
R,pqc,mlkem768_encaps,1110510,ok,runs 1110714/1110485/1110510
R,pqc,stack_encaps,20504,ok,net of caller frames
mlkem768_encaps cycles 1110714 1110485 1110510 median 1110510 (11567 us at 96 MHz) stack 20504 B
R,pqc,mlkem768_decaps,1348728,ok,runs 1348692/1348728/1348926
R,pqc,stack_decaps,19192,ok,net of caller frames
mlkem768_decaps cycles 1348692 1348728 1348926 median 1348728 (14049 us at 96 MHz) stack 19192 B
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
ML-DSA-44 KAT keygen PASS, sign hedged PASS, sign deterministic PASS, verify valid PASS, invalid PASS, round trip PASS
ML-DSA-44 KAT PASS
R,pqc,mldsa44_keygen,2294200,ok,runs 2294517/2294194/2294200
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
mldsa44_keygen cycles 2294517 2294194 2294200 median 2294200 (23897 us at 96 MHz) stack 32792 B
R,pqc,mldsa44_sign,4766675,ok,runs 4766675/4766200/4767035
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
mldsa44_sign cycles 4766675 4766200 4767035 median 4766675 (49652 us at 96 MHz) stack 51320 B
R,pqc,mldsa44_verify,2329830,ok,runs 2329996/2329676/2329830
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
mldsa44_verify cycles 2329996 2329676 2329830 median 2329830 (24269 us at 96 MHz) stack 30904 B
R,pqc,mldsa44_sign16,5992764,ok,16 messages: min 3559394 max 16689425 mean 7124219
mldsa44_sign over 16 messages: min 3559394 median 5992764 mean 7124219 max 16689425 cycles
I,results,kat pass

BENCH REPEAT pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,961256,ok,runs 961502/961210/961256
R,pqc,stack_keygen,15096,ok,net of caller frames
R,pqc,mlkem768_encaps,1110510,ok,runs 1110714/1110485/1110510
R,pqc,stack_encaps,20504,ok,net of caller frames
R,pqc,mlkem768_decaps,1348728,ok,runs 1348692/1348728/1348926
R,pqc,stack_decaps,19192,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,2294200,ok,runs 2294517/2294194/2294200
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
R,pqc,mldsa44_sign,4766675,ok,runs 4766675/4766200/4767035
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
R,pqc,mldsa44_verify,2329830,ok,runs 2329996/2329676/2329830
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
R,pqc,mldsa44_sign16,5992764,ok,16 messages: min 3559394 max 16689425 mean 7124219
I,results,kat pass
BENCH DONE
```

### CC2755P10, load 3

```
BENCH START pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,961180,ok,runs 961860/961180/961171
R,pqc,stack_keygen,15096,ok,net of caller frames
mlkem768_keygen cycles 961860 961180 961171 median 961180 (10012 us at 96 MHz) stack 15096 B
R,pqc,mlkem768_encaps,1110544,ok,runs 1110457/1110544/1110889
R,pqc,stack_encaps,20504,ok,net of caller frames
mlkem768_encaps cycles 1110457 1110544 1110889 median 1110544 (11568 us at 96 MHz) stack 20504 B
R,pqc,mlkem768_decaps,1348825,ok,runs 1348725/1349036/1348825
R,pqc,stack_decaps,19192,ok,net of caller frames
mlkem768_decaps cycles 1348725 1349036 1348825 median 1348825 (14050 us at 96 MHz) stack 19192 B
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
ML-DSA-44 KAT keygen PASS, sign hedged PASS, sign deterministic PASS, verify valid PASS, invalid PASS, round trip PASS
ML-DSA-44 KAT PASS
R,pqc,mldsa44_keygen,2294082,ok,runs 2294567/2294022/2294082
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
mldsa44_keygen cycles 2294567 2294022 2294082 median 2294082 (23896 us at 96 MHz) stack 32792 B
R,pqc,mldsa44_sign,4766411,ok,runs 4766066/4766628/4766411
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
mldsa44_sign cycles 4766066 4766628 4766411 median 4766411 (49650 us at 96 MHz) stack 51320 B
R,pqc,mldsa44_verify,2329570,ok,runs 2329703/2329570/2329521
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
mldsa44_verify cycles 2329703 2329570 2329521 median 2329570 (24266 us at 96 MHz) stack 30904 B
R,pqc,mldsa44_sign16,5991815,ok,16 messages: min 3559327 max 16689486 mean 7124027
mldsa44_sign over 16 messages: min 3559327 median 5991815 mean 7124027 max 16689486 cycles
I,results,kat pass

BENCH REPEAT pqc
I,image,pqc
I,build,cc2755p10-pqc-O3-20261017145054
I,board,lp_em_cc2755p10
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos
I,cpu_hz,96000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,dwt_check,systick 173373 dwt 173375
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,961180,ok,runs 961860/961180/961171
R,pqc,stack_keygen,15096,ok,net of caller frames
R,pqc,mlkem768_encaps,1110544,ok,runs 1110457/1110544/1110889
R,pqc,stack_encaps,20504,ok,net of caller frames
R,pqc,mlkem768_decaps,1348825,ok,runs 1348725/1349036/1348825
R,pqc,stack_decaps,19192,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,2294082,ok,runs 2294567/2294022/2294082
R,pqc,stack_mldsa44_keygen,32792,ok,net of caller frames
R,pqc,mldsa44_sign,4766411,ok,runs 4766066/4766628/4766411
R,pqc,stack_mldsa44_sign,51320,ok,net of caller frames
R,pqc,mldsa44_verify,2329570,ok,runs 2329703/2329570/2329521
R,pqc,stack_mldsa44_verify,30904,ok,net of caller frames
R,pqc,mldsa44_sign16,5991815,ok,16 messages: min 3559327 max 16689486 mean 7124027
I,results,kat pass
BENCH DONE
```

### MSPM33C321A, load 1

```
flash 19.1 s
done after 13.6 s from flash end
pqc_log @0x30000000:
I,image,pqc
I,build,mspm33c321a-pqc-O3-160-20261017150440
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,1291185,ok,runs 1291201/1291185/1291185
R,pqc,stack_keygen,15104,ok,net of caller frames
R,pqc,mlkem768_encaps,1478913,ok,runs 1478913/1478913/1478913
R,pqc,stack_encaps,20480,ok,net of caller frames
R,pqc,mlkem768_decaps,1800033,ok,runs 1800033/1800033/1800033
R,pqc,stack_decaps,19200,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,3054361,ok,runs 3054370/3054361/3054361
R,pqc,stack_mldsa44_keygen,32800,ok,net of caller frames
R,pqc,mldsa44_sign,6229317,ok,runs 6229317/6229317/6229317
R,pqc,stack_mldsa44_sign,51328,ok,net of caller frames
R,pqc,mldsa44_verify,3114037,ok,runs 3114037/3114037/3114037
R,pqc,stack_mldsa44_verify,30912,ok,net of caller frames
R,pqc,mldsa44_sign16,7822929,ok,16 messages: min 4661802 max 21731907 mean 9296944
R,pqc,sha256_1k_pqc_sym,60974,ok,1024 bytes, runs 61103/60974/60981
I,results,kat pass
```

### MSPM33C321A, load 2

```
flash 22.8 s
done after 9.7 s from flash end
pqc_log @0x30000000:
I,image,pqc
I,build,mspm33c321a-pqc-O3-160-20261017150440
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,1291185,ok,runs 1291201/1291185/1291185
R,pqc,stack_keygen,15104,ok,net of caller frames
R,pqc,mlkem768_encaps,1478913,ok,runs 1478913/1478913/1478913
R,pqc,stack_encaps,20480,ok,net of caller frames
R,pqc,mlkem768_decaps,1800033,ok,runs 1800033/1800033/1800033
R,pqc,stack_decaps,19200,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,3054361,ok,runs 3054370/3054361/3054361
R,pqc,stack_mldsa44_keygen,32800,ok,net of caller frames
R,pqc,mldsa44_sign,6229317,ok,runs 6229317/6229317/6229317
R,pqc,stack_mldsa44_sign,51328,ok,net of caller frames
R,pqc,mldsa44_verify,3114037,ok,runs 3114037/3114037/3114037
R,pqc,stack_mldsa44_verify,30912,ok,net of caller frames
R,pqc,mldsa44_sign16,7822929,ok,16 messages: min 4661802 max 21731907 mean 9296944
R,pqc,sha256_1k_pqc_sym,60974,ok,1024 bytes, runs 61103/60974/60981
I,results,kat pass
```

### MSPM33C321A, load 3

```
flash 18.4 s
done after 9.1 s from flash end
pqc_log @0x30000000:
I,image,pqc
I,build,mspm33c321a-pqc-O3-160-20261017150440
I,board,lp_mspm33c321a
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,sdk,mspm33_sdk_1_04_00_00 nortos
I,cpu_hz,160000000,CPU_HZ of the build
I,stack_size_bytes,65536
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
R,pqc,mlkem768_keygen,1291185,ok,runs 1291201/1291185/1291185
R,pqc,stack_keygen,15104,ok,net of caller frames
R,pqc,mlkem768_encaps,1478913,ok,runs 1478913/1478913/1478913
R,pqc,stack_encaps,20480,ok,net of caller frames
R,pqc,mlkem768_decaps,1800033,ok,runs 1800033/1800033/1800033
R,pqc,stack_decaps,19200,ok,net of caller frames
R,pqc,kat_mldsa44_keygen_nist_acvp_1,0,ok,pk and sk match
R,pqc,kat_mldsa44_sign_hedged_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_sign_deterministic_nist_acvp,0,ok,signature matches
R,pqc,kat_mldsa44_verify_valid_nist_acvp,0,ok,accepted
R,pqc,kat_mldsa44_verify_invalid_nist_acvp,0,ok,rejected
R,pqc,kat_mldsa44_round_trip,0,ok,own signature verifies, flipped message bit rejected
R,pqc,mldsa44_keygen,3054361,ok,runs 3054370/3054361/3054361
R,pqc,stack_mldsa44_keygen,32800,ok,net of caller frames
R,pqc,mldsa44_sign,6229317,ok,runs 6229317/6229317/6229317
R,pqc,stack_mldsa44_sign,51328,ok,net of caller frames
R,pqc,mldsa44_verify,3114037,ok,runs 3114037/3114037/3114037
R,pqc,stack_mldsa44_verify,30912,ok,net of caller frames
R,pqc,mldsa44_sign16,7822929,ok,16 messages: min 4661802 max 21731907 mean 9296944
R,pqc,sha256_1k_pqc_sym,60974,ok,1024 bytes, runs 61103/60974/60981
I,results,kat pass
```

### CC2340R5, load 1

```
BENCH START pqc-cc2340r5
I,pass,1
I,build,cc2340r5-pqc-kem-O3-20261109081913
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,rand,fixed-seed generator (no general-purpose TRNG on the CC23x0)
I,stack_size_bytes,22504
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,1993201,ok,runs 1993201/1993201/1993201
R,pqc,stack_keygen,14876,ok,net of caller frames
mlkem768_keygen cycles 1993201 1993201 1993201 median 1993201 (41525 us at 48 MHz) stack 14876 B
R,pqc,mlkem768_encaps,2379250,ok,runs 2379250/2379250/2379250
R,pqc,stack_encaps,20508,ok,net of caller frames
mlkem768_encaps cycles 2379250 2379250 2379250 median 2379250 (49567 us at 48 MHz) stack 20508 B
R,pqc,mlkem768_decaps,2902947,ok,runs 2902947/2902995/2902947
R,pqc,stack_decaps,19264,ok,net of caller frames
mlkem768_decaps cycles 2902947 2902995 2902947 median 2902947 (60478 us at 48 MHz) stack 19264 B
ML-DSA-44 not in this image
I,results,kat pass
BENCH DONE
```

### CC2340R5, load 2

```
BENCH START pqc-cc2340r5
I,pass,1
I,build,cc2340r5-pqc-kem-O3-20261109081913
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,rand,fixed-seed generator (no general-purpose TRNG on the CC23x0)
I,stack_size_bytes,22504
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,1993201,ok,runs 1993201/1993201/1993201
R,pqc,stack_keygen,14876,ok,net of caller frames
mlkem768_keygen cycles 1993201 1993201 1993201 median 1993201 (41525 us at 48 MHz) stack 14876 B
R,pqc,mlkem768_encaps,2379250,ok,runs 2379250/2379250/2379250
R,pqc,stack_encaps,20508,ok,net of caller frames
mlkem768_encaps cycles 2379250 2379250 2379250 median 2379250 (49567 us at 48 MHz) stack 20508 B
R,pqc,mlkem768_decaps,2902947,ok,runs 2902947/2902995/2902947
R,pqc,stack_decaps,19264,ok,net of caller frames
mlkem768_decaps cycles 2902947 2902995 2902947 median 2902947 (60478 us at 48 MHz) stack 19264 B
ML-DSA-44 not in this image
I,results,kat pass
BENCH DONE
```

### CC2340R5, load 3

```
BENCH START pqc-cc2340r5
I,pass,1
I,build,cc2340r5-pqc-kem-O3-20261109081913
I,optimization,-O3
I,compiler,TI Arm Clang 5.1.1
I,cpu_hz,48000000,ClockP_getCpuFreq
I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
I,rand,fixed-seed generator (no general-purpose TRNG on the CC23x0)
I,stack_size_bytes,22504
R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
KAT PASS
R,pqc,mlkem768_keygen,1993201,ok,runs 1993201/1993201/1993201
R,pqc,stack_keygen,14876,ok,net of caller frames
mlkem768_keygen cycles 1993201 1993201 1993201 median 1993201 (41525 us at 48 MHz) stack 14876 B
R,pqc,mlkem768_encaps,2379250,ok,runs 2379250/2379250/2379250
R,pqc,stack_encaps,20508,ok,net of caller frames
mlkem768_encaps cycles 2379250 2379250 2379250 median 2379250 (49567 us at 48 MHz) stack 20508 B
R,pqc,mlkem768_decaps,2902947,ok,runs 2902947/2902995/2902947
R,pqc,stack_decaps,19264,ok,net of caller frames
mlkem768_decaps cycles 2902947 2902995 2902947 median 2902947 (60478 us at 48 MHz) stack 19264 B
ML-DSA-44 not in this image
I,results,kat pass
BENCH DONE
```

### CC1354P10, load 1

```
OpenSSL: OpenSSL 3.6.4 25 Aug 2026 (Library: OpenSSL 3.6.4 25 Aug 2026)
   board> ÿ
   board> BENCH START pqc-join
   board> I,image,pqc-join
   board> I,build,cc1354p10-pqc-join-O3-20261008204654
   board> I,board,lp_cc1354p10_1
   board> I,optimization,-O3
   board> I,compiler,TI Arm Clang 5.1.1
   board> I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
   board> I,cpu_hz,48000000,ClockP_getCpuFreq
   board> I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
   board> I,dwt_check,systick 180029 dwt 180029
   board> I,stack_size_bytes,24576
   board> R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
   board> R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
   board> R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
   board> R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
   board> R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
   board> KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
   board> KAT PASS
   board> R,pqc,mlkem768_keygen,996518,ok,runs 996602/996518/996491
   board> R,pqc,stack_keygen,15096,ok,net of caller frames
   board> mlkem768_keygen cycles 996602 996518 996491 median 996518 (20760 us at 48 MHz) stack 15096 B
   board> R,pqc,mlkem768_encaps,1152209,ok,runs 1152208/1152209/1152471
   board> R,pqc,stack_encaps,20472,ok,net of caller frames
   board> mlkem768_encaps cycles 1152208 1152209 1152471 median 1152209 (24004 us at 48 MHz) stack 20472 B
   board> R,pqc,mlkem768_decaps,1398195,ok,runs 1398195/1398723/1397714
   board> R,pqc,stack_decaps,19192,ok,net of caller frames
   board> mlkem768_decaps cycles 1398195 1398723 1397714 median 1398195 (29129 us at 48 MHz) stack 19192 B
   board> I,results,kat pass
timed out waiting for @PK from the board
```

### CC1354P10, load 2

```
OpenSSL: OpenSSL 3.6.4 25 Aug 2026 (Library: OpenSSL 3.6.4 25 Aug 2026)
   board> ÿÿ
   board> BENCH START pqc-join
   board> I,image,pqc-join
   board> I,build,cc1354p10-pqc-join-O3-20261008205644
   board> I,board,lp_cc1354p10_1
   board> I,optimization,-O3
   board> I,compiler,TI Arm Clang 5.1.1
   board> I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
   board> I,cpu_hz,48000000,ClockP_getCpuFreq
   board> I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
   board> I,dwt_check,systick 180024 dwt 180024
   board> I,stack_size_bytes,24576
   board> R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
   board> R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
   board> R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
   board> R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
   board> R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
   board> KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
   board> KAT PASS
   board> R,pqc,mlkem768_keygen,996527,ok,runs 996662/996387/996527
   board> R,pqc,stack_keygen,15096,ok,net of caller frames
   board> mlkem768_keygen cycles 996662 996387 996527 median 996527 (20760 us at 48 MHz) stack 15096 B
   board> R,pqc,mlkem768_encaps,1152109,ok,runs 1152509/1152109/1152106
   board> R,pqc,stack_encaps,20472,ok,net of caller frames
   board> mlkem768_encaps cycles 1152509 1152109 1152106 median 1152109 (24002 us at 48 MHz) stack 20472 B
   board> R,pqc,mlkem768_decaps,1398087,ok,runs 1398087/1398011/1398414
   board> R,pqc,stack_decaps,19192,ok,net of caller frames
   board> mlkem768_decaps cycles 1398087 1398011 1398414 median 1398087 (29126 us at 48 MHz) stack 19192 B
   board> I,results,kat pass
   board> join: making an ML-KEM-768 key pair
timed out waiting for @PK from the board
```

### CC1354P10, load 3

```
OpenSSL: OpenSSL 3.6.4 25 Aug 2026 (Library: OpenSSL 3.6.4 25 Aug 2026)
   board> ÿ
   board> BENCH START pqc-join
   board> I,image,pqc-join
   board> I,build,cc1354p10-pqc-join-O3-20261008205644
   board> I,board,lp_cc1354p10_1
   board> I,optimization,-O3
   board> I,compiler,TI Arm Clang 5.1.1
   board> I,sdk,simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos
   board> I,cpu_hz,48000000,ClockP_getCpuFreq
   board> I,timer,SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle
   board> I,dwt_check,systick 180024 dwt 180024
   board> I,stack_size_bytes,24576
   board> R,pqc,kat_keygen_nist_acvp_26,0,ok,ek and dk match
   board> R,pqc,kat_encaps_nist_acvp,0,ok,ciphertext and secret match
   board> R,pqc,kat_decaps_nist_acvp,0,ok,secret matches
   board> R,pqc,kat_implicit_rejection,0,ok,flipped ciphertext bit gives a different secret
   board> R,pqc,kat_key_checks,0,ok,check_pk and check_sk accept the NIST keys
   board> KAT keygen PASS, encaps PASS, decaps PASS, rejection PASS, key checks PASS
   board> KAT PASS
   board> R,pqc,mlkem768_keygen,996612,ok,runs 996612/996887/996585
   board> R,pqc,stack_keygen,15096,ok,net of caller frames
   board> mlkem768_keygen cycles 996612 996887 996585 median 996612 (20762 us at 48 MHz) stack 15096 B
   board> R,pqc,mlkem768_encaps,1152273,ok,runs 1152273/1152392/1152061
   board> R,pqc,stack_encaps,20472,ok,net of caller frames
   board> mlkem768_encaps cycles 1152273 1152392 1152061 median 1152273 (24005 us at 48 MHz) stack 20472 B
   board> R,pqc,mlkem768_decaps,1398305,ok,runs 1397913/1398305/1398319
   board> R,pqc,stack_decaps,19192,ok,net of caller frames
   board> mlkem768_decaps cycles 1397913 1398305 1398319 median 1398305 (29131 us at 48 MHz) stack 19192 B
   board> I,results,kat pass
   board> join: making an ML-KEM-768 key pair
```
