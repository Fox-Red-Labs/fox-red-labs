# littlefs

- Upstream: https://github.com/littlefs-project/littlefs, tag `v2.11.3`, commit `6cb4e86540eca0d9ba62500a298385c9d863c8be` (latest v2 release tag on 2026-11-14). A small power-loss-resilient file system for microcontrollers.
- Copied unmodified: `lfs.c`, `lfs.h`, `lfs_util.c`, `lfs_util.h`, `LICENSE.md`, and upstream's `README.md` as `UPSTREAM-README.md`. Left out: tests, benches, scripts, block-device examples, design documents, Makefile. Hashes are in `SHA256SUMS`.
- Changes: none.
- Licence: BSD-3-Clause, `LICENSE.md`.
- Used by: `ports/littlefs/`. The port sets its options on the compiler command line (`LFS_NO_MALLOC`, `LFS_NO_DEBUG`, `LFS_NO_WARN`, `LFS_NO_ERROR`, `LFS_THREADSAFE` unset).
