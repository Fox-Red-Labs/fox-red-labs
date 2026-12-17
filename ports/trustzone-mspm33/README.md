# Can the LP-MSPM33C321A keep a key in TrustZone's secure world and answer a non-secure program?

Yes. A secure image holds a 32-byte key and exports an HMAC-SHA256 call and a counter through non-secure-callable (NSC) veneers; a non-secure application calls them and prints 23 of 23 checks passing in each of 3 runs. A direct non-secure read of the key takes a SecureFault that the secure handler records and skips past, and a call with a pointer into secure memory is refused. Secure image 5.2 kB of flash, non-secure image 6.1 kB. Everything is set by registers at run time; nothing was written to NONMAIN. **Status: Works**, with limits at the end. TI's SDK has TrustZone examples but none with a key, so this is built on their pattern, not "Vendor example, runs".

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). **SAU** is the Arm unit that marks address ranges secure, non-secure or callable; **GSC** is TI's global security controller; **NSC** is the flash window holding the entry veneers; **HMAC** is a keyed hash. 1 kB = 1,024 B. Checked 2026-12-13 on an Intel Mac, macOS 15.7, MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, CCStudio 21.0.1 (DSLite), probe firmware 3.0.0.43, one LP-MSPM33C321A.

## Three questions about the chip

