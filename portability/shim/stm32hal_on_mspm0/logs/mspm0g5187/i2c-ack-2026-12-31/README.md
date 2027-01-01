# I2C reads that left the bus stuck, LP-MSPM0G5187, 2026-12-31

Cause: the write before each read set the controller's ACK bit (`CTR.ACK`). `DL_I2CC_startTransfer` does not clear that bit, so the next read acknowledged its last byte and the sensor went on to send another one. When that extra byte starts with a 0 bit, the sensor holds SDA low, no STOP can happen, and every later call times out. A reflash does not free it, because the sensor keeps its power.

Fix: pass `DL_I2CC_ACK_DISABLE` in the write (`stm32_hal_unicomm.inc`). In MSPM0 SDK 2.11.00.07 the comments on the two `DL_I2CC_ACK` values in `dl_unicommi2cc.h` are the reverse of the register header `hw_unicommi2cc.h`. The board behaves as the register header says.

| File | What it shows |
|---|---|
| `selftest-before-run1.log`, `selftest-before-run2.log` | T21 to T23 fail in run 1; in run 2 the bus is still stuck after the reflash |
| `diag-before.log`, `diag-after.log` (`diag.c`) | the same calls before and after the one-word change: a read of register 0xFE at 0x40 times out, then returns D0 07 |
| `partport-before.log`, `partport-after.log` (`partport_main.c`) | the same fault and fix in `portability/parts/port/part_port_mspm0g5187.c` |
| `selftest-after-run1.log` to `-run3.log` | the self-test built with `-DFR_BP_SENSORS` after the fix |

Board: LP-MSPM0G5187 with the BP-BASSENSORSMKII stacked, 100 kHz, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS. In `diag-*.log`, SDA/SCL are read as inputs only in the `recover` lines; on the other lines the pads belong to the I2C block and read 00.
