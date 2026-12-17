#!/bin/bash
# Build one TFLM example image for the LP-AM13E230, or the Mac reference of the same program. BUILD ONLY: never touches a probe or a board.
#   ports/tflm-examples/build.sh <runner|person|utest-hello|utest-speech|utest-person|host-runner|host-person> <ref|cmsis>
#     runner       the command-protocol image: hello_world (float and int8), micro_speech preprocessor and keyword model
#     person       the same protocol with the person-detection model (arena 112 kB across the data RAM and SRAM3)
#     utest-*      the example's own test program (hello_world_test.cc, micro_speech_test.cc, person_detection_test.cc), unedited;
#                  its main() is renamed with -Dmain=upstream_main and the board calls it each time the host sends 'g'
#     host-*       the runner or person app built for the Mac with the reference kernels (second argument ignored): $OUT/host-<app>
# Sources: third-party/tflite-micro (library), third-party/tflite-micro-examples (examples, signal library, three more kernels),
# third-party/cmsis-nn (CMSIS-NN kernels). Needs the AM13E2x SDK, TI Arm Clang and SysConfig (tools/frl/toolpath.py finds them;
# FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override). Env: OUT (default ./out), OPT (default -Os), JOBS (default 4).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
APP="$1"; KS="${2:-ref}"
OPT="${OPT:--Os}"; JOBS="${JOBS:-4}"; OUT="${OUT:-$PWD/out}"
T="$REPO/third-party/tflite-micro"; X="$REPO/third-party/tflite-micro-examples"; N="$REPO/third-party/cmsis-nn"
K="$T/tensorflow/lite/micro/kernels"; XM="$X/tensorflow/lite/micro"
LOGVAR=strip; case $APP in utest-*) LOGVAR=log;; esac
HOSTAPP=0; case $APP in host-*) HOSTAPP=1; KS=ref;; esac
mkdir -p "$OUT"; GEN="$OUT/genfiles"
# 0. model, audio and image arrays, made by upstream's own generator from the files in third-party
MODELS="tensorflow/lite/micro/examples/hello_world/models/hello_world_float.tflite tensorflow/lite/micro/examples/hello_world/models/hello_world_int8.tflite tensorflow/lite/micro/examples/micro_speech/models/audio_preprocessor_int8.tflite tensorflow/lite/micro/examples/micro_speech/models/micro_speech_quantized.tflite tensorflow/lite/micro/models/person_detect.tflite"
AUDIO="no_1000ms yes_1000ms silence_1000ms noise_1000ms no_30ms yes_30ms"
IMGS="person no_person"
GENSRC=""
for m in $MODELS; do GENSRC="$GENSRC $GEN/${m%.tflite}_model_data.cc"; done
for a in $AUDIO; do GENSRC="$GENSRC $GEN/tensorflow/lite/micro/examples/micro_speech/testdata/${a}_audio_data.cc"; done
for i in $IMGS; do GENSRC="$GENSRC $GEN/tensorflow/lite/micro/examples/person_detection/testdata/${i}_image_data.cc"; done
if [ ! -f "$OUT/.gen-done" ]; then
  ( cd "$X" && python3 -I tensorflow/lite/micro/tools/generate_cc_arrays.py "$GEN" $MODELS \
      $(for a in $AUDIO; do echo tensorflow/lite/micro/examples/micro_speech/testdata/$a.wav; done) \
      $(for i in $IMGS; do echo tensorflow/lite/micro/examples/person_detection/testdata/$i.bmp; done) ) > "$OUT/gen.log" 2>&1 || { echo "array generation failed"; tail -5 "$OUT/gen.log"; exit 1; }
  touch "$OUT/.gen-done"
fi
# 1. library sources
CORE="arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_utils.cc system_setup.cc"
SRC=""; for f in $CORE; do SRC="$SRC $T/tensorflow/lite/micro/$f"; done
SRC="$SRC $XM/recording_micro_allocator.cc $XM/micro_profiler.cc $XM/arena_allocator/recording_single_arena_buffer_allocator.cc"
[ $HOSTAPP = 1 ] && SRC="$SRC $T/tensorflow/lite/micro/micro_time.cc"
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc strided_slice.cc strided_slice_common.cc concatenation.cc mul.cc mul_common.cc; do SRC="$SRC $K/$f"; done
for f in cast div maximum_minimum; do SRC="$SRC $XM/kernels/$f.cc"; done
SRC="$SRC $(ls $X/signal/src/*.cc $X/signal/src/kiss_fft_wrappers/*.cc $X/signal/micro/kernels/*.cc | tr '\n' ' ') $T/third_party/kissfft/kiss_fft.c"
INC="-I$T -I$X -I$GEN -I$T/third_party/flatbuffers/include -I$T/third_party/kissfft"
DEF="-DTF_LITE_STATIC_MEMORY -DNDEBUG"; [ $LOGVAR = strip ] && DEF="$DEF -DTF_LITE_STRIP_ERROR_STRINGS"
APPINC="$INC"
NNSRC=""
if [ "$KS" = cmsis ]; then
  for f in add conv depthwise_conv fully_connected pooling softmax; do SRC="$SRC $N/tensorflow/lite/micro/kernels/cmsis_nn/$f.cc"; done
  NNSRC=$(find "$N/third_party/cmsis_nn/Source" -name '*.c' | sort)
  INC="$INC -I$N/third_party/cmsis_nn -I$N/third_party/cmsis_nn/Include -I$N/third_party/cmsis/CMSIS/Core/Include"
  DEF="$DEF -DCMSIS_NN -DARM_NN_ENABLE_F16=0 -DARM_NN_ENABLE_F32=0"
