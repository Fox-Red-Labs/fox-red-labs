#!/bin/bash
# run.sh <tag> <st-project> <board> <ref-image> : export, import and build headless in a NEW workspace, then compare sizes with the command-line image.
# Usage of a throwaway workspace only: never point it at your own CCS workspace. Starts no debug session.
set -u
TAG="$1"; PROJ="$2"; BOARD="$3"; REF="$4"
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="$(cd "$HERE/../../.." && pwd)"
CCS=/Applications/ti/ccs2101/ccs; CLI=$CCS/ccs-server.app/Contents/MacOS/ccs-server-cli.sh; SZ=$CCS/tools/compiler/ti-cgt-armllvm_5.1.1.LTS/bin/tiarmsize
W=$(mktemp -d "${TMPDIR:-/tmp}/ccsws-$TAG-XXXX"); OUT=$W/export; mkdir -p "$OUT"
python3 "${EXPORTER:-$PORT/ccs_export.py}" "$PROJ" --to "$BOARD" --out "$OUT" > "$HERE/$TAG-export.log" 2>&1 || { echo "export failed"; exit 1; }
SPEC=$(ls "$OUT"/*.projectspec); NAME=$(basename "$SPEC" .projectspec)
"$CLI" -workspace "$W/ws" -application projectImport -ccs.location "$SPEC" > "$HERE/$TAG-import.log" 2>&1; echo "import rc=$?"
"$CLI" -workspace "$W/ws" -application projectBuild -ccs.projects "$NAME" -ccs.buildType full -ccs.listProblems > "$HERE/$TAG-build.log" 2>&1; echo "build rc=$?"
IMG="$W/ws/$NAME/Debug/$NAME.out"
if [ -s "$IMG" ]; then echo "CCS image:"; "$SZ" "$IMG" | tee "$HERE/$TAG-size-ccs.txt"; else echo "NO IMAGE at $IMG (a build that says 0 errors can still leave none)"; fi
echo "command-line image:"; "$SZ" "$REF" | tee "$HERE/$TAG-size-cmdline.txt"
cp "$W/ws/$NAME/Debug/$NAME.map" "$HERE/$TAG-ccs.map" 2>/dev/null
echo "workspace: $W"
