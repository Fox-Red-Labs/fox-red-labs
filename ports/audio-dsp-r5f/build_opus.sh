# sourced by build.sh: Opus 1.5.2 decoder (all library files are compiled, the linker drops what the decoder does not use)
O=$U/opus; . "$HERE/opus_sources.sh"
if [ "$VARIANT" = fixed ]; then K="-DOPUS_PORT_FIXED -I$O/silk/fixed"; else K="-DOPUS_PORT_FLOAT -I$O/silk/float"; fi
OI="-I$HERE/src/opuscfg -I$O/include -I$O/celt -I$O/silk -I$O/src -DHAVE_CONFIG_H -include $HERE/src/opuscfg/config.h $K"
cc1 main $CF $OI "$HERE/src/bench_opus.c"
n=0
for f in $(srcs "$VARIANT"); do
  r=$(echo "${f#$O/}" | tr '/.' '__'); OBJS="$OBJS o/op_$r.obj"
  ( "$CG/bin/tiarmclang" -c $DEF $INC $CF $OI "$f" -o "o/op_$r.obj" >> "build.log.$r" 2>&1 || echo "FAILED $r" >> build.fail ) &
  n=$((n+1)); [ $((n % 8)) = 0 ] && wait
done; wait
cat build.log.* >> build.log 2>/dev/null; rm -f build.log.*
[ -f build.fail ] && { ok=0; cat build.fail >> build.log; }
