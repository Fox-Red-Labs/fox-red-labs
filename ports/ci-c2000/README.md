# F2800137 C28x unit tests on a build server: host build and C2000 compiler build

One script, `ci.sh`, builds the two Unity suites of `ports/unity-c2000` for the F2800137 (LAUNCHXL-F2800137 LaunchPad development kit) on your computer and with TI's C2000 compiler, and checks the results. A workflow file runs it on a Linux runner. Status: partial.

Checked 2026-12-14 on one Intel Mac: Apple clang 17.0.0, TI C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 LTS, Unity 2.7.0 (versions log). No board or probe was used. Terms: [docs/vocab.md](../../docs/vocab.md).

## Results

| What | Value | Log |
|---|---|---|
| Host stage | `117 Tests 77 Failures 3 Ignored` (suite_check, the failures are deliberate) and `53 Tests 0 Failures 0 Ignored` (suite_traps), 3 of 3 runs | `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt` |
| Compiler stage | both suites link: 18.5k and 14.6k flash words, 4.4 kB RAM each (`ram_bytes` 4492 and 4494), 3 of 3 runs | `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt` |
| Time, both stages | 7.4 s for the first run | `logs/run1.txt` |
| Control | with a wrong expected count (`BREAK=1`) the script prints a FAIL line and `CI FAILED (host)` | `logs/control-broken.txt` |

Sizes use 1 kB = 1,024 bytes. The script trims trailing blanks and carriage returns from Unity's summary line before comparing.

Words used here: Unity is a C unit-test framework; cl2000 is TI's C2000 compiler; a build server (runner) is the machine that runs the script on each change; flash words are 16-bit units, the C28x memory unit.

## Run it

Start in `ports/ci-c2000`.

```
bash ci.sh host        # needs cc, python3, patch
bash ci.sh cgt         # needs FRL_C2000WARE and FRL_C2000_CGT
bash ci.sh all
```

For `cgt`, set the two variables to the folders you installed, for example `export FRL_C2000WARE=<C2000Ware folder>` and `export FRL_C2000_CGT=<compiler folder>`.

`bash ci.sh host` prints:

```
host suite_check: 117 Tests 77 Failures 3 Ignored
host suite_traps: 53 Tests 0 Failures 0 Ignored
CI OK (host)
```

`bash ci.sh cgt` prints one `cgt <suite>: flash_words=... flash_bytes=... ram_words=... ram_bytes=...` line per suite, then `CI OK (cgt)` (`logs/run1.txt`). When a count differs, you get the line below and `CI FAILED (host)` (`logs/control-broken.txt`, line 2):

```
FAIL: host suite_traps: got '53 Tests 0 Failures 0 Ignored', want '53 Tests 1 Failures 0 Ignored'
```

## Not done

- The workflow was not run on GitHub, and the Linux job paths are untested.
- The C2000Ware download link is not verified; `workflow/c28x-unity-ci.yml` leaves it to you.
- Running the suites on the chip stays manual (`ports/unity-c2000/README.md`).
- Linux or Windows hosts for `ci.sh`.

## What this does not show

The workflow's compiler job installs TI's C2000 compiler with the link and checksum that `mspm0g3507/.github/workflows/nnc-compile.yml` uses. No C28x vendor example exists for this job; the port adds the unit-test steps.

## Next

Copy `workflow/c28x-unity-ci.yml` to `.github/workflows/`, set the repository variables `C2000WARE_URL` and `C2000WARE_SHA256`, and start it from the Actions tab.

## FAQ

**The check fails on a count that looks right. Why?** Compare the summary line the way `ci.sh` does: it removes trailing blanks and carriage returns first.

**Can I run the compiler job today?** Only with a C2000Ware download link and checksum of your own; the link was not verified here.

**Does this run on the chip?** No. See the board FAQ: [c2000-launchpad/FAQ.md](../../c2000-launchpad/FAQ.md) and [c2000-launchpad/AGENTS.md](../../c2000-launchpad/AGENTS.md).

## License

`ci.sh` is lab-written and carries `SPDX-License-Identifier: BSD-3-Clause`. `ports/unity-c2000` and its Unity copy keep their own license files.
