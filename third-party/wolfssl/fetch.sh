#!/bin/bash
# Fetch wolfSSL at one pinned commit into upstream/ (git-ignored), unmodified.
# ports/wolfssl-mspm33/build.sh builds from upstream/ and never edits it.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
TAG=v5.9.4-stable
COMMIT=3c5eead44904df64e6a5a1f4ebdce377d35a849a
if [ ! -d upstream/.git ]; then
  rm -rf upstream
  git clone --quiet --depth 1 --branch "$TAG" https://github.com/wolfSSL/wolfssl.git upstream
fi
git -C upstream checkout --quiet -f "$COMMIT"
echo "wolfssl at $(git -C upstream rev-parse HEAD)"
