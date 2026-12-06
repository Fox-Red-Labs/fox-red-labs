# SQLite 3.54.1 (upstream, unchanged)

The SQL database engine from sqlite.org, release 3.54.1, public domain (`LICENSE`).

| Field | Value |
|---|---|
| Source | https://sqlite.org/2026/sqlite-amalgamation-3540100.zip (the amalgamation listed on https://sqlite.org/download.html) |
| SHA-256 of the zip | `0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9` |
| Version, source id | `3.54.1`, `2026-10-16 14:45:20 555e07ef33f69a0957d24d8e555b702464a131d6f1607f4c3c1e4551e8e6ca76` (from `sqlite3.h`) |
| Fetched | 2026-12-04 |
| Copied | `sqlite3.c` and `sqlite3.h` as shipped; `test/speedtest1.c` from the SQLite repository tag `version-3.54.1` (https://github.com/sqlite/sqlite). Hashes in `SHA256SUMS` |
| Not copied | `shell.c`, `sqlite3ext.h` |

## Changes to upstream

None. `ports/sqlite/` configures SQLite with compiler flags only (`SQLITE_OS_OTHER`, `SQLITE_THREADSAFE=0` and the omit options listed in its `build.sh`).