else
  for f in add conv depthwise_conv fully_connected pooling softmax; do SRC="$SRC $K/$f.cc"; done
fi
case $APP in
  runner|host-runner) APPDEF="-DAPP_EXAMPLES";;
  person|host-person) APPDEF="-DAPP_PERSON";;
  utest-hello|utest-speech|utest-person) APPDEF="-DUTEST -DLOG_TO_UART";;
  *) echo "app?"; exit 1;;
esac
# one parallel compile step: reads command lines from a file
cat > "$OUT/runcmds.py" <<'PY'
import sys, subprocess, concurrent.futures as cf
cmds = [l for l in open(sys.argv[1]).read().splitlines() if l.strip()]
def run(c):
    r = subprocess.run(c, shell=True, capture_output=True, text=True); return r.stdout + r.stderr
with cf.ThreadPoolExecutor(int(sys.argv[2])) as ex:
    for out in ex.map(run, cmds): sys.stdout.write(out)
PY
if [ $HOSTAPP = 1 ]; then
  HARCH="$(uname -m)"; HCXX="c++ -arch $HARCH -O1 -std=c++17 -w $INC $DEF $APPDEF -DHOST"
  VAR="$APP"; OBJ="$OUT/obj-host-$LOGVAR"; mkdir -p "$OBJ"; : > "$OUT/$VAR.cmds"; ALLO=""
  for s in $SRC $GENSRC; do
    o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; ALLO="$ALLO $o"; [ "$o" -nt "$s" ] && continue
    [ "${s##*.}" = c ] && echo "cc -arch $HARCH -O1 -w $INC $DEF -c $s -o $o" >> "$OUT/$VAR.cmds" || echo "$HCXX -c $s -o $o" >> "$OUT/$VAR.cmds"
  done
  for s in "$HERE/board/app.cc" "$HERE/board/host_io.cc"; do o="$OUT/$APP-$(basename $s).o"; ALLO="$ALLO $o"; echo "$HCXX -c $s -o $o" >> "$OUT/$VAR.cmds"; done
  python3 -I "$OUT/runcmds.py" "$OUT/$VAR.cmds" "$JOBS" > "$OUT/$VAR.log" 2>&1
  c++ -arch $HARCH $ALLO -o "$OUT/$VAR" >> "$OUT/$VAR.log" 2>&1 || { echo "HOST LINK FAILED"; grep -E "error|undefined" "$OUT/$VAR.log" | head; exit 1; }
  grep -E " error" "$OUT/$VAR.log" | head -5; echo "built $OUT/$VAR"; exit 0
fi
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
G="$OUT/gen"; OBJ="$OUT/obj-$KS-$LOGVAR"; IMG="$OUT/$APP-$KS"; BLOG="$OUT/build-$KS-$LOGVAR.log"
mkdir -p "$G" "$OBJ" "$IMG"
if [ ! -f "$G/ti_sdk_dl_config.h" ]; then
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors --output "$G" "$HERE/board/tflm.syscfg" > "$OUT/sysconfig.log" 2>&1 \
  || { echo "SysConfig failed"; tail -5 "$OUT/sysconfig.log"; exit 1; }
fi
SDKINC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
CXX="$CC/bin/tiarmclang $ARCH $OPT -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -w $INC $DEF"
CCC="$CC/bin/tiarmclang $ARCH $OPT -std=gnu11 -ffunction-sections -fdata-sections -w $INC $DEF"
cmds="$OUT/cmds-$KS-$LOGVAR.txt"; : > "$cmds"; : > "$BLOG"
for s in $SRC $NNSRC; do
  o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] && continue
  [ "${s##*.}" = c ] && echo "$CCC -c $s -o $o" >> "$cmds" || echo "$CXX -c $s -o $o" >> "$cmds"
