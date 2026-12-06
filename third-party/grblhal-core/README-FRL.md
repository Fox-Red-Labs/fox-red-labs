# grblHAL core (upstream, unchanged)

The grblHAL core: a G-code parser, planner and stepper engine that continues Grbl, one driver per chip. GPL-3.0 (`COPYING`).

| Field | Value |
|---|---|
| Source | https://github.com/grblHAL/core, tag `20250518` |
| Commit | `070f80cc5c0d095ff63d5980795b5a15c5bb0202` (2025-05-19) |
| HAL version | 10 (`HAL_VERSION` in `hal.h`) |
| Fetched | 2026-12-04, `git clone --depth 1 --branch 20250518`, `.git` removed |
| Copied | every file as shipped (2.8 MB) |

## Changes to upstream

None. The driver in `ports/grblhal/board/` is a separate work under the same licence (GPL-3.0). The build puts this folder at `grbl/` in an include path, as grblHAL drivers expect.
