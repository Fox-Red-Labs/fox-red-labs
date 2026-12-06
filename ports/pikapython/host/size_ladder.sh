#!/bin/bash
# bash host/size_ladder.sh  - the flash ladder of the bytecode-only image: each row switches one thing and reads the text column of tiarmsize
# (code plus constants, no board is touched). Row 0 is the shipped configuration. Needs a BC=1 build done once (gen, api).
cd "$(dirname "$0")/.."
# Output goes to $LOGDIR (default out-size/), never to the shipped logs/.
LOGDIR=${LOGDIR:-out-size}; mkdir -p "$LOGDIR"
OUTL=$LOGDIR/size.txt
row() {  # label, then env assignments
  L=$1; shift
  rm -rf out-ladder
  env "$@" BC=1 STACK=1552 HEAP=2048 HEAPLD=0 OUT=out-ladder bash build.sh > /dev/null 2>&1
  S=$(tail -1 out-ladder/size.txt 2>/dev/null)
  printf "%-62s %s\n" "$L" "$(echo $S | awk '{print $1" B text"}')" | tee -a $OUTL
}
: > $OUTL
echo "Flash ladder, LP-MSPM0L1306 bytecode-only image (text column; chip flash 65,528 B). PikaPython 1.14.0 (99ea824). The prompt build's ladder is host/size_table.sh." | tee -a $OUTL
echo "Compiler: $(python3 ../../tools/frl/toolpath.py ticlang --path --version 5.1.1.LTS 2>/dev/null)" | tee -a $OUTL
row "0 shipped: no parser, no shell, no library, 11+3 test programs, -Os" OPT=-Os
row "1 -Oz" OPT=-Oz
row "2 exceptions off (try/except dropped from the VM)" OPT=-Os CFX=-DPIKA_SYNTAX_EXCEPTION_ENABLE=0
row "3 list/dict/tuple literals on (PIKA_BUILTIN_STRUCT_ENABLE=1)" OPT=-Os STRUCT=1
row "4 TI C library malloc instead of the 8-byte-granule heap" OPT=-Os NOBM=1
echo "Written to $OUTL; the numbers kept in the repository are in logs/size.txt." | tee -a $OUTL
