# mojozork (upstream, unchanged)

A small Z-machine interpreter in one C file, from Ryan C. Gordon (icculus). zlib licence (`LICENSE.txt`).

| Field | Value |
|---|---|
| Source | https://github.com/icculus/mojozork (148 stars when fetched) |
| Commit | `ff7e00742a00acec8e175ddefb97520fb270df2d`, 2026-09-14 (the head of the default branch on 2026-12-04) |
| Fetched | 2026-12-04, `git clone --depth 1`, `.git` removed |
| Copied | `mojozork.c` as shipped; `LICENSE.txt`; upstream's `README.md` as `UPSTREAM-README.md` |
| SHA-256 of `mojozork.c` | `fdaff7424d3e35c12711ab87dfe6ed6a1b6f7c00e2d69790d0c737d3dc0db2a1` |
| Not copied | the SDL, libretro and multiplayer front ends, the story file `zork1.dat`, upstream's disassembly and transcripts, `CLAUDE.md`, `AGENTS.md`, `CMakeLists.txt` |

## Changes to upstream

None to this copy. The board build in `ports/zork/` applies `ports/zork/board/mojozork-board.patch` to a copy at build time (about 90 lines added, 31 changed; the list is in `ports/zork/README.md`). The Mac reference run that the board is compared with is built from this file as it is.

Upstream's contribution policy (`CLAUDE.md` in its repository) forbids generative AI in any code or text sent to it; the port is not written for upstream.
