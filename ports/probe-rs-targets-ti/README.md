# probe-rs target files for the LP-MSPM33C321A and the LP-AM13E230

Two probe-rs target files for the MSPM33C321A and the AM13E23019, built from TI's public CMSIS packs, load in probe-rs 0.32.0 and pass 36 host checks (23 and 13). NONMAIN is left out of every writable region. Status: built and host-checked, not yet run on a board.

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-14.
**probe-rs** is a community flashing tool (Apache-2.0 OR MIT, not a TI product); a **target file** is its YAML description of one chip. A **CMSIS device family pack** is Arm's package of a memory map plus flash algorithms; a **flash algorithm** is a small TI program that probe-rs runs on the chip to erase and program flash; **target-gen** turns a pack into a target file. An **`Nvm` region** is memory probe-rs may erase and program; a **`Generic` region** it only knows exists (ours are not writable). **NONMAIN** is the flash area that holds boot and debug-access settings. The **secure alias** is the MSPM33's second address range (flash at `0x10000000`) for the Armv8-M secure world.

## The board

| | LP-MSPM33C321A | LP-AM13E230 |
|---|---|---|
| Chip in the file | `MSPM33C321A`, Cortex-M33 | `AM13E23019`, Cortex-M33 |
| Main flash | 1,024 kB at `0x0` and its secure alias at `0x10000000` | two banks of 256 kB at `0x0` and `0x40000` |
| RAM | 256 kB at `0x20000000` and `0x30000000` | 96 kB at `0x20000000`, 32 kB at `0xC18000` (`Ram`, as the pack lists it) |
| Left read-only | data flash 32 kB, NONMAIN, factory area | NONMAIN, factory and data window |
| Flash algorithms | 2 (secure, non-secure), 6.2 kB blob | 2 (one per bank), 20.5 kB blob |
| Debugger on the kit | XDS110 | isolated probe |

Source: `logs/pack-sources.txt`, `logs/trm-extracts.txt`, `logs/yaml-load-check.log`. Files: `targets/`; `tools/` rebuilds and checks them; `UPSTREAM-PR.md` is a draft pull request that was not sent.

## Ten-minute path (planned, needs a board)

Steps 1 and 2 ran on the host; steps 3 to 5 have not run. Never add `--chip-erase`: the files have no erase-all entry. A download overwrites main flash, so back up first.

1. Check the files, no probe needed:

   ```
   python3 -I tools/check_targets.py targets
   ```

   Expect `RESULT OK` as the last line (`logs/host-check.log`).

2. Load both files with the probe-rs library, no probe needed (`tools/yamlcheck/`, needs Rust):

   ```
   cd tools/yamlcheck && cargo run --release -q -- ../../targets/MSPM33C321A_Series.yaml MSPM33C321A
   ```

   Expect `loaded ...`, `chip MSPM33C321A core [Armv8m]`, then the memory map and two `algo` lines (`logs/yaml-load-check.log`). `probe-rs chip info` cannot do this: in 0.32.0 it takes no file option (`logs/probe-rs-cli-syntax.txt`).
