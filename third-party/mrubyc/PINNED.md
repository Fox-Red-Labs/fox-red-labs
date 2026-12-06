# mruby/c, as pinned for this repository

| Field | Value |
|---|---|
| Source | https://github.com/mrubyc/mrubyc, the release archive `mrubyc-release4.0.0.tar.gz` (SHA-256 `1af3b87e8f143df6cb08858e2c640f996e927485611d972bb5590b69d646bc85`) |
| Tag and commit | `release4.0.0`, commit `434bccd609f2a3e90d6bb95c458621898bc6a508`, 2026-06-12. The archive is the tag's tree plus the generated `src/_autogen_*.h` and `src/VERSION`, which the git tree does not carry (their generator needs a newer Ruby than this Mac's 2.6) |
| Licence | BSD 3-Clause, `LICENSE` beside this file (read from the file; the Unicode tables carry `LICENSE.unicode`) |
| Bytecode | RITE `0400`, the format of mruby 4.0.x (`src/load.c`, `RITE_VERSION`); compiled here with `mrbc` from mruby 4.0.0 |
| What is kept | `src/` (without the 2 MB `UnicodeData.txt`, only needed to regenerate the case tables), `mrblib/` (Ruby source of the built-in library), `hal/posix/` (the Mac reference build) and `hal/minimal.h` (the HAL the board's `hal.h` starts from), `LICENSE`, `LICENSE.unicode`, `README.md`. Left out: `doc/`, `sample_c/`, `test/`, `support/`, the other chips' HALs, CI files |
| Changes | none |
