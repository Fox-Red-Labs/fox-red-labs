# SQLite 3.54.1 on the LP-AM243 (AM2434): an in-memory database on a Cortex-R5F

Yes. SQLite 3.54.1, unmodified, runs bare metal on one Cortex-R5F core of the LP-AM243 with an in-memory database and a one-statement-per-line SQL prompt on the USB serial port. The image is 525 kB (load size) and uses 757.1 kB of RAM, 672 kB of it SQLite's heap. 10,000 inserts in one transaction take 94.6 ms (105,800 a second); an indexed lookup takes 1.8 ms. A host script sends 55 statements and compares every row and error text with the Mac's own `sqlite3` module: 55 of 55 match in each of three runs, including two out-of-memory statements that return `ERR out of memory` and leave the prompt working. **Status: Works.** The same SQLite on the Mac is 12 to 71 times faster, depending on the statement.

**Upstream:** SQLite 3.54.1 (sqlite.org amalgamation, source id `555e07ef33f69a0957d24d8e555b702464a131d6f1607f4c3c1e4551e8e6ca76`), public domain, no change to its source. **Proof logs:** `ports/sqlite/logs/proof-run1.txt`, `proof-run2.txt`, `proof-run3.txt`.

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-04 on an Intel Mac, macOS 26.5, MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, CCStudio 21.0.1 (its DSLite loads the image), on one LP-AM243 with the boot switches as shipped. The Mac comparison uses Apple clang -O2 and Python's `sqlite3` module (SQLite 3.53.1 inside it).

## The board

| Part | Fact |
|---|---|
| Core | R5FSS0-0 Cortex-R5F at 800 MHz (`am243x/README.md`); the other cores are idle |
| Memory | 2 MB OCSRAM; the SDK's linker file gives this core 1.31 MB of it (0x70080000 to 0x701D0000) and 32 kB of TCM for `.data`; no DDR on this package |
| Console | UART0, the probe's second serial port (`<port>`), 115200 baud, 8N1 |
| Load | RAM only, with `am243x/tools/ram_run.js` (set `FRL_PROBE=<probe serial>` or `FRL_CCXML=<your .ccxml>`); flash and switches untouched; a power cycle restores the flash firmware |
| Floating point | Double precision runs in software; SQLite uses it for REAL values only |

## What is here

| Part | File |
|---|---|
| SQLite 3.54.1 amalgamation, as shipped | `third-party/sqlite/` (public domain; version, hashes, "no changes" in its `README.md`) |
| Build | `build.sh`: compile flags, the SysConfig output of TI's CoreMark example (800 MHz clock, UART0), a patched linker file (more OCSRAM, 64 kB stack, 4 kB C heap) |
| Board layer: UART, microsecond clock, heap, prompt loop | `board/main.c` |
| Operating-system stub (a VFS with no files, a clock, a random source) | `board/sqlite_vfs.c` |
| The SQL prompt (shared with the Mac reference) | `shell/sqlshell.c` |
| Proof script and Mac reference | `host/sqlite_host.py`, `host/ref_main.c`, `host/build_ref.sh`, `host/run3.sh` |
| `speedtest1` runs | `host/speedtest_run.py`, `host/speed3.sh`, `board/frl_io.c`, `board/include/unistd.h` (SPEED=1 builds only) |
| Logs and map | `logs/` |

## Ten-minute path

1. Build (under a minute, most of it compiling the 9.6 MB `sqlite3.c`).

```bash
ports/sqlite/build.sh               # writes ports/sqlite/out-sqlite/sqlite.out and sqlite.map
```

