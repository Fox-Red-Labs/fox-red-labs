# CANopenNode on the LAUNCHXL-F2800137: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the run it comes from. Checked 2026-12-13.

### The build stops with `error #20: identifier "uint8_t" is undefined`. What now?

cl2000's `<stdint.h>` has no 8-bit types. Put `typedef unsigned char uint8_t;` (16 bits wide, holding 0 to 255) in the stack's target header (`board/CO_driver_target.h`), and keep that header out of files that include driverlib, which defines its own `uint8_t`: `error: invalid redeclaration of type name "uint8_t"` means they met. The build then links (`logs/build-warnings.txt`).

### The image stops at start-up and prints `FAIL CO_CANopenInit -12 info=1014`.

That is CANopenNode running unpatched: a length check against `sizeof(uint32_t)` sees 2 where it expects 4 octets. Build with the patch (`bash build.sh`, not `NOPATCH=1`) (`logs/control-unpatched.txt`).

### SDO or heartbeat works but a PDO mapping is refused, and an emergency `0x8200` with bit `0x1A` appears.

A cast to `uint8_t` did not cut the mapping word to 8 bits, so the sub-index came out as 0x0400. Mask with `& 0xFFU` where the stack takes `(uint8_t)(map >> 8)`; the patch does it in `CO_PDO.c` (`logs/dev-before-sub-index-mask.txt`).

### The node goes to pre-operational right after boot, or after an NMT command, and the TPDO stops. Emergency `0x8110`.

The stack saw a transmit buffer overflow: it reused a buffer that was still waiting for the one DCAN transmit mailbox. Keep a frame ring in front of the mailbox (`board/CO_driver.c`, `txqPush`); the error register's communication bit (0x10) is the sign (`logs/dev-before-tx-ring.txt`).

### My own check that compares random octets fails, although the transfer reports no error.

`(uint8_t)(x >> 8)` keeps 16 bits on this chip, so test data above 255 went out masked and came back different. Mask with `& 0xFFU` (`logs/dev-test-cast-200-octet.txt`).

### `CO_getUint32` or an abort code or emergency code comes out wrong, though the code looks right.

`CO_getUint16/32` and `CO_setUint16/32` copy with `memmove(..., sizeof(value))`, which is 1 or 2 words here, not 2 or 4 octets. Rewrite them octet by octet (`patches/c28x.patch`, `CO_driver.h`).

### An SDO read or PDO of a 16 or 32 bit object returns the wrong bytes.

A native `uint32_t` is two words, but the SDO server and PDOs move one octet per word. Pack and unpack at the object dictionary boundary (`patches/c28x.patch`, `CO_ODinterface.c`); `logs/run1.txt` check "1000 SDO expedited write+read pairs".

### A PDO event timer is wrong, or `eventTime * 1000U` looks short.

`uint16_t * 1000U` is computed in 16 bits. Cast to `uint32_t` first (`CO_PDO.c`, 2 sites in `patches/c28x.patch`). No run triggers it; the event time is 0 here.

### `float64_t` is 64 bits under EABI, 32 bits under the COFF ABI.

cl2000's `double` is 64 bits under `--abi=eabi`, which this port builds with, so `float64_t` is a true 64-bit float. Under `--abi=coffabi` it is 32 bits and the same type as `float32_t` (compile probe, `ports/unity-c2000/logs/compile-probes.txt`). If you build for the COFF ABI, keep 64-bit floats out of the dictionary. No 64-bit float is in this dictionary, so no run uses one.

### Printed numbers are shifted or wrong after a 32-bit value goes through `%d`.

A printf that reads `int` as 16 bits shifts every later argument. Pass every argument as `unsigned long` or `long`, as `board/main.c` does (`logs/run1.txt` prints all numbers right).

### I wrote the flash and the old image (or nothing) still runs, or no lines arrive on the serial port.

The chip does not start a new image until it is reset after the write, and the port must be open before the reset. Use `bash flash_run.sh <log>`: it flashes, compares the read-back, opens the port, resets through the probe and records. The reset script took 3.5 to 6.3 s in the logs (`logs/run1.txt` header line).

### `python3 -I host/capture.py` says `No module named 'serial'`.

pyserial is not installed for that Python. `flash_run.sh` uses `/usr/bin/python3`; set `PY=<python with pyserial>` for another (`logs/run1.txt` was captured that way).

### Where is the backup, and how do I put the board back?

Read the flash twice with `c2000-launchpad/tools/c2kbackup.js` under `tools/frl/lock.py`; the two files must hash the same. Restore with `c2kflashback.js <backup> <readback>` and `cmp` the two. `frl backup --board f2800137` failed on this Mac with `FRL-E006 ... Module Closed`; the scripting-runner call worked (`logs/flash-and-backup.txt`, `logs/restore.txt`). The failure did not repeat: later the same day `frl backup --board f2800137 --probe <probe serial>` read the flash twice and gave the same hash as the script (338feba16c599500). If `frl backup` fails once with `Module Closed`, run it again with `--probe` before using the script.

### The line `IDLE ... nmt=127` after the result: is the node broken?

No. The last checks raise and clear an emergency; with the error-to-pre-operational setting the node stays in pre-operational. Send an NMT start command if you want it operational again (`logs/run1.txt`, last lines).

### Can I run this on a bus?

Not tried. The loopback needs no pins; a bus needs the pins muxed, a second node and termination (README, "What a real two-node bus needs").