1. **Does the chip implement the Security Extension?** Yes. The core is a Cortex-M33 with the SAU (`core_cm33.h` lines 1578 to 1660 define the SAU registers; the SDK's own TrustZone examples build with `-D__SAUREGION_PRESENT=1 -mcmse`, `examples/nortos/LP_MSPM33C321A/security/memory_protect/memory_protect_secure/ticlang/makefile` lines 34 and 39; the device header `mspm33c321x.h` does not define `__SAUREGION_PRESENT`, so a build without that flag compiles the SAU setup to nothing). The address split is fixed (IDAU): flash 0x0000_0000 non-secure and 0x1000_0000 secure, SRAM 0x2000_0000 non-secure and 0x3000_0000 secure, peripherals 0x4000_0000 and 0x5000_0000 (`docs/english/security/security_userguide/doc_guide/_sources/doc_guide-srcs/User_Guide.rst.txt` lines 225 to 231). TI adds a Global Security Controller at 0x50046000 (`mspm33c321x.h` line 346, `hw_gsc.h`, `driverlib/dl_gsc.h`) with per-bank flash, SRAM and peripheral attributes and a secure NMI on a violation (User_Guide lines 232 to 255).
2. **Does the SDK ship a TrustZone example or a SysConfig path?** Both. Six pairs sit in `examples/nortos/LP_MSPM33C321A/security/` (`empty`, `gpio_toggle`, `memory_protect`, `peripheral_protect_basic`, `peripheral_protect_dma`, `debug_unlock_L2`), each with a secure and a non-secure half, and SysConfig has a GSC module (`CONFIG_GSC_0`, `secure_sram_size`, `privileged_sram_size`). None holds a key or recovers from a fault: `memory_protect` ends its non-secure fault test in a secure HardFault loop. `debug_unlock_L2_secure` writes boot configuration (the repo's earlier sweep kept it off the board), which this port does not use.
3. **Run-time registers only, or non-volatile boot configuration too?** Run-time registers only for the split. The secure image sets the SAU regions (`partition.h`), GSC registers (`DL_GSC_setVTOR_NS`, `DL_GSC_configureMainFlashSecurity`, SysConfig's SRAM attributes) and the non-secure vector table after every reset. The boot configuration (BCR in NONMAIN at 0x80101800) holds the debug level and the SWD-port enable, not the attribution (User_Guide lines 277 to 320). So no NONMAIN write was needed, and both linker maps show 0 bytes in `BCR_CONFIG` and `BSL_CONFIG` (`logs/secure.map`, `logs/ns.map`).

## The board

| Part | Fact |
|---|---|
| Chip | MSPM33C321A, Cortex-M33 with TrustZone, default clock set-up, 32 MHz (`src/ns.syscfg`, `SYSCTL.forceDefaultClkConfig`; `logs/clock.txt`), 1 MB flash, 256 kB RAM (`mspm33c321a/README.md`) |
| Console | UART UC12, PA10 TX, probe serial port 1 (`/dev/cu.usbmodem<probe serial>1`), 115200 8N1 (`mspm33c321a/AGENTS.md`) |
| Memory split used | Secure flash 0x10000000 to 0x1000F7FF, NSC window 0x1000F800 to 0x1000FFFF, non-secure flash 0x00010000 (alias of 0x10010000), secure SRAM 0x30000000 (64 kB), non-secure SRAM 0x20010000 (64 kB), the same map as TI's `memory_protect` example |
| Hash block | SHAW, a SHA-2 block (SHA-224 and SHA-256 in the SDK examples) at 0x401B4000 non-secure and 0x501B4000 secure; this port computes HMAC-SHA256 in software, so the block is unused here |

## What is here

| Part | File |
|---|---|
| Secure image: SAU and GSC set-up, stack limits, NSC functions, SecureFault handler | `src/secure_main.c`, `src/secure.syscfg` |
| HMAC-SHA256 written for this port | `src/sha256.c`, `src/sha256.h` |
| Non-secure application and its checks | `src/ns_main.c`, `src/ns.syscfg` |
| Shared types | `src/tz_api.h` |
| Test key and expected tags (made at build time; the key is public) | `host/keygen.py` |
| Build | `build.sh` (copies TI's startup, linker and partition files from the SDK example at build time) |
| Capture and grading | `host/run.py` |
| Logs | `logs/` |

## Ten-minute path

1. Back up the flash (commands in `mspm33c321a/AGENTS.md`). Bench, terminal.
2. Build: `ports/trustzone-mspm33/build.sh`. You should see `built .../secure.out and .../ns.out` and `key not in ns.out`.
3. Flash both images in one DSLite call, `DSLite flash -c mspm33c321a/MSPM33C321A_<probe serial>.ccxml -e -f -v out-tz/secure.out out-tz/ns.out`, until you see `Program verification successful`.
4. Run: `python3 ports/trustzone-mspm33/host/run.py --port /dev/cu.usbmodem<probe serial>1 --probe <probe serial> --log run.log` (pyserial needed). You should see `RUN OK`; the grader printed `RUN OK in 0.0 s` (`logs/grade.log`).

## One-command build

`ports/trustzone-mspm33/build.sh` builds both images and checks the maps for NONMAIN use and the non-secure image for the key. It never touches a board.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Checks passed | 23 of 23 in each of 3 runs (images flashed twice, `logs/flash-1.log`, `logs/flash-2.log`) | host grader also recomputes all 5 printed HMAC tags from the key: 5 of 5 | measured | `logs/run1.log` to `run3.log`, `logs/grade.log` |
| Direct non-secure reads of the key | 3 of 3 take a SecureFault (SFSR 0x48: AUVIOL and SFARVALID, SFAR equals the address), the load returns the sentinel, the program continues | secure flash, secure SRAM copy, secure flash through the non-secure alias | measured | `logs/run1.log` lines CHK 09 to 11 |
| Refused calls | 6 of 6 rejected with no fault, nothing written | pointer into secure flash and SRAM, secure output buffer, two straddling buffers, length over 1,024 | measured | `logs/run1.log` CHK 13 to 20 |
| Attack: branch to a secure non-gateway address | refused and halted, one fixed line, no secure byte | graded by the host in 3 of 3 runs | measured | `logs/run1.log` last line |
| Stack limits | MSPLIM and PSPLIM, secure 0x3000F800 and non-secure 0x2001F000, read back equal | 2 kB and 4 kB stacks | measured | `logs/run1.log` CHK 21, 22 |
| Secure image flash | 5.2 kB (veneers 40 bytes, of the 2 kB NSC window) | `-Os` | measured | `logs/size.txt`, `logs/secure.map` (veneers) |
| Non-secure image flash | 6.1 kB | `-Os`, UART DriverLib | measured | `logs/size.txt` |
| RAM | secure 2.1 kB (2.0 kB of it stack), non-secure 5.0 kB (4.0 kB of it stack) | linker maps | measured | `logs/size.txt` |

## What the SecureFault handler refuses

It skips the faulting load and resumes only when SFSR shows a plain data-access violation (AUVIOL set, INVEP and INVTRAN clear) and the stacked PC is non-secure memory the caller could read itself. Otherwise it prints one fixed line, `SECURE FAULT refused: halt`, and stops. The attack, a non-secure branch to a secure address that is not a gateway, is now the last test (`logs/run1.log`, last line).

## What broke

- The secure image defines its own `HardFault_Handler`, which stops the core with state kept for a debugger (`src/secure_main.c` line 76).
- SysConfig for a one-pin GPIO group names the macros `LED_GRP_PORT` and `LED_GRP_<pin>_PIN`, not `<group>_<pin>_PORT`.
- `tools/preflight_image.py` refuses a non-secure image unless its memory record holds the non-secure addresses 0x00010000 and 0x20010000. The record now holds both aliases with their source, and both images pass (`logs/preflight-2026-12-13.log`). If it refuses an image, fix the record or the image and run the check again; never flash past a refusal.

## If you see this

- `SECURE FAULT refused: halt` then silence: the secure handler refused a fault that is not a plain data-access violation; reset the board (`xds110reset -s <probe serial> -a toggle -d 200`).
- A non-secure read of secure memory hangs the secure image in a loop: the SecureFault is not enabled; `src/secure_main.c` line 132 sets `SECUREFAULTENA`.

More in `FAQ.md`.

## Limits

- Not tested: the GSC path (an address the SAU calls non-secure and the GSC calls secure; TI's text says it raises a secure NMI), a 16-bit faulting instruction (the three faults were one 32-bit `ldr.w`), interrupts during a secure call, and any lifecycle or debug-lock feature.
- The test key is public (`host/keygen.py`) and sits in the secure image's flash. A debugger at the default debug level (L0) can read it: TrustZone does not stop a debugger (User_Guide lines 277 to 290).
- `tz_test_addrs` hands the key's address to the non-secure side so it can attack it; a real design would not.

## Where these facts come from

Machine and tools as in the Terms line. Logs: `logs/run1.log` to `run3.log`, `logs/flash-1.log`, `logs/flash-2.log`, `logs/grade.log`, `logs/secure.map`, `logs/ns.map`, `logs/size.txt`. Expectation written first: `EXPECTATION.txt`. Board notes: `mspm33c321a/AGENTS.md`, `mspm33c321a/FAQ.md`. TI documents: MSPM33 SDK 1.04.00.00 Security User Guide (in the SDK `docs/`), Arm Cortex-M33 TRM and the Armv8-M Architecture Reference Manual (Arm DDI 0553).

Board restore: main flash (1 MB), data flash and the boot configuration area were read back after the work and have the same sha256 as the backup (`logs/restore-readback.log`).
