# What should an assistant know before porting CANopenNode (or any 8-bit-char stack) to the LAUNCHXL-F2800137?

Short answer: on this chip `char`, `short` and `int` are all 16 bits and `sizeof` counts 16-bit words, so a stack that moves "bytes" with `memcpy(&value, buf, sizeof(value))` or casts to `uint8_t` to cut a value to 8 bits breaks without any compiler warning. Every line below comes from a run of the port in this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with cl2000 25.11.1.LTS, C2000Ware 26.02.00.00 LTS, CCStudio 21.0.1.

## Do this

- Build with `bash build.sh`; it patches a copy of `third-party/canopennode` and leaves the original alone (`logs/size.txt`, `logs/build-warnings.txt`).
- Write the image with `c2000-launchpad/tools/c2kflashback.js` under `tools/frl/lock.py`, compare the read-back with `cmp`, and reset before reading serial; the chip keeps the old image until reset (`logs/flash-and-backup.txt`, `logs/run1.txt`).
- Hold the serial port open before the reset with `host/capture.py`; the first line arrives about 0.3 s after the reset script returns (`logs/run1.txt`).
- Use DCAN (`can.h`) for CAN on this chip; the driverlib folder has no MCAN driver (`README.md`, "Which CAN block").
- Turn on loopback with `CAN_enableTestMode(CANA_BASE, CAN_TEST_LBACK | CAN_TEST_SILENT)` and mux no CAN pin; frames come back with no transceiver and no acknowledge (`logs/run1.txt`, 23 checks).

## 16-bit char, what broke and the fix

- `<stdint.h>` has no `uint8_t`; define `typedef unsigned char uint8_t;` in the stack's target header, and keep that header out of any file that includes driverlib, whose `hw_types.h` defines its own (`board/CO_driver_target.h`, `logs/build-warnings.txt`).
- `memmove(&v, buf, sizeof(v))` for a 16 or 32 bit `v` copies 1 or 2 words, not 2 or 4 octets; write the octets with shifts and `& 0xFF` (`patches/c28x.patch`, `CO_driver.h`; without it the image stops at `CO_CANopenInit -12`, `logs/control-unpatched.txt`).
- `sizeof(uint32_t)` is 2; a length check against it must say 4 (`logs/control-unpatched.txt`, info `1014` is the emergency COB-ID object).
- A native `uint32_t` is two words; a CANopen frame or SDO buffer holds four octets in four words. Convert at the object dictionary boundary (`patches/c28x.patch`, `CO_ODinterface.c`; `logs/run1.txt` check "1000 SDO expedited write+read pairs").
- `(uint8_t)(map >> 8)` keeps 16 bits: the PDO mapping word 0x20040020 gave sub-index 0x0400 and the RPDO was refused with emergency `0x8200` bit `0x1A` (`logs/dev-before-sub-index-mask.txt`). Mask with `& 0xFFU`.
- Mask every octet to 8 bits where it leaves the CPU (the driver does it in `sendBuffer` and `hw_can_send`), and at every `(uint8_t)` of a value that can be wider than 8 bits, in test code too (`logs/dev-test-cast-200-octet.txt`: the 200 octet check failed on random octets above 255).
- `uint16_t * 1000U` is computed in 16 bits; cast to `uint32_t` first. Found by search in `CO_PDO.c` (2 sites); no run triggers it (`patches/c28x.patch`).
- Pass every `printf` argument as `unsigned long` or `long`; a 16-bit `int` read as 32 bits shifts the arguments after it (`board/main.c`, `logs/run1.txt` prints all numbers right).
- `double` is 64 bits under `--abi=eabi` (this build) and 32 bits under `--abi=coffabi` (`ports/unity-c2000/logs/compile-probes.txt`); no 64-bit float object has run.

## DCAN driver facts

- One transmit mailbox needs a software ring in front of it; without one a heartbeat queued behind an NMT frame is flagged as a transmit overflow, which sets the communication bit of the error register and leaves the node in pre-operational (`logs/dev-before-tx-ring.txt`, `SEND` lines).
- After `CAN_sendMessage` wait for the `IF1CMD.BUSY` bit to clear; until then `TXRQ` still reads free (`board/hw.c`; the fix went in with the ring, no separate log).
- Receive mailboxes 1 to 23 as a FIFO block (flag `CAN_MSG_OBJ_FIFO`), mailbox 24 closes it, ID mask 0 with `CAN_MSG_OBJ_USE_ID_FILTER`; read in ascending order with `CAN_readMessageWithID`, DLC from `IF2MCTL` (`logs/run1.txt`, 40 TPDOs and 1,000 SDO pairs received intact).
- Bit rate: `CAN_setBitRate(CANA_BASE, 120000000, 500000, 20)`, the C2000Ware example's call; the 500 kbit/s rate itself was not measured at a pin, only through the heartbeat and SDO timing (`logs/run1.txt`).

## Numbers an assistant may quote

- 23 of 23 checks, 3 resets (`logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt`).
- Flash 20,384 words (39.8 kB), RAM 7,384 words (14.4 kB with a 4 kB stack reserve) (`logs/size.txt`).
- SDO expedited 614 us read, 615 us write; 200 octet segmented read 17.8 ms; heartbeat 250.0 ms (`logs/run1.txt`).
- The board was restored to the flash it held before, read back equal (`logs/restore.txt`).
