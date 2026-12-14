#!/bin/bash
# Builds the four size programs (test/small/size_progs.c) for both small boards three ways and prints one row each: text, data+bss as tiarmsize reports.
#   size_table.sh > sizes.txt     (two jobs at most: builds run one after another)
# Columns: board program variant text data bss. Variants: dl (TI DriverLib alone, -O2), dl-nolibc (DriverLib alone, UART program without printf),
# hal-O2, hal-Os, hal-Oz (the STM32 layer, FR_SMALL build.sh, the program's calls decide which vector handlers stay).
HERE="$(cd "$(dirname "$0")/../.." && pwd)"; OUT="${OUT:-$HERE/out}"; export OUT
for b in mspm0l1306 mspm0c1104; do for p in BLINK UART TIMER ADC; do
  row() { BOARD=$b "$@" 2>&1 | awk -v b=$b -v p=$p -v v="$V" '/^[ \t]*[0-9]+[ \t]/{print b, p, v, $1, $2, $3}'; }
  V=dl;        row "$HERE/build_dl.sh" "sz_dl_${p}_$b" "$HERE/test/small/size_progs.c" -DPROG_$p
  [ $p = UART ] && { V=dl-nolibc; row "$HERE/build_dl.sh" "sz_dln_${p}_$b" "$HERE/test/small/size_progs.c" -DPROG_$p -DDL_STRING_LOOP; }
  for o in O2 Os Oz; do V=hal-$o; FR_OPT=-$o row "$HERE/build.sh" "sz_hal_${o}_${p}_$b" "$HERE/boards/$b/selftest.syscfg" "$HERE/test/small/size_progs.c" -DUSE_HAL -DPROG_$p; done
done; done
