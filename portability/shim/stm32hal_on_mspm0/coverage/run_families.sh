#!/bin/bash
# Two runs per target (they must agree), then the per-target report. Outputs on the scratch disk.
#   run_families.sh <scratch> <corpus> <jobs> <target>...
# Exits non-zero when any run fails or when the two runs of a target do not report the same numbers.
set -euo pipefail
S="$1"; C="$2"; J="$3"; shift 3
HERE="$(cd "$(dirname "$0")" && pwd)"
BAD=0
for t in "$@"; do
  for r in 1 2; do
    s=$(date +%s)
    rm -f "$S/$t-r$r.json" "$S/$t-r$r.md"   # an old report must not stand in for a failed run
    if ! python3 "$HERE/run_coverage.py" --corpus "$C" --out "$S/$t-r$r" --report "$S/$t-r$r.md" --json "$S/$t-r$r.json" --jobs "$J" --target "$t" --label "$t run $r" --fwd-cache "$S/fwd-cache.json" > "$S/$t-r$r.log" 2>&1; then
      echo "COVERAGE RUN FAILED: $t run $r (see $S/$t-r$r.log)" >&2; tail -5 "$S/$t-r$r.log" >&2; BAD=1; continue
    fi
    [ -s "$S/$t-r$r.json" ] || { echo "COVERAGE RUN FAILED: $t run $r wrote no json" >&2; BAD=1; continue; }
    echo $(( $(date +%s) - s )) > "$S/$t-r$r.wall"
  done
  if [ -s "$S/$t-r1.json" ] && [ -s "$S/$t-r2.json" ]; then
    python3 - "$S/$t-r1.json" "$S/$t-r2.json" "$t" <<'PYEOF' || BAD=1
import json, sys
a, b = (json.load(open(p)) for p in sys.argv[1:3])
ka = sorted((f["file"], f["ok"]) for f in a["files"]); kb = sorted((f["file"], f["ok"]) for f in b["files"])
if ka != kb: print(f"RUNS DISAGREE for {sys.argv[3]}: the two coverage runs differ in {len(set(ka) ^ set(kb))} entries", file=sys.stderr); sys.exit(1)
PYEOF
  fi
done
exit $BAD
