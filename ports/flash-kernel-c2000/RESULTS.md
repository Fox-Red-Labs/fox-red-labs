# F2800137 flash kernel results: sectors 48 to 63 and the `--no-erase` option

Terms: [vocab](../../docs/vocab.md). Checked on 2026-12-14. 1 kB = 1,024 bytes. The flash was read back through the probe, not through the kernel.

## What was run

- `host/add_blocks.py` appends two data blocks to the application's boot table: a 3000-word block at 0x8C000 (sectors 48 to 50) and a 512-word block at 0x8DF00, which crosses from sector 55 into 56. That is 3512 of the image words (5456 in the compare log, minus 1944 for the plain application, `logs/run1-appA-compare.txt`). The kernel erases sectors 32 and up in groups of 8 (comment in `host/fkhost.py`, read from the kernel source), so the erase list is 0, 8, 9 and 48 to 63 (`logs/high-sector-1-compare.txt`).
- Update to application A with those blocks, 3 runs from the same start.
- Update to application B with the same blocks and `--no-erase`, over flash that already held A with those blocks, 3 runs (`no-erase-2`, `no-erase-4`, `no-erase-5`). Runs 1 and 3 lost their comparison to a probe fault and are kept as failed runs.

## Results

| Run | Erase | Program | Verify | Words differing from the model | Serial after |
|---|---|---|---|---|---|
| high-sector-1, 2, 3 | 0.122, 0.130, 0.122 s | 1.198, 1.200, 1.205 s | 1.155, 1.149, 1.143 s | 0, 0, 0 (`logs/high-sector-1-compare.txt` to `high-sector-3`) | `APP A version 1.0.0` |
| no-erase-2, 4, 5 | none sent | 1.214, 1.212, 1.214 s | 1.157, 1.140, 1.142 s | 0, 0, 0 (`logs/no-erase-2-compare.txt`, `4`, `5`) | `APP B version 2.0.0` |

Kernel verify said NO_ERROR in all six. With `--no-erase` the flash still read back equal to the model. Suspected, not tested: the kernel erases each sector before its first write (the host option text says so, `host/fkhost.py`); a run over blank flash would show it.

## Other runs

| Run | Result | Source |
|---|---|---|
| 17.9k-word image, 115200 baud | Erase 0.122 s (19 sectors), program 3.717 s, verify 3.529 s, 0 differing words | `logs/time-big-115200-update.txt` |
| 1.9k words, two other clean runs | Program 0.512 s, verify 0.485 to 0.487 s | `logs/run2-appB-update.txt`, `logs/run3c-repair-update.txt` |
| 230400 and 460800 baud | No autobaud echo in 3 kernel loads each (12 tries per load) | `logs/time-big-230400-update.txt`, `logs/time-big-460800-update.txt` |

## Failed runs

`no-erase-1` and `no-erase-3` have no comparison: the probe read-back before the update failed (`logs/no-erase-3-readback-before.txt`), and in `no-erase-1` the kernel did not start (`logs/no-erase-1-update.txt.kernel` shows `Module Closed`). The cause is not explained.

## Restore

Backup read back as sha256 151767ad795d0c73, equal to the flash after the restore (`logs/high-sector-restore.txt`). The flash holds TI's demo image again. `tools/preflight_image.py` called `app_a.out` SAFE (`logs/high-sector-preflight.txt`); the extra data blocks are plain flash data below 0x9F000.
