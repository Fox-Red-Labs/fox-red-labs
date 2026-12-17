#!/bin/sh
# Host tests for the scope library and reader. Needs a C compiler and python3. Prints PASS lines. Usage: sh run_tests.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
T="${TMPDIR:-/tmp}/scope-test-$$"; mkdir -p "$T"
cc -Wall -Wextra -Werror -O1 -I"$HERE/../scope" "$HERE/test_scope.c" "$HERE/../scope/scope.c" -o "$T/test_scope"
"$T/test_scope"
python3 "$HERE/test_scope.py" "$T/test_scope" 2>&1 | tail -3
rm -rf "$T"
