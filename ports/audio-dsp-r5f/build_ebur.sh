# sourced by build.sh: libebur128 1.2.6 loudness meter (EBUR_TRACE=1 builds a debug copy that reports the line of a failing check)
E=$U/libebur128/ebur128; SRCE=$E/ebur128.c; T=""
if [ "${EBUR_TRACE:-0}" = 1 ]; then SRCE=$B/ebur128_trace.c; python3 -c "import sys; t=open(sys.argv[1]).read().replace('if ((condition)) {','if ((condition)) { ebur_trace(__LINE__);',1); open(sys.argv[2],'w').write('extern void ebur_trace(int);\n'+t)" $E/ebur128.c $SRCE; T="-DEBUR_TRACE_ON"; fi
cc1 main $CF -I$E -DOS_NORTOS ${EXTRA:-} $T "$HERE/src/bench_ebur.c"
cc1 ebur128 $CF -I$E/queue -I$E $T "$SRCE"
