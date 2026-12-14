# pyOCD 0.47.0 on the LP-MSPM0G3507, 2026-12-12

pyOCD 0.47.0 connects to the LP-MSPM0G3507 and reads flash, 3 of 3. A read of 256 bytes needs the option `-O cmsis_dap.limit_packets=true`; without it the command had not returned after 40 s (1 run). Read only: nothing was written. Terms: [docs/vocab.md](../../../docs/vocab.md).

```
pyocd cmd --pack TexasInstruments.MSPM0G_DFP.1.2.1.pack -t mspm0g3507 -u <probe serial> \
  -O cmsis_dap.limit_packets=true -c "read32 0x0 0x100"
```

Host: Apple silicon Mac, macOS, pyOCD 0.47.0 from PyPI in its own virtual environment. Board: LP-MSPM0G3507 through its own XDS110 (CMSIS-DAP, firmware 3.0.0.43). Pack: TI's MSPM0G pack 1.2.1, downloaded by hand and passed with `--pack`.

| What | Files | Result |
|---|---|---|
| `read32 0x0 32` (32 bytes), no option | `pyocd-connect-run1.log` to `run3.log` (the command's output only) | The vector table is printed, 3 of 3 (the logs hold the output only; the command and its exit code 0 were noted at the time) |
| `read32 0x0 0x100` (256 bytes), no option | [`05-g3507-plain.log`](../../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/05-g3507-plain.log) | No exit in 40 s and no output, 1 run |
| The same with `-O cmsis_dap.limit_packets=true` | [`06-g3507-limit-only-run1.log`](../../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/06-g3507-limit-only-run1.log) to `run3.log` in the same folder | Exit 0, 64 words equal to a backup, 3 of 3 |
| Access port registers read with OpenOCD (`ap_read.py`) | `openocd-run1.log` to `run3.log` | Port 0: IDR 0x84770001, BASE 0xF0000003, three times the same |

By its name and pyOCD's option list, the option makes pyOCD send one probe packet at a time; that was not checked in pyOCD's code. Where the limit lies between 32 and 256 bytes was not logged.

An access port is the debug block pyOCD talks to; its BASE register says where the chip's list of debug parts (the ROM table) is, and IDR identifies the port. BASE 0xF0000003 has its "entry present" bit set, so pyOCD's check passes and it finds the processor with no extra step. On the LP-MSPM0L1306 the same register reads 0xF0000002 and pyOCD needs a user script: [mspm0l1306/logs/pyocd-base-fixup-2026-12-12](../../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/README.md).

Flash was read after the runs ([`09-g3507-readback-after.log`](../../../mspm0l1306/logs/pyocd-base-fixup-2026-12-12/09-g3507-readback-after.log)); the comparison with the backup is the `check:` line in each run log.

## Not tested

A write (`pyocd load`, `pyocd flash`), a debug session, reset behavior, Linux and Windows. Never run `pyocd unlock` on this chip: it starts a mass erase, and a mass erase that reaches the NONMAIN region can lock an MSPM0 for good (not run here).