3. At the bench, back the board up: `python3 tools/frl/frl.py backup --board mspm33c321a --probe <probe serial>`. Expect main flash read twice, equal.
4. Read the first words of flash through the file. The options are in `probe-rs read --help` (`logs/probe-rs-cli-syntax.txt`); checked against `--help` only, not run:

   ```
   probe-rs read --chip MSPM33C321A --chip-description-path targets/MSPM33C321A_Series.yaml b32 0x10000000 4
   ```

   Expect 4 hex words. A probe or attach error instead: see [If you see this](#if-you-see-this).
5. Flash a blink linked at `0x10000000` (MSPM33) or `0x0` (AM13), read it back, then restore from the backup. `blink.bin` is your own blink image as a raw binary; this folder does not hold one. The options are in `probe-rs download --help` (`logs/probe-rs-cli-syntax.txt`); checked against `--help` only, not run:

   ```
   probe-rs download --chip MSPM33C321A --chip-description-path targets/MSPM33C321A_Series.yaml --binary-format bin --base-address 0x10000000 --verify blink.bin
   python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
   ```

   Expect `Finished` with a verified flash, then a blinking LED. The kits carry an XDS110 (MSPM33) and an isolated probe (AM13); whether probe-rs reaches either is part of this test.

## One-command build

`bash build.sh <work dir>` downloads both packs, runs `target-gen`, rewrites its output with `tools/make_targets.py`, runs the host checks and loads both files. It needs `cargo install target-gen --locked`, Python 3 and Rust, and touches no board. `bash tools/negative_check.sh` makes NONMAIN writable in temporary copies and expects the checks to fail.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Files load in probe-rs 0.32.0 | 2 of 2 | `Registry::add_target_family_from_yaml`, no hardware | measured | `logs/yaml-load-check.log` |
| Host checks passed | 36 of 36 (23 and 13), 0 failed | `check_targets.py` | measured | `logs/host-check.log` |
| Checks fail when NONMAIN is writable | 3 of 3 mutated copies fail, 0 pass | one temporary copy each for `NonMain_B0`, `NonMain_B0_S` and the AM13 `NonMain`; `NonMain_B1` and `NonMain_B1_S` were not mutated | measured | `logs/host-check-negative.log` |
| Algorithm entry points inside the blob | 4 of 4 | init, uninit, program, erase-sector | measured | `logs/yaml-load-check.log` |
| Rebuild from the packs | byte-identical | `make_targets.py` rerun | measured | `logs/regen-check.log` |
| Flash write, read-back, run on a board | Not run | | | |

## What differs from raw `target-gen` output

Raw output: `logs/target-gen-raw-variants.txt`.

| Change | Why |
|---|---|
| Only MSPM33C321A and AM13E23019 | No board for the others. Raw `target-gen` gives the AM13E23017 and 18 the 19's 256 kB-bank algorithms with smaller maps of their own (a 64 kB bank 0 for the 17), so they need per-variant algorithms |
| NONMAIN, data-flash and secure/non-secure data algorithms removed; their regions are `Generic` and not writable | A bad write to NONMAIN can lock the part against a debugger (`mspm33c321a/AGENTS.md`, `am13e230/AGENTS.md`) |
| MSPM33 NONMAIN regions widened to 8 kB (0x80100000 to 0x80101FFF, and the secure alias); `NonMain_B1_S` added | See "NONMAIN size" below |
| AM13 `Factory_Data` region added, `0x60110000` to `0x6011FFFF`, not writable | The pack lists no factory area; the TRM does |
| `pc_erase_all` removed | The pack does not say what the erase-all entry clears; without it a chip erase is a sector erase of main flash only |
| Main flash is `Nvm` without `write: false`; the MSPM33 secure alias is `Nvm`, not `Generic` | Raw output says `write: false`. The lab's firmware links at `0x10000000` |
| `manufacturer` id 0x17 (TI) | The existing `MSPM0L_Series.yaml` upstream uses id 0x17 (`logs/upstream-search.txt`) |

### NONMAIN size

Two numbers exist for the MSPM33. The pack lists NONMAIN as 2 kB at `0x80101800` (`TexasInstruments.MSPM33C321A_DFP.pdsc`). The lab's notes call it 8 kB: the backup tool reads 8 kB from `0x80100000`, with the boot configuration at offset `0x1800` (`tools/benchmark/recipes.json`, `ports/nonmain-mspm33/logs/nonmain-diff.txt`). The TRM (SLAU962B, section 5.2.3, Table 5-3) gives the base `0x80101800` and no size, and its `NONMAINSIZE` register text contradicts itself (`logs/trm-extracts.txt`). The file protects the larger extent so no later edit can map an algorithm onto either. For the AM13, the pack and the lab notes agree on 8 kB at `0x60100000`.

## What is not proven

- That either algorithm programs the real chip. Nothing ran on silicon.
- What `pc_erase_sector` does with an address outside its range. The blob was not disassembled; the algorithm's address range is the only guard.
- The true MSPM33 NONMAIN size (above), and the AM13 factory and data window. The AM13 TRM lists FACTORY at `0x60110000` in Table 13-3 and at `0x60118000` in Figure 13-2 (`logs/trm-extracts.txt`); the file covers both as one read-only window.
- Debug sequences. Upstream has Rust-coded sequences for MSPM0 (pull requests 4381, 4771, 4812 and 4820, all merged: `logs/upstream-search.txt`). These files use the default Armv8-M sequence. Both boards have boot-fault and `VTOR_NS` traps (`am13e230/FAQ.md`, `mspm33c321a/AGENTS.md`) that a plain reset may not clear.
- The secure alias: whether any probe gets secure access to `0x10000000` is untested.

## If you see this

- `The requested chip 'MSPM33C321A' was not found in the list of known targets`: you ran `probe-rs chip info`, or left out `--chip-description-path`. Add the option to `read`, `download` or `verify`, with the YAML's path.
- A schema error when the file loads: probe-rs and the file disagree on the YAML format. Only 0.32.0 was checked.
- An attach error or a hang: the default Armv8-M sequence may not reach this chip. Do not erase; use the recovery steps in each board's FAQ.

More: [FAQ](FAQ.md), [mspm33c321a/FAQ.md](../../mspm33c321a/FAQ.md), [am13e230/FAQ.md](../../am13e230/FAQ.md).

## Source and license

Our files and scripts: `SPDX-License-Identifier: BSD-3-Clause`. The `instructions:` blobs are TI's flash algorithms, unchanged, from `TexasInstruments.MSPM33C321A_DFP` 1.0.0 and `TexasInstruments.AM13E230X_DFP` 1.0.0: BSD 3-clause, Copyright (c) 2023 Texas Instruments Incorporated. Binary redistribution needs the notice and disclaimer, which `LICENSE-TI-PACK.txt` and each file header carry. The packs are not copied into the repo. The probe-rs project is Apache-2.0 OR MIT; which license upstream would apply to these files is for upstream to decide (`UPSTREAM-PR.md`).

## Where these facts come from

Mac, host only, 2026-12-14. Tools (read after the runs): `logs/tool-versions.txt`, rustc 1.100.1, target-gen 0.32.0, probe-rs 0.32.0. Packs: `logs/pack-sources.txt`. TRMs: `logs/trm-extracts.txt`. Upstream: `logs/upstream-search.txt` (no MSPM33 or AM13 file or pull request on 2026-12-14). Board notes: `mspm33c321a/AGENTS.md`, `am13e230/AGENTS.md`. Data: `RESULTS-ROWS.csv`, `PORT-ENTRY.json`.
