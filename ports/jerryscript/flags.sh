# Sourced by host/run_host.sh and board/build.sh. Sets JS (upstream tree), JFLAGS (the -D list), JSRC (engine C files), JINC.
# PROFILE: es.next (default), lean (ports/jerryscript/profiles/lean.profile) or minimal (upstream). HEAP_KB: engine heap, default 160. VM_HALT=0 builds without the Ctrl-C stop hook (JERRY_VM_HALT).
PORT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; REPO="$(cd "$PORT/../.." && pwd)"
JS="$REPO/third-party/jerryscript/upstream"
[ -f "$JS/jerry-core/config.h" ] || { echo "run third-party/jerryscript/fetch.sh first" >&2; exit 2; }
PROFILE="${PROFILE:-es.next}"; HEAP_KB="${HEAP_KB:-160}"
case "$PROFILE" in lean) PF="$PORT/profiles/lean.profile";; *) PF="$JS/jerry-core/profiles/$PROFILE.profile";; esac
JFLAGS=(-DJERRY_NDEBUG -DJERRY_GLOBAL_HEAP_SIZE=$HEAP_KB -DJERRY_MEM_STATS=1 -DJERRY_LOGGING=1 -DJERRY_ERROR_MESSAGES=1 -DJERRY_STACK_LIMIT=${STACK_LIMIT_KB:-20} -DJERRY_VM_HALT=${VM_HALT:-1})
while IFS= read -r l; do case "$l" in ''|'#'*) ;; *) JFLAGS+=("-D$l");; esac; done < "$PF"
JINC=(-I"$JS/jerry-core/include")
for d in "" api debugger ecma/base ecma/builtin-objects ecma/builtin-objects/typedarray ecma/operations jcontext jmem jrt lit parser/js parser/regexp vm; do JINC+=(-I"$JS/jerry-core/$d"); done
JSRC=$(find "$JS/jerry-core" -name '*.c' | sort)
