# DLMS/COSEM meter server on STM32 HAL calls, for MSPM0

An electricity-meter server for DLMS/COSEM (IEC 62056) that talks HDLC over a UART, keeps time through `HAL_RTC_GetTime/GetDate/SetTime/SetDate`, keeps its load profile in a wear-levelled flash log through `HAL_FLASH_Unlock/Program/Lock` and `HAL_FLASHEx_Erase`, and runs unchanged on a Mac (a small file of the same HAL names) and on MSPM0 through the stm32hal_on_mspm0 layer.

**Proved on the host, built for three boards, not yet run on one.** A native build on a pseudo-terminal passed 52 of 52 checks in each of 3 runs (`logs/host-run1.log` to `host-run3.log`) against Gurux's Python client (gurux-dlms 1.0.204): the three association levels with their refusals (wrong password, wrong keys, plain request), clock read and write, the energy register and the load profile (whole and by entry, many HDLC frames, plain and encrypted), the access rules below, the provisioned-keys build with blank and written key pages, and a restart that keeps the register, the profile and a forward-only invocation counter. The flash log has its own 11 checks (`logs/store.log`). Expectations: `EXPECTATION.txt`.

Builds (TI Arm Clang 5.1.1.LTS, `-Os`, MSPM0 SDK 2.11.00.07), provisioned build: flash 94.3 kB on G3507, 94.7 kB on G5187, 95.7 kB on L2228; RAM 7.1, 6.8 and 6.9 kB static plus a 512 byte stack; host heap peak 1.1 kB of 3 kB (`logs/size-*.txt`). The L2228 image used L2228 board support that is not on main yet. Run plan for a board: `RUN-PLAN.md`.

Terms: [vocab](../../docs/vocab.md). **DLMS/COSEM**: the metering protocol family. **HDLC**: the framing. **GMAC**: the authentication tag of AES-GCM. Checked 2026-12-08.

## License, plainly

The stack is Gurux GuruxDLMS.c at commit `13f73e9` (GPL-2.0-only, or the vendor's commercial license per its file headers). It is never copied here: `fetch.sh` clones it into a scratch folder. The port layer and meter code in this folder are our own text. A binary that links the stack is a GPL-2.0 work: a reader who builds and shares such an image must offer its source under GPL-2.0, and one who wants a closed image needs the vendor's commercial license. The Python client is also GPL-2.0 and is only used as a test tool.

## Two builds, and who may read what

- **Provisioned build (the default).** Block key, authentication key and the low-level secret are read at start from a 64-byte record in the flash page before the log (0x1EC00 on a 128 kB part; layout in `src/meter_port.h`), written once by `tools/provision_keys.py` (to a host image, a raw file, or an Intel HEX merged into a board image; flash the merged file with `frl flash`). While the page is blank the LOW and HIGH associations are off (the meter does not answer them) and it sends `METER keys blank: ...` on the link at start. `--random` makes fresh keys and prints them once.
- **Demo build** (`DEMO=1 build_mspm0.sh`, `-DMETER_DEMO_KEYS`): the public DLMS test values (block key 000102..0F, authentication key D0D1..DF, password `Gurux`). They are published in the stack's examples: never fit them to a real meter. The host test and the Gurux client test on a board use this build.
- Access: attribute 7 (the secret) of every association is unreadable at every level. The public association (no authentication) sees only the logical device name, the clock and itself; the energy register and the load profile need LOW or HIGH.

## Use

```text
bash run_host_tests.sh                       build, then 3 proofs on the Mac (installs the client into a venv)
BOARD=mspm0g5187 bash build_mspm0.sh [s]     image; s = load profile period in seconds (default 900)
```

## What is here

- `src/meter_app.c`: object model (clock, logical device name, energy register, load profile, HDLC setup, three associations, security setup), the stack's callbacks, `meter_poll`. A constant simulated load stands in for a metrology front end.
- `src/meter_store.c`: the flash log. `src/meter_heap.c`: a fixed arena for the stack's allocations. `src/meter_port.h`: the one file that knows where the ST names come from.
- `host/`, `board/`, `tools/provision_keys.py`, `stack_config.sh` (the `DLMS_IGNORE_*` switches; the host runs the same set).

## Limits and traps

- AES-GCM is the stack's own software code. The hardware accelerators are not used (no `HAL_CRYP` mapping yet).
- Reading the profile by range is not supported; by entry is.
- The stack turns date-times into epoch with `mktime`, so a host with a time zone shifts a written clock; the host build sets `TZ=UTC`. A target has no zone.
- The server's block-transfer index counts from 0 and ends when start equals end (this version of the stack); older examples count from 1.