done
if [ -s "$cmds" ]; then python3 -I "$OUT/runcmds.py" "$cmds" "$JOBS" >> "$BLOG" 2>&1; fi
# 2. app, generated arrays, board support, SysConfig output
find "${IMG:?}" -maxdepth 1 -name '*.o' -delete
APPF="$ARCH $OPT -w -ffunction-sections -fdata-sections $APPDEF $( [ "$KS" = cmsis ] && echo -DCMSIS_NN ) $( [ $APP = person ] && echo -DSRAM3_SBUS )"
APPXX="$CC/bin/tiarmclang $APPF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics $APPINC $DEF $SDKINC"
objs=""
add() { # add <source> [extra flags]
  local o="$IMG/$(echo "${1#$REPO/}" | tr '/' '_').o"; objs="$objs $o"
  $APPXX ${2:-} -c "$1" -o "$o" >> "$BLOG" 2>&1 || { echo "compile failed: $1"; tail -20 "$BLOG"; exit 1; }
}
add "$HERE/board/uart_io.cc"
case $APP in
  runner|person) add "$HERE/board/app.cc";;
  utest-hello)   add "$X/tensorflow/lite/micro/examples/hello_world/hello_world_test.cc" "-Dmain=upstream_main";;
  utest-speech)  add "$X/tensorflow/lite/micro/examples/micro_speech/micro_speech_test.cc" "-Dmain=upstream_main";;
  utest-person)  add "$X/tensorflow/lite/micro/examples/person_detection/person_detection_test.cc" "-Dmain=upstream_main";;
esac
for s in $GENSRC; do
  b="${s#$GEN/}"
  case $APP in
    runner)        case $b in *hello_world*|*micro_speech/models*) ;; *) continue;; esac;;
    person)        case $b in *person_detect_model*) ;; *) continue;; esac;;
    utest-hello)   case $b in *hello_world*) ;; *) continue;; esac;;
    utest-speech)  case $b in *micro_speech*) ;; *) continue;; esac;;
    utest-person)  case $b in *person_detect_model*|*person_detection*) ;; *) continue;; esac;;
  esac
  add "$s"
done
for f in "$G"/*.c; do o="$IMG/$(basename "${f%.c}").o"; objs="$objs $o"; $CC/bin/tiarmclang $APPF -std=gnu11 $SDKINC -c "$f" -o "$o" >> "$BLOG" 2>&1 || { echo "syscfg c failed"; tail -10 "$BLOG"; exit 1; }; done
if grep -E "error" "$BLOG" | head -5 | grep -q .; then echo "LIBRARY BUILD ERRORS"; grep -E "error" "$BLOG" | head -10; exit 1; fi
# 3. link: the SDK's linker file with the two flash banks as one 512 kB region and the arena in its own section
sed -E "s/^--stack_size=.*/--stack_size=${STACK:-4096}/; s/^--heap_size=.*/--heap_size=${HEAP:-512}/; s#^( *FLASH_BANK0 *: ORIGIN = 0x00000000 , LENGTH = )0x40000#\\10x80000#; /^ *FLASH_BANK1 *:/d; s#FLASH_BANK0 \\| FLASH_BANK1#FLASH_BANK0#; s#^( *\\.rodata +: > FLASH_BANK0.*)#\\1\n    .tflm_arena   : type = NOLOAD, > RAM_S#" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > "$IMG/linker.cmd"
if [ $APP = person ]; then sed -i '' -E 's#^( *RAM_S +: ORIGIN = 0x20000000 , LENGTH = )0x18000#\10x4000\n    RAM_A           : ORIGIN = 0x20004000 , LENGTH = 0x1C000#; s#(\.tflm_arena +: type = NOLOAD, > )RAM_S#\1RAM_A#' "$IMG/linker.cmd"; fi
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
"$CC/bin/tiarmclang" $ARCH $objs "$OBJ"/*.o $LIBS "$IMG/linker.cmd" -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
  -Wl,--unused_section_elimination=on -Wl,-m,"$IMG/$APP-$KS.map" "-L$CC/lib" -llibc.a -llibc++.a -llibc++abi.a -o "$IMG/$APP-$KS.out" > "$IMG/link.log" 2>&1 \
  || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" "$IMG/link.log" | head -20; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' "$IMG/$APP-$KS.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
F0=$(grep -E '^ +FLASH_BANK0 ' "$IMG/$APP-$KS.map" | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' "$IMG/$APP-$KS.map" | awk '{print $4}')
echo "$APP $KS opt=$OPT flash_used=$((16#$F0)) ram_s_used=$((16#$RS))" | tee "$IMG/size.txt"
