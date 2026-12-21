#!/bin/bash
# Host check: run the FFT test on this computer, with the CMSIS-DSP C sources from the MSPM0 SDK in place of the prebuilt library,
# and print every row with its error. No board, no probe. It shows what error the board should report: the same C code, the same
# input, the same reference. The cycle counts are fake (a counter); only ok or FAIL and the errors mean anything.
#   portability/fft/host_check.sh
# Needs: clang (Xcode command line tools) and the MSPM0 SDK (found the way frl finds it, or FRL_MSPM0_SDK).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
SDK="$(python3 "$REPO/tools/frl/toolpath.py" mspm0_sdk --path)" || exit 2
D="$SDK/source/third_party/CMSIS/DSP"; S="$D/Source"
O="${FFT_OUT:-$PWD/out/fft}/host"; mkdir -p "$O"
SRC=""; for f in TransformFunctions/arm_cfft_q15 TransformFunctions/arm_cfft_q31 TransformFunctions/arm_cfft_f32 TransformFunctions/arm_cfft_radix2_q15 \
 TransformFunctions/arm_cfft_radix4_q15 TransformFunctions/arm_cfft_radix2_q31 TransformFunctions/arm_cfft_radix4_q31 TransformFunctions/arm_cfft_radix8_f32 \
 TransformFunctions/arm_bitreversal2 TransformFunctions/arm_bitreversal TransformFunctions/arm_rfft_q15 TransformFunctions/arm_rfft_init_q15 \
 TransformFunctions/arm_cfft_init_q15 FilteringFunctions/arm_fir_q15 FilteringFunctions/arm_fir_init_q15 FilteringFunctions/arm_biquad_cascade_df1_q15 \
 FilteringFunctions/arm_biquad_cascade_df1_init_q15 BasicMathFunctions/arm_dot_prod_q15 BasicMathFunctions/arm_shift_q15 CommonTables/arm_common_tables \
 CommonTables/arm_const_structs; do SRC="$SRC $S/$f.c"; done
clang -O1 -DHOST -I"$HERE" -I"$D/Include" -I"$D/PrivateInclude" -Wno-everything $SRC "$HERE/tb_fft.c" "$HERE/tb_host.c" -o "$O/fft_host"
"$O/fft_host" | tee "$O/fft_host.txt"
echo "wrote $O/fft_host.txt"
