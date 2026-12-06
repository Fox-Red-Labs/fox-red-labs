# Zork I story file (Infocom, MIT licence)

The compiled Zork I story file (Z-machine version 3) from the Infocom source collection that Microsoft released under the MIT licence.

| Field | Value |
|---|---|
| Source | https://github.com/historicalsource/zork1 (2,972 stars when fetched), file `COMPILED/zork1.z3` |
| Commit | `97b7b3d68c075dd9af7da499c3e9690ada3471fd`, 2025-11-21 (the head of the default branch on 2026-12-04) |
| Licence | `LICENSE`: MIT, "Copyright (c) 2025 Microsoft", at the top of the repository, no exclusion for any folder or file type |
| Fetched | 2026-12-04, `git clone --depth 1`, `.git` removed |
| Copied | `COMPILED/zork1.z3` (86,838 bytes) as `zork1.z3`; `LICENSE`; upstream's `README.md` as `UPSTREAM-README.md` |
| SHA-256 of `zork1.z3` | `37084966477dff679282de42974b2077156b1bd68fad92a65d4ea94d8eb64d79` |
| Not copied | the ZIL source (`*.zil`), `zork1.zip` and the other files of the collection |
| Header | release 119, serial 880429, static-memory address 0x2C12 (11,282 bytes of dynamic memory) |

## Is the compiled file covered by the licence?

The repository's `LICENSE` is the MIT licence and sits at its root with no carve-out. Its README describes the repository as "a directory of source code for the Infocom game Zork I, including a variety of files both used and discarded in the production of the game"; it does not name `COMPILED/` or the `.z3` file one way or the other. The file is part of the repository that the licence is attached to, so it is treated as covered. This is a reading of a licence text, not legal advice; the build script can fetch the file at build time instead (`STORY=<path>` takes any version 3 story file).

The story file differs from the `zork1.dat` that mojozork's repository ships (release 76, serial 840726). Either plays through the same walkthrough; the port uses the one with a stated licence.
