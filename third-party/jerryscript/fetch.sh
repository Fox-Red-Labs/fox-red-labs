#!/bin/bash
# Fetch JerryScript at one pinned commit into upstream/ (git-ignored), unmodified.
# ports/jerryscript/ builds from upstream/ and never edits it.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
COMMIT=b7069350c2e52e7dc721dfb75f067147bd79b39b   # v3.0.0-2-gb7069350, 2025-10-08
if [ ! -d upstream/.git ]; then
  rm -rf upstream
  git clone --quiet https://github.com/jerryscript-project/jerryscript.git upstream
fi
git -C upstream checkout --quiet -f "$COMMIT"
echo "jerryscript at $(git -C upstream rev-parse HEAD)"