Options: `OPT=-O2`, `HEAP=<bytes>` (default 688128), `ALLOC=5` (memsys5), `SPEED=1` (adds SQLite's `speedtest1.c` and the `.speedtest` command), `STACK`, `MSRAM_LEN`.

2. Run it (3 s; the console opens first, as in `am243x/README.md`).

```bash
python3 am243x/tools/ram_capture.py ports/sqlite/out-sqlite/sqlite.out run.log --until READY
```

You should see `SQLITE 3.54.1 READY heap=688128 init_us=105`.

3. Type at the prompt (or let the script do it).

```text
CREATE TABLE t(a INTEGER, b TEXT)
OK 0 521
INSERT INTO t VALUES (1,'one'),(2,'two')
OK 2 311
SELECT * FROM t WHERE a > 1
ROW 2|two
OK 1 126
SELEC 1
ERR near "SELEC": syntax error
```

The board does not echo what you type. Send `.echo 1` first to see it (a terminal program sends carriage returns; the board accepts them).

### The prompt

One line is one SQL string (it may hold several statements separated by `;`). The reply is zero or more `ROW v1|v2|...` lines (NULL prints as `NULL`; values are SQLite's text form, cut at 60 characters), then `OK <rows> <microseconds>` or `ERR <message>`. The row count in `OK` is rows printed plus rows changed. The microseconds are the board's clock from line received to reply built. Dot commands: `.ver`, `.ins <n> [t0]` (n prepared inserts of `(i, i*7919 % 10007, 'item-' || i)` in one transaction, for timing without sending 10,000 lines), `.stat` and `.stat reset` (allocator figures from `sqlite3_status64`), `.echo 0|1`, and with `SPEED=1` `.speedtest <size> <testset>`.

## What was measured

Timings are the board's own `OK` microseconds, medians of three runs with a reset (a new load) between runs; the three runs agree within 0.5 percent except the 1k-row update (1.8 percent). The clock is TIMER8 at a 1 kHz tick with the timer count interpolated (the SDK's `ClockP_getTimeUsec`), so a figure under about 1 ms is good to a few tens of microseconds, not better. Conditions: SQLite stock options listed in `build.sh`, `-Os`, memsys3 allocator on a static 688,128-byte heap, 800 MHz, caches on as the SDK's boot code sets them, code and data in OCSRAM.

| What | Number | Mac, same statement | Ratio | Row |
|---|---|---|---|---|
| Image (code, read-only data, initialised data) | 537,536 bytes (524.9 kB) | | | `port_flash_bytes` |
| RAM | 775,232 bytes (757.1 kB): 688,128 SQLite heap, 65,536 stack, 7,872 `.data` in TCM, 13,696 other | | | `port_ram_bytes` |
| Start-up to the READY line (heap setup and `sqlite3_open`) | 105 us | | | `sqlite_init_us` |
| 10,000 inserts, one transaction, no index | 94.6 ms: 105,800 a second | 1.4 to 2.2 ms | 43 to 68 | `sqlite_insert_per_s_noindex` |
| 10,000 inserts, one transaction, index on `b` | 239 ms: 41,800 a second | 6.6 ms | 36 | `sqlite_insert_per_s_oneindex` |
| `WHERE b = 5000` over 10k rows, no index | 7.82 ms | 0.21 ms | 38 | `sqlite_select_noindex_us` |
| Same with an index on `b` | 1.83 ms | 0.15 ms | 12 | `sqlite_select_indexed_us` |
| Join of 10,000 and 500 rows with `GROUP BY` | 30.9 ms | 0.51 ms | 61 | `sqlite_join_us` |
| `count`, `sum`, `min`, `max`, `avg` over 10k rows | 22.2 ms | 0.47 ms | 47 | `sqlite_aggregate_us` |
| `ORDER BY` text, `LIMIT 5`, 10k rows | 49.2 ms | 1.04 ms | 47 | (`proof-run1.txt` line 21, `ref-run.txt`) |
| `UPDATE` 1k rows | 12.5 ms | 0.29 ms | 43 | `sqlite_update_us` |
| `DELETE` 20 rows with an index | 6.39 ms | 0.21 ms | 31 | `sqlite_delete_us` |
| Heap high-water mark | 580,168 of 688,128 bytes (672.0 kB) | | | `sqlite_heap_highwater_bytes` |
| Proof script | 55 of 55 statements match, 3 of 3 runs | | | `port_repl_checks` |

The Mac figures are one run each of `host/sqlite_host.py ref` (the same prompt code, same SQLite version, `-O2`, Intel Mac) and are noisy at this size: three more runs of the no-index insert gave 2.2, 1.9 and 1.4 ms. This is a different class of machine (a multi-GHz out-of-order core with a large cache against an 800 MHz in-order core with 32 kB caches reading from on-chip RAM), so the ratio says how much faster a laptop is, not how good the port is. The indexed `SELECT` is the one case close to a lookup (12 times); scans and sorts that touch every row are 40 to 60 times slower.

### SQLite's own speedtest1

`speedtest1.c` from the same release builds in the space (`SPEED=1`, image 592.7 kB, `logs/size-speedtest-image.txt`). The `cte` set (Sudoku with recursive queries, a Mandelbrot query, an `EXCEPT` on 10,000-element tables) and the `star` set (star-schema queries) fit; the `fp` set runs out of memory (below).

| Test set, size 1, `--memdb` | Board, 3 runs | Mac, 3 runs | Ratio |
|---|---|---|---|
| `cte`, reported TOTAL | 925, 926, 927 ms | 18, 13, 13 ms | 51 to 71 |
| `star`, sum of its five test lines | 31 ms (3+6+16+5+1) in each run | 1 to 2 ms | about 20 |
| `fp` | stops at test 120 (CREATE INDEX three times): `out of memory` in each run | 8 to 10 ms | not comparable |

The reported TOTAL of the `star` runs on the board (0.95 s) is not trusted: it is 0.95 s while the printed lines sum to 31 ms, and the cause was not found (the first set after a reset, `cte`, reports a TOTAL that matches its lines). The sum of the printed lines is used.

## Limits

- The database is in memory and goes away with the power. `:memory:` is the only file name that opens; the VFS refuses everything else. There is no WAL, no shared cache, no extension loading, no local time (`SQLITE_OMIT_LOCALTIME`), no threads. The clock behind `date('now')` counts from 2026-12-04 00:00 UTC at each reset; the board has no calendar.
- The 672 kB heap holds roughly two 10k-row tables of three columns with two indexes and a join (580 kB at the peak). A table of 20k such rows does not fit. The `SQLITE_CONFIG_HEAP` allocator cannot grow, so a statement that needs more returns `out of memory` and the database keeps its earlier content (checked: after each of the two out-of-memory statements the proof script reads back the 10k-row `t1` and the 500-row `t3`, and both match the Mac).
- `memsys3` was kept over `memsys5`: with the same heap, `memsys5` (power-of-two blocks) ran out of memory on the 10k-row insert into an indexed table, which `memsys3` finishes (`logs/variant-memsys5.txt`).
- The prompt takes lines up to 1,023 characters and prints at most 60 characters of each column. Output has no flow control, so a script must read as it writes (the host script does).
- The clock has 1 ms ticks with interpolation. Cycle-exact timing was not used.
- Real-number text (for example `avg`) uses SQLite's own formatter; the proof prints results through `printf('%.3f', ...)` and rounds identically on both sides. A bare `SELECT 1.0/3` was not compared.

## The line

The MCU+ SDK 12.01.00.33 has no SQLite example (a search of its `source/` and `examples/` folders finds none); what was here is the SDK's nortos libraries and its C library. The board layer, the stub operating system and the prompt are new. Nothing was needed from upstream: the amalgamation compiles unchanged with `SQLITE_OS_OTHER` and links with TI's C library. Verdict: runs. What broke:

- `unistd.h` is missing from TI's C library and `speedtest1.c` includes it: an empty header in `board/include/` satisfies it (SPEED=1 builds only).
- `speedtest1.c` calls `sqlite3_trace`, which `SQLITE_OMIT_DEPRECATED` removes: the flag is dropped for SPEED=1 builds.
- The first `memsys5` image ran out of memory on the indexed 10k-row insert; `memsys3` (a boundary-tag allocator) fits it in the same 672 kB. The heap, 525 kB of code and a 64 kB stack share core 0's 1.31 MB.
- A fatal error inside `speedtest1` calls `exit()`, which hangs this bare-metal image until it is reloaded.
- With `--stats` `speedtest1` prints about 100 compile-option lines at 115200 baud before the `OK` line, which added 350 ms to a run; the board command drops `--stats`.

Would upstream take it? There is nothing to send: no change to SQLite's source was needed, and the board layer is specific to this SDK.

## Errors met, with fixes

See "The line". Console and load problems are in `am243x/FAQ.md`.

## Where these facts come from

Checked 2026-12-04 on an Intel Mac with the tools listed under Terms. Numbers: `ports/sqlite/RESULTS-ROWS.csv`, logs in `ports/sqlite/logs/` (`proof-run1..3.txt` are the board runs, `ref-run.txt` the Mac run, `speedtest1-*.txt` the `speedtest1` runs, `sqlite-memsys3.map` the linker map). Upstream: https://sqlite.org/2026/sqlite-amalgamation-3540100.zip, SHA-256 in `third-party/sqlite/README.md`. Board facts: `am243x/README.md`, `am243x/AGENTS.md`.

## Linux on the BeagleY-AI (2026-12-21)

Expected before the run: 10,000 inserts in one transaction at 25 to 45 ms without an index (220,000 to 400,000 a second) and 70 to 120 ms with one (85,000 to 140,000 a second) on one 1.4 GHz Cortex-A53; build with gcc 13.3 -O2 in 90 to 200 s; 55 of 55 statements equal the Mac's; -O3 within 5 percent of -O2.

Result: the unmodified prompt code and the same flags as `host/build_ref.sh` built with the board's gcc 13.3.0, and 55 of 55 statements matched in 3 of 3 runs with -O2 and 3 of 3 with -O3 (`logs/beagley-ai/`). No index: 364,000 inserts a second (27.4 ms; inside the range). One index: 178,000 a second (56.3 ms; above the range, so the prediction was too slow by about 25 percent). Against the LP-AM243 R5F at 800 MHz (105,800 and 41,800 a second) the A53 is 3.4 and 4.3 times faster. The build took 261 s at -O2 and 349 s at -O3, above the 90 to 200 s prediction. -O3 is 3.6 percent slower without an index and 3 percent faster with one: within 5 percent. The `ref` mode of `host/sqlite_host.py` ran unchanged on the board's Python 3.12 (it only needs `pyserial` importable); `build.sh` here is the same compile line with the flag as an argument.
