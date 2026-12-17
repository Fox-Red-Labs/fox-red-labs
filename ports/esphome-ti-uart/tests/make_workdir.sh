#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Builds a work folder that has the platform from ports/esphome-ti with this folder's files laid over it and its three patches
# applied, plus the example YAMLs. Nothing under ports/esphome-ti is changed. Usage: tests/make_workdir.sh <new folder>
# Then, in that folder: <venv>/bin/esphome config frl-uart-debug.yaml, and <venv>/bin/esphome compile frl-uart-debug.yaml.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"
BASE="$(cd "$HERE/../esphome-ti" && pwd)"
RADAR="$(cd "$HERE/../esphome-radar-ti" && pwd)"
DEST="${1:?usage: make_workdir.sh <new folder>}"
[ -e "$DEST" ] && { echo "$DEST exists; give a new folder" >&2; exit 1; }
mkdir -p "$DEST"
cp -R "$BASE/components" "$DEST/components"
cp "$BASE/frl-cc27xx.yaml" "$BASE/frl-cc23xx.yaml" "$DEST/"
find "$DEST" -name __pycache__ -type d -prune -exec rm -rf {} +
cp -R "$HERE/components/cc27xx/." "$DEST/components/cc27xx/"
for p in "$HERE"/patches/*.diff; do (cd "$DEST" && patch -p1 < "$p"); done
cp "$HERE"/frl-uart-*.yaml "$DEST/"
sed 's|\.\./esphome-radar-ti/components|radar-components|' "$HERE/frl-radar-cc27xx.yaml" > "$DEST/frl-radar-cc27xx.yaml"
ln -s "$RADAR/components" "$DEST/radar-components"
echo "work folder ready: $DEST"
