# RunCPM (upstream, unchanged source)

A CP/M 2.2 emulator with a Z80 core, by Marcelo Dantas (MockbaTheBorg). MIT licence (`LICENSE`, read 2026-12-05: "Copyright (c) 2017 Mockba the Borg", the standard MIT text).

| Field | Value |
|---|---|
| Source | https://github.com/MockbaTheBorg/RunCPM |
| Commit | `12fc57a1784b8fc97dae30eb5dffedccf098bbd5` (2026-10-20, "Should allow spaces in names"; the repository has no release tags) |
| Fetched | 2026-12-05, `git clone --depth 1` |
| Copied | `LICENSE`, `readme.md`, `RunCPM/main.c` and `RunCPM/*.h` as shipped (hashes in `SHA256SUMS`) |
| Not copied | `DISK/A0.zip` and `CCP/` (CP/M system programs and binaries of mixed origin, not read one by one), `Docs/cpm22-m.pdf` (Digital Research manual), `tools/`, the Makefiles, Visual Studio and Windows resource files, and `RunCPM/hardware/` (Arduino board headers) |

## Changes to upstream

None. `ports/runcpm/` adds a host-layer header that is read before upstream's own `abstraction_posix.h` (same include guard), renames `main` with `-Dmain=runcpm_main`, and selects the internal CCP with `-DCCP_INTERNAL`. Details in `ports/runcpm/README.md`.
