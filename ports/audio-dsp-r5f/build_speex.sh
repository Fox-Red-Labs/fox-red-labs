# sourced by build.sh: SpeexDSP 1.2.1 (resampler + echo canceller), float or fixed
S=$U/speexdsp; X=""; [ "$VARIANT" = fixed ] && X="-DSPX_FIXED"
SI="-I$HERE/src/speexcfg -I$HERE/src/speexcfg/speex -I$S/include/speex -I$S/include -I$S/libspeexdsp -DHAVE_CONFIG_H -include $S/include/speex/speexdsp_types.h -DOUTSIDE_SPEEX -DRANDOM_PREFIX=frl"
cc1 main $CF $SI $X "$HERE/src/bench_speex.c"
SRC="mdf fftwrap resample"; [ "$VARIANT" = fixed ] && SRC="$SRC kiss_fft kiss_fftr" || SRC="$SRC smallft"
for f in $SRC; do cc1 spx_$f $CF $SI $X "$S/libspeexdsp/$f.c"; done
