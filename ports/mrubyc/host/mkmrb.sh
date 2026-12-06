#!/bin/bash
# Compile the test programs: mkmrb.sh <out-dir>   (out-dir/mrb/*.mrb)
#   ruby/tests/*.rb        as they are
#   ruby/unsupported/*.rb  wrapped statement by statement (host/wrap.rb): a statement mruby/c cannot run prints "!! L<line> <class>" and the rest goes on
#   ruby/probes/*.rb, ruby/bench/*.rb  as they are
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; R="$HERE/../ruby"; OUT="$1"
MRBC="${MRBC:-$HERE/../scratch/mruby-build/host/bin/mrbc}"
mkdir -p "$OUT/wrapped" "$OUT/mrb"
c() { "$MRBC" --remove-lv -o "$1" "$2" 2>&1 | grep -v "warning" || true; }
for f in "$R"/tests/*.rb "$R"/probes/*.rb "$R"/bench/*.rb; do n=$(basename "$f" .rb); c "$OUT/mrb/$n.mrb" "$f"; done
for f in "$R"/unsupported/*.rb; do n=$(basename "$f" .rb); ruby -W0 "$HERE/wrap.rb" "$f" > "$OUT/wrapped/u_$n.rb"; c "$OUT/mrb/u_$n.mrb" "$OUT/wrapped/u_$n.rb"; done
