# ECDSA sign uses the PKA, ECDH does not: LP-MSPM33C321A

ECDSA P-256 sign in TI's crypto library needs the PKA (public-key accelerator) block; the ECDH shared-secret call and key generation run with the block's power disabled before the call. Status: **runs**. With the PKA's power disabled before the call, ECDSA sign returns status 0x34 (`CRYPTO_EC_STAT_ECDSA_SIGN_PKA_ERROR`, the name the SDK header `ec.h` prints) after 2.1k cycles in 3 of 3 runs, against 5.21M cycles (162.9 ms) and status OK with it on. ECDH returns OK in 4.50M cycles with equal shared secrets in 3 of 3 runs, with the PKA on and with its power disabled before the call. The sign row and the ECDH row are different operations, so no PKA saving follows from them.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). **ECDSA** signs with an elliptic curve; **ECDH** derives a shared secret; **DWT counter** is the Arm core's built-in cycle counter; **SysConfig** is TI's tool that writes the chip's setup code; **DriverLib** is TI's peripheral driver library. 1 kB = 1,024 bytes. Checked 2026-12-14 on macOS 26.5.1 (arm64) with MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS at `-O2` (`logs/tool-versions.txt`), one LP-MSPM33C321A at its 32 MHz default clock.

## What was measured

| What | Number | Conditions | Source |
|---|---|---|---|
| ECDSA P-256 sign, PKA on | 5.21M cycles (162.9 ms), status OK | TI's `ec_ecdsa_p256_sign` example, DWT counter around the call; same in 3 of 3 runs | `logs/sign-on-run1.txt` to `run3.txt` (word 2 of `xr`) |
| ECDSA P-256 sign, PKA power disabled before the call | status 0x34 after 2.1k cycles | same program plus one added line; 3 of 3 | `logs/sign-off-run1.txt` to `run3.txt` |
| ECDH P-256 shared secret, PKA on | 4.50M cycles, both secrets equal | the lab's ECDH program on the same scaffold; 3 loads | `logs/ecdh-on-run1.txt` to `run3.txt` |
| ECDH P-256, PKA power disabled before the call | 4.50M cycles, status OK, both secrets equal | same program plus the added line; 3 of 3, identical to PKA on | `logs/ecdh-off-run1.txt` to `run3.txt` |
| PKA calls inside the library's curve objects | `ECCHW.o` (holds ECDSA sign and verify) leaves 17 DriverLib PKA calls undefined; `ECCSW.o` (holds ECDH and key generation) leaves 0 | symbol table of `cryptolib.a` | `logs/library-symbols.txt` (first two lines) |

## Steps

Build one of the four programs (no probe needed), then flash and read the `xr` result struct in RAM:

```
bash ports/pka-usage-mspm33/build.sh sign off
bash ports/pka-usage-mspm33/host/run_all.sh <probe serial> <build dir>
```

The only change for the "off" builds is this line added after `SYSCFG_DL_init();`:

```
DL_Common_updateReg(&PKA->GPRCM.PWREN, (PKA_PWREN_KEY_UNLOCK_W | PKA_PWREN_ENABLE_DISABLE), (PKA_PWREN_KEY_MASK | PKA_PWREN_ENABLE_MASK));
```

Back up the board first (`logs/backup.txt`). Afterwards `frl restore` writes the backup back, and main flash and the NONMAIN area (the flash area holding the chip's boot settings) read back equal to it (`logs/restore.txt`).

## What this does not show

- The kept logs record the result struct only. They do not read the PKA's power register back, so they do not show the block stayed off during the ECDH runs; they show the result of the call after the line above ran. The 0x34 result in the sign run is the only sign that the line has an effect.
- The SDK header gives the enum name for 0x34 and nothing more; the cause is read from the power-disabling line.
- ECDSA verify sits in the same object as sign (symbol table) but was not run.
- No software ECDSA and no PKA ECDH was timed, so no speed-up ratio is claimed.
- The cycle counts repeat exactly because nothing else runs on the chip.
- No security claim: the runs show which library call fails without the PKA's power, not that any key is protected.

## FAQ

**`Crypto_ECDSA_P256_sign` returns 0x34 at once. Why?** The PKA block is not powered. In this port the cause is the added power line; see `logs/sign-off-run1.txt`. Suspected, not run: an example whose SysConfig lacks the PKA module gives the same status.

## Next

Time a software ECDSA built from `ECCSW_ECDSASign` (not declared in the SDK headers) to get a like-for-like saving.

Files: `build.sh`, `host/run_all.sh`, `host/library_symbols.sh`, `EXPECTATION.txt`, `PORT-ENTRY.json`, `RESULTS-ROWS.csv`, `BOARD-DOC-LINES.md`, `logs/`.
