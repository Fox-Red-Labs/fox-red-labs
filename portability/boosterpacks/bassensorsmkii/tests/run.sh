#!/bin/bash
# Host tests, no hardware: ./run.sh
#   host_test.c            the conversions of every sensor against a byte-register fake bus
#   opt3001_replay_test.c  the OPT3001 driver against a model of the part (16-bit registers, conversion time, supply pin, bus faults),
#                          with its numbers taken from the part contract parts/opt3001.json
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${TMPDIR:-/tmp}/bs_host_test"
cc -Wall -I"$H/../include" "$H/host_test.c" "$H"/../src/*.c -o "$O" && "$O"
python3 "$H/gen_contract.py" "$H/../parts/opt3001.json" "$O-gen"
cc -Wall -I"$H/../include" -I"$O-gen" "$H/opt3001_replay_test.c" "$H"/../src/*.c -o "$O-opt3001" && "$O-opt3001"
