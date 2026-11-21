#!/bin/bash
# Copy the working tree's mspm0 platform over the installed one (after ./pack.sh and a first core install), for quick edit-compile loops.
H="$(cd "$(dirname "$0")" && pwd)"
rsync -a --exclude cores/ti/api "$H/mspm0/" "$HOME/Library/Arduino15/packages/foxredlabs/hardware/mspm0/0.1.0/"
