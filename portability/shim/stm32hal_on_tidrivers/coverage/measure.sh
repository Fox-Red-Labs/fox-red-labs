#!/bin/bash
# Run the ST corpus harness against the TI Drivers backend (compile and link only).
#   measure.sh <harness folder> <corpus folder> <scratch> <jobs> <target>...
# <harness folder> is the coverage/ folder of the MSPM0 layer that holds run_coverage.py, targets.json and families.py (branch st-cov-families-1208: git archive it into a scratch folder until it is merged).
# The harness finds the layer folders relative to itself, so this builds a small root in <scratch>/root: the MSPM0 layer from this repository, the harness copied in
# with targets-tidrivers.json merged into its targets.json and a three-line patch (harness.patch), and this layer linked in. Nothing in the harness folder changes.
# Targets: cc2755p10-ti (names from the MSPM0 layer, bodies from this backend), cc2340r5-ti (the same, build only: no board here).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../../.." && pwd)"
H="$1"; C="$2"; S="$3"; J="$4"; shift 4
R="$S/root"; rm -rf "$R"; mkdir -p "$R/portability/shim" "$S/gen"
rsync -a --exclude out --exclude logs --exclude coverage "${MSPM0:-$REPO/portability/shim/stm32hal_on_mspm0}/" "$R/portability/shim/stm32hal_on_mspm0/"
rsync -a "$H/" "$R/portability/shim/stm32hal_on_mspm0/coverage/"
ln -s "$REPO/tools" "$R/tools"; ln -s "$REPO/portability/shim/stm32hal_on_tidrivers" "$R/portability/shim/stm32hal_on_tidrivers"
CV="$R/portability/shim/stm32hal_on_mspm0/coverage"
python3 - "$CV" "$HERE/targets-tidrivers.json" <<'PY'
import json, sys
p = sys.argv[1] + "/targets.json"; t = json.load(open(p)); t["targets"].update(json.load(open(sys.argv[2]))["targets"]); json.dump(t, open(p, "w"), indent=1)
PY
patch -d "$CV" -p0 < "$HERE/harness.patch"
SC="$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)/sysconfig_cli.sh"; SDK="$(python3 "$REPO/tools/frl/toolpath.py" f3_sdk --path)"
for t in "$@"; do
  board="${t%-ti}"; gen="$S/gen-$board"; mkdir -p "$gen"
  # the SysConfig output the layer's header includes (ti_drivers_config.h, FreeRTOSConfig.h) and the instance table made from it
  "$SC" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$gen" "$HERE/../boards/$board/st.syscfg" > "$gen/sysconfig.log" 2>&1
  python3 "$HERE/../gen_instances.py" "$gen/ti_drivers_config.h" > "$gen/st_tidrivers_map.h"
  export FRL_TIDRIVERS_GEN="$gen"
  for r in 1 2; do
    s=$(date +%s)
    python3 "$CV/run_coverage.py" --corpus "$C" --out "$S/$t-r$r" --report "$S/$t-r$r.md" --json "$S/$t-r$r.json" --jobs "$J" --target "$t" --label "$t run $r" --fwd-cache "$S/fwd-cache-$board.json" > "$S/$t-r$r.log" 2>&1
    echo $(( $(date +%s) - s )) > "$S/$t-r$r.wall"
  done
  python3 "$CV/families.py" report --target "$t" --json "$S/$t-r1.json" --wall "$(cat "$S/$t-r1.wall")" --jobs "$J" --out "$S/families" --date 2026-12-08
  python3 - "$S/$t-r1.json" "$S/$t-r2.json" <<'PY'
import json, sys
a, b = [json.load(open(p))["files"] for p in sys.argv[1:3]]
ka = {f["file"]: f["ok"] for f in a}; kb = {f["file"]: f["ok"] for f in b}
print("two runs agree file for file:", ka == kb, "(%d and %d of %d files link)" % (sum(ka.values()), sum(kb.values()), len(ka)))
PY
done
