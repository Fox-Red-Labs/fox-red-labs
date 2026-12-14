# Shared steps for the runner scripts in examples/ (source it after set -euo pipefail; the caller sets HERE to the layer folder).
# A failed build or flash ends the run with exit status 2 (a failed check is 1, for the callers that tell them apart), and a run flashes only an image that its own build stamped (image_proof.py).
#   build_or_die <build.sh args...>   run build.sh (BOARD and OUT from the caller), print its size line, stop when it fails, stamp the image
#   after_flash <log>   the lines of a capture that follow the cut run.sh writes (the "# flash tool programming" marker, else "# flash tool returned"), which is the image under test; nothing when there is no marker.
#                       The capture opens before the flash, so the lines above the marker belong to the image that was on the board before (often this same test).
#   done_ok <log> <label> <pattern>   true when the first "<label>" line after the marker holds <pattern> (a plain string) as whole space-separated words, so pass=8 does not match pass=18 (a result grep that a previous image's line cannot satisfy)
#   run_or_die <probe> <image.out> <log> <seconds>   flash under the probe lock and capture the console; stop when the build stamp, the flash or the verify fails
build_or_die() {
  local t0 rc=0 out; t0=$(date +%s); out="$("$HERE/build.sh" "$@" 2>&1 < /dev/null)" || rc=$?
  if [ "$rc" -eq 0 ]; then printf '%s\n' "$out" | tail -1; else printf '%s\n' "$out" | tail -8 >&2; echo "BUILD FAILED: $1" >&2; exit 2; fi
  python3 "$HERE/image_proof.py" stamp "${OUT:-$HERE/out}/$1/$1.out" --since "$t0" || exit 2
}
run_or_die() {
  local probe="$1" img="$2" log="$3" secs="$4"
  python3 "$HERE/../../../tools/frl/lock.py" exec --serial "$probe" -- "$HERE/run.sh" "$img" "$log" "$secs" > /dev/null || { echo "RUN FAILED: $(basename "$img") (see $log.flash)" >&2; exit 2; }
}
after_flash() {   # same cut as examples/logcut.py: after the last "# flash tool programming" that follows the last "# flash tool started", else after the last "returned" marker
  [ -f "$1" ] && LC_ALL=C awk '{L[NR]=$0} /^# flash tool started/{s=NR; p=0} /^# flash tool programming/{if(s&&NR>s)p=NR} /^# flash tool returned/{r=NR} END{c=p?p:r; for(i=c+1;c&&i<=NR;i++) if(L[i] !~ /^# flash tool /) print L[i]}' "$1"
}
done_ok() {   # <log> <label> <pattern>; a here-string, not a pipe, so a pipefail caller never sees grep -m1 close the pipe early
  local seg line; seg="$(after_flash "$1")" || return 1
  line="$(grep -a -m1 -- "$2" <<< "$seg")" || return 1
  line="${line//$'\r'/}"; line="${line//$'\t'/ }"
  [[ " $line " == *" $3 "* ]]   # whole space-separated words: pass=8 does not match pass=18, skip=1 does not match skip=12 (a plain string, not a regex)
}
