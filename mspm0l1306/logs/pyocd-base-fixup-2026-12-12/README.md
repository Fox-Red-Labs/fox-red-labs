# pyOCD 0.47.0 on the LP-MSPM0L1306 with a user script, 2026-12-12

pyOCD connects to the LP-MSPM0L1306, reads flash and writes TI's blink when it is given the user script in this folder and one option. The reads were run on two boards; the write test (section below) ran on the L1306 only, with a backup first and a restore after. Terms: [docs/vocab.md](../../../docs/vocab.md).

```
pyocd cmd --pack TexasInstruments.MSPM0L_DFP.1.2.1.pack -t mspm0l1306 -u <probe> \
  -O cmsis_dap.limit_packets=true --script pyocd_user.py -c "read32 0x0 0x100"
```

Host: Apple M5 Pro, macOS 26.5.1. pyOCD 0.47.0 from PyPI in its own virtual environment. Boards: LP-MSPM0L1306 and, as the control, LP-MSPM0G3507, each through its own XDS110 (CMSIS-DAP, firmware 3.0.0.43). Packs: TI's MSPM0L and MSPM0G packs 1.2.1, downloaded by hand and passed with `--pack`. Each run asks for 256 bytes at 0x0 and compares the 64 words with a backup of the board taken just before (`frl backup`). A run that has not exited after 40 s is stopped. The logs show each probe's serial number as `<probe serial>`.

| File | Board | Options | Result |
|---|---|---|---|
| `01-l1306-plain.log` | L1306 | none | "No cores were discovered!", exit 4 |
| `02-l1306-limit-only.log` | L1306 | `limit_packets` | "No cores were discovered!", exit 4 |
| `03-l1306-script-only.log` | L1306 | script | The script's line is printed, then no exit in 40 s and no data printed |
| `04-l1306-script-limit-run1.log` to `run3.log` | L1306 | script and `limit_packets` | Exit 0, 64 words equal to the backup, 3 of 3 |
| `05-g3507-plain.log` | G3507 | none | No exit in 40 s and no output |
| `06-g3507-limit-only-run1.log` to `run3.log` | G3507 | `limit_packets` | Exit 0, 64 words equal to the backup, 3 of 3 |
| `07-g3507-script-limit-run1.log` to `run3.log` | G3507 | script and `limit_packets` | Exit 0, 64 words equal to the backup, 3 of 3; the script prints nothing and changes nothing |

## What the script does

`pyocd_user.py` uses pyOCD's user-script hook `will_init_target`. Before pyOCD looks for components, it checks each memory access port that pyOCD marked as having no ROM table. If the port's BASE register has the format bit set and the "entry present" bit clear (0xF0000002 on the L1306), it reads the component ID at the BASE address. Only if that is a ROM table (0xB105100D) does it tell pyOCD to use it. pyOCD itself is not changed. On the G3507, whose BASE reads 0xF0000003, the script does nothing.

Why pyOCD stops without it: in pyOCD 0.47.0, `coresight/ap.py` (`_init_rom_table_base`) sets `has_rom_table = False` when the present bit is clear, `coresight/discovery.py` then skips that access port, and no core is created.

## The option

`-O cmsis_dap.limit_packets=true` makes pyOCD send one probe packet at a time. Without it, a 256-byte read did not return on either board (files 03 and 05, one run each). A 32-byte read (8 words) without it returned on the G3507 on the same day, 3 of 3 (those logs are not in this folder). Where the limit lies between 32 and 256 bytes was not logged.

## Against the expectation

The expectation was written before the first run. Points 1, 3 and 4 held. Point 2 held only with the option added: the expectation did not foresee the hang on a 256-byte read. Write test: points 1, 2 and 4 of `EXPECTATION-write.txt` held once `--format elf` was added (the expectation did not foresee the extension); point 3 was not run. Both boards were read back after the runs (`08-l1306-readback-after.log`, `09-g3507-readback-after.log`): L1306 main flash sha256 099e3e0d0c4ecf5a, G3507 6f4cf7d628ae8cb3, the same values as the backups taken before the runs. The backups themselves are not in this folder.

## Writing with pyOCD

```
pyocd load --pack TexasInstruments.MSPM0L_DFP.1.2.1.pack -t mspm0l1306 -u <probe serial> \
  -O cmsis_dap.limit_packets=true --script pyocd_user.py -e sector --format elf gpio_toggle_output.out
```

TI's blink (`gpio_toggle_output`, 440 bytes, no NONMAIN segment), then the LED pin check through OpenOCD (`frl verify --pattern 150,150,150,900`). The expectation is `EXPECTATION-write.txt`.

| File | What | Result |
|---|---|---|
| `10-l1306-write-out-extension.log` | The same command without `--format elf` | `unknown file format 'out'`, exit 1; nothing written. pyOCD goes by the file extension, and TI's compiler names its ELF files `.out` |
| `11-l1306-write-run1.log` to `run3.log` | Three loads in a row | Run 1 erased 1 sector (1 kB) and programmed 512 bytes; runs 2 and 3 found the flash already identical and wrote nothing. LED check passed after each |
| `12-l1306-restore-write-run1.log` to `run3.log` | Each round: `frl restore` of the backup, then the load, then the LED check | Every load erased 1 sector and programmed 512 bytes, exit 0, 3 of 3; LED check passed, 3 of 3. Whole command 3.75, 1.70, 3.33 s |
| `13-l1306-final-restore.log`, `14-l1306-readback-after-write.log` | Restore and read back after the test | Main flash and NONMAIN equal to the backup |

The board kept its NONMAIN region: each restore's read-back shows the same NONMAIN hash as the backup.

## Not tested

A debug session (`pyocd gdbserver`), reset behavior, other MSPM0 parts, other probes, Linux and Windows. Never run `pyocd unlock` on these parts: it starts a mass erase, and on MSPM0 a mass erase that reaches NONMAIN can lock the chip for good (not run here).

Rerun: `run_fixup.py` (its header gives the arguments).
