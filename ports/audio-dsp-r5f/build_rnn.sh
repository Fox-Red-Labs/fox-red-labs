# sourced by build.sh: RNNoise 0.2 with the small weight file (int8 weights, DISABLE_DEBUG_FLOAT as in the release's config.h)
RN=$U/rnnoise; RI="-DHAVE_CONFIG_H -DRNNOISE_BUILD -I$HERE/src/rnncfg -I$RN/include -I$RN/src -I$HERE/src/rnncfg/shim"
cc1 main $CF $RI "$HERE/src/bench_rnn.c"
for f in celt_lpc denoise kiss_fft nnet nnet_default parse_lpcnet_weights pitch rnn rnnoise_data_little rnnoise_tables; do
  [ -f "$RN/src/$f.c" ] && cc1 rn_$f $CF $RI "$RN/src/$f.c"; done
