#!/bin/bash
# How the two build trees were made (2026-12-13). Run from an existing blobless Zephyr clone; WS is an empty folder.
#   trees.sh <zephyr clone> <WS>
# z91500  = pull request 91500 at head db62e0920 (rebased on main by its author 2026-12-11).
# z127578 = main 1f784729c, then the six commits of 91500, then the first four of the five MSPM33 commits of 127578
#           (7eb4625b1 175f2a86e b978603b4 ceee7961f); the fifth (AM13 devicetree, 934a3d635) conflicts and is not needed.
#           127578's own head is based on main of 2026-11-30 and has no console for the MSPM33 board, so it was not used as is.
#           The four M33 commits were written against an older 91500 and need m33-rename-fix.patch to compile.
# Modules: hal_ti at the revision west.yml names (5e2cb42), cmsis_6 and picolibc from an earlier workspace (see build.sh).
set -euo pipefail
Z="$1"; WS="$2"; mkdir -p "$WS/modules"
git -C "$Z" fetch origin pull/91500/head:pr91500 pull/127578/head:pr127578 main
git -C "$Z" worktree add --detach "$WS/z91500" pr91500
git -C "$Z" worktree add --detach "$WS/z127578" origin/main
git -C "$WS/z127578" cherry-pick 853a7d126 a7f7e0908 340f1df3e 0ea75b391 2a8f93fc3 db62e0920
git -C "$WS/z127578" cherry-pick 7eb4625b1 175f2a86e b978603b4 ceee7961f
git -C "$WS/z127578" apply "$(dirname "$0")/m33-rename-fix.patch"
