#!/bin/bash
# Link every stage of the flash-size ladder into oversized-flash images (never flashed) and print one line each.
# Each line: stage, text+rodata bytes (tiarmsize "text"), bss. FLASH limit of the chip is 65,528 bytes (0xFFF8).
cd "$(dirname "$0")/.."
LOGDIR=${LOGDIR:-out-size}; mkdir -p "$LOGDIR"   # never writes into the shipped logs/
run() { # name, env...
  local n=$1; shift
  env "$@" FLASHLEN=0x40000 OUT=out-$n bash build.sh > "$LOGDIR"/size-$n.build.txt 2>&1
  local t=$(tail -1 "$LOGDIR"/size-$n.build.txt | awk '{print $1, $3}')
  cp out-$n/pika.map "${MAPDIR:-out-$n}/map-$n.txt" 2>/dev/null   # maps are not tracked
  echo "$n $t" | tee -a "$LOGDIR"/size-ladder.txt
}
: > "$LOGDIR"/size-ladder.txt
run A-full-interface-Os      REGEN=1 PYI_FULL=1 OPT=-Os LIBCMIN=board/empty.c CFX="-DPIKA_SYNTAX_EXCEPTION_ENABLE=1"
run B-full-interface-Oz      OPT=-Oz LIBCMIN=board/empty.c CFX="-DPIKA_SYNTAX_EXCEPTION_ENABLE=1"
run C-trimmed-interface-Oz   REGEN=1 OPT=-Oz LIBCMIN=board/empty.c CFX="-DPIKA_SYNTAX_EXCEPTION_ENABLE=1"
run D-no-exceptions          OPT=-Oz LIBCMIN=board/empty.c CFX="-DPIKA_SYNTAX_EXCEPTION_ENABLE=0"
run E-small-printf-strtod    OPT=-Oz CFX="-DPIKA_SYNTAX_EXCEPTION_ENABLE=0"
