#!/bin/bash
# Rebuild the sample configurations from the SDK examples, then run the checker's tests.
# Host only: nothing is flashed and no probe is opened.
set -e
cd "$(dirname "$0")"
bash host/make_samples.sh out/samples
bash host/run_checks.sh
