#!/bin/bash
# One-off: split each wide test program (ruby/wide) into the statements this build of mruby/c runs (ruby/tests) and the ones it does not
# (ruby/unsupported, with the failing class). Needs the Mac reference (build.sh mac). Regenerates logs/unsupported.tsv.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; R="$HERE/../ruby"; REF="$1"; OUT="${2:-$HERE/../scratch/split}"; MRBC="${MRBC:-$HERE/../scratch/mruby-build/host/bin/mrbc}"
mkdir -p "$OUT"; : > "$HERE/../logs/unsupported.tsv"
for f in "$R"/wide/*.rb; do n=$(basename "$f" .rb)
  rm -f "$R/tests/$n.rb" "$R/unsupported/$n.rb"
  ruby -W0 "$HERE/wrap.rb" "$f" > "$OUT/$n.wrapped.rb"; "$MRBC" -o "$OUT/$n.mrb" "$OUT/$n.wrapped.rb" 2>/dev/null
  "$REF" "$OUT/$n.mrb" > "$OUT/$n.out" 2>&1 || true
  fails=$(grep -o '^!! L[0-9]*' "$OUT/$n.out" | sed 's/!! L//' | paste -sd, -)
  if [ -z "$fails" ]; then cp "$f" "$R/tests/$n.rb"; continue; fi
  ruby -W0 "$HERE/wrap.rb" --drop="$fails" "$f" > "$R/tests/$n.rb"
  ruby -W0 "$HERE/wrap.rb" --only="$fails" "$f" > "$R/unsupported/$n.rb"
  grep '^!! L' "$OUT/$n.out" | while read -r _ l cls; do echo -e "$n\t${l#L}\t$cls" >> "$HERE/../logs/unsupported.tsv"; done
done
