#!/bin/bash
# Build TI's ec_ecdsa_p256_sign example (variant sign) or the lab's ECDH program on the same scaffolding (variant ecdh), each with the
# PKA block left on (on) or powered off after SysConfig init (off). One DWT cycle count around the one crypto call; results in RAM `xr`.
#   build.sh sign|ecdh on|off [out dir]      output <dir>/<variant>-<pka>/ticlang/ec_ecdsa_p256_sign.out ; BUILD ONLY, no probe
set -e
V=$1; K=$2; R="${3:-$PWD/out}"; O="$R/$V-$K"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"
SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh
OFF='DL_Common_updateReg(&PKA->GPRCM.PWREN, (PKA_PWREN_KEY_UNLOCK_W | PKA_PWREN_ENABLE_DISABLE), (PKA_PWREN_KEY_MASK | PKA_PWREN_ENABLE_MASK));'
[ "$K" = on ] && OFF=''
rm -rf "$O"; mkdir -p "$R"; cp -R "$SDK/examples/nortos/LP_MSPM33C321A/crypto/ec_ecdsa_p256_sign" "$O"
if [ "$V" = ecdh ]; then
  cp "$REPO/mspm33c321a/bench/crypto/ecdh_p256.c" "$O/ec_ecdsa_p256_sign.c"
  python3 - "$O/ec_ecdsa_p256_sign.c" "$OFF" <<'P'
import sys; p=sys.argv[1]; s=open(p).read()
s=s.replace('SYSCFG_DL_init();','SYSCFG_DL_init();\n\t'+sys.argv[2],1); open(p,'w').write(s)
P
  sed -i '' -e 's/--stack_size=256/--stack_size=8192/' -e 's/--heap_size=128/--heap_size=2048/' "$O/ticlang/makefile"
  sed -i '' -e 's/--stack_size=4096/--stack_size=8192/' "$O/ticlang/"*.cmd 2>/dev/null || true
else
  python3 - "$O/ec_ecdsa_p256_sign.c" "$OFF" <<'P'
import sys
p=sys.argv[1]; s=open(p).read()
s=s.replace('int main(void)','volatile struct { uint32_t magic, cycles, pass, status, cpu_hz; } xr;\nint main(void)',1)
s=s.replace('SYSCFG_DL_init();','SYSCFG_DL_init();\n    '+sys.argv[2]+'''
    xr.magic = 0x5EC00010u;   /* started */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t t0 = DWT->CYCCNT;''',1)
i=s.index('if (stat')
s=s[:i]+'xr.cycles = DWT->CYCCNT - t0; xr.status = (uint32_t) stat; xr.cpu_hz = CPUCLK_FREQ; xr.magic = 0x5EC00011u; xr.pass = (stat == CRYPTO_EC_STAT_ECDSA_SIGN_OK);\n    '+s[i:]
open(p,'w').write(s)
P
fi
make -C "$O/ticlang" MSPM33_SDK_INSTALL_DIR="$SDK" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CC" GCC_ARMCOMPILER= > "$O/build.log" 2>&1 && echo "$V-$K built" || { echo "$V-$K FAILED"; grep -E "error" "$O/build.log" | head -5; exit 1; }
