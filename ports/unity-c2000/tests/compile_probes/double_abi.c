/* Compile only. The array size is negative, so the compile fails, when the double is not the size named by -DWANT_DOUBLE_CHARS.
 * cl2000 --abi=eabi: sizeof(double) is 4 chars (64 bits). cl2000 --abi=coffabi: 2 chars (32 bits). host/compile_probes.sh runs both. */
typedef char check_double_size[(sizeof(double) == WANT_DOUBLE_CHARS) ? 1 : -1];
