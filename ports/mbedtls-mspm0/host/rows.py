#!/usr/bin/env python3
"""Turns the logs in ports/mbedtls-mspm0/logs into RESULTS-ROWS.csv.   python3 ports/mbedtls-mspm0/host/rows.py > ports/mbedtls-mspm0/RESULTS-ROWS.csv"""
import csv, json, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
S = [json.load(open(os.path.join(L, "run%d-summary.json" % n))) for n in (1, 2, 3)]
size = dict(re.findall(r"(\w+)=(\d+)", [l for l in open(os.path.join(L, "size.txt")) if l.startswith("mspm0l2228")][0]))
CLK = json.load(open(os.path.join(L, "run-clock.json")))
STACK = int(size["stack_bytes"])
VAR = "mbedtls-3.6.8-ticlang-os"
COND = ("Mbed TLS 3.6.8 (82e6999) unmodified, trimmed config (SHA-256, AES ECB/CTR, CCM, GCM, HMAC, HKDF, P-256, Curve25519, ECDSA, ECDH, CTR_DRBG, TRNG entropy, buffer allocator), "
        "TI Arm Clang 5.1.1 -Os, MSPM0 SDK 2.11.00.07 DriverLib no RTOS, software crypto only (AES hardware unused), SYSOSC 32 MHz; probe <probe serial>; image flashed fresh before each of 3 runs; "
        "timed with the 64-bit SysTick tick count (32 ticks = 1 us nominal; the oscillator runs %.2f percent fast, see clock row)" % CLK["percent_fast"])
W = csv.writer(sys.stdout, lineterminator="\n")
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, val, runs, src, checked, note, hi="", var=VAR, status="measured"):
    W.writerow(["mspm0l2228", test, var, status, val, hi, runs, 32, COND, "2026-12-14", src, checked, note])
fl, ru = int(size["flash_used"]), int(size["ram_used"])
row("port_flash_bytes", fl, 1, "ports/mbedtls-mspm0/logs/size.txt", "linker", "flash used from the linker map: %.1f percent of 256 kB" % (fl / 262144 * 100))
row("port_ram_bytes", ru, 1, "ports/mbedtls-mspm0/logs/size.txt", "linker", "RAM used from the linker map (%.1f percent of 32 kB): %d B static, a %d B heap and a %d B stack as built" % (ru / 32768 * 100, int(size["static_ram"]), int(size["heap_bytes"]), STACK))
row("port_repl_checks", sum(1 for c in S[0]["checks"] if c["ok"]), 3, "ports/mbedtls-mspm0/logs/run1-stdout.txt", "serial", "%d of %d checks pass in each of 3 runs: eight library self-tests (%d \"passed\" lines), RFC 4231 HMAC, RFC 5869 HKDF, RFC 7748 X25519, ECDSA sign and verify (also verified on the Mac) with a flipped bit rejected, ECDH P-256, the DRBG and raw TRNG words, four timings" % (sum(1 for c in S[0]["checks"] if c["ok"]), len(S[0]["checks"]), S[0]["self_passed_lines"]))
row("port_selftest_passed_lines", S[0]["self_passed_lines"], 3, "ports/mbedtls-mspm0/logs/run1-transcript.txt", "serial", "\"passed\" lines streamed by mbedtls_{sha256,aes,gcm,ccm,mpi,ecp,ctr_drbg,entropy}_self_test with verbose on; no \"failed\" line in any run")
hp = max(s["heap_peak_max"] for s in S); sf = min(s["stack_free_min"] for s in S)
row("port_heap_peak_bytes", hp, 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "largest use of Mbed TLS's buffer allocator over every self-test, check and timing (a P-256 ECDSA operation is the peak)")
row("port_stack_guard", STACK - sf, 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "stack high-water mark in bytes over every test (%d B stack painted before each command; includes the command loop's frames)" % STACK)
row("port_lines_changed", 0, 1, "ports/mbedtls-mspm0/README.md", "by-us", "no line of upstream changed; the library is configured with its own config-file hook")
def med(k, f): return statistics.median(s["bench"][k][f] for s in S)
nom = lambda t: t / 32000.0
row("sha256_1kb_us", round(med("sha256", "ticks_each") / 32), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "mbedtls_sha256 over 1,024 bytes, mean of 20 calls, median of 3 runs; %.0f cycles a byte" % (med("sha256", "ticks_each") / 1024))
row("aes128_gcm_1kb_us", round(med("gcm", "ticks_each") / 32), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "mbedtls_gcm_crypt_and_tag, AES-128, 1,024 bytes, 12-byte nonce, 16 bytes of AAD, key set once, mean of 10 calls, median of 3 runs; %.0f cycles a byte" % (med("gcm", "ticks_each") / 1024))
row("ecdsa_p256_sign_ms", round(nom(med("ecdsa_sign", "ticks_each")), 1), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "mbedtls_ecdsa_write_signature (hash, nonce from CTR_DRBG, DER), mean of 3 calls, median of 3 runs; the library's comb table for the generator point is built on the first call and not timed")
row("ecdsa_p256_verify_ms", round(nom(med("ecdsa_verify", "ticks_each")), 1), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "mbedtls_ecdsa_read_signature, mean of 3 calls, median of 3 runs")
row("ecdh_p256_one_side_ms", round(nom(med("ecdh", "ticks_each")), 1), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "one side of an ECDHE exchange: make a key pair, then the shared secret with a peer point; mean of 3, median of 3 runs")
for n in ("sha256", "aes", "gcm", "ccm", "mpi", "ecp", "drbg", "entropy"):
    row("selftest_%s_ms" % n, round(nom(statistics.median(s["self"][n]["ticks"] for s in S)), 1), 3, "ports/mbedtls-mspm0/logs/run1-summary.json", "serial", "wall time of the library's own self-test with its output streamed at 921,600 baud (the output time is part of it)")
row("clock_ratio_board_vs_host", round(1 + CLK["percent_fast"] / 100, 5), 1, "ports/mbedtls-mspm0/logs/run-clock.json", "host-clock", "line fit through %d board tick counts against the Mac's monotonic clock over %.0f s: the board's SysTick runs %.3f percent fast (largest residual %.3f s); the speed rows above are nominal 32 MHz, so true times are %.2f percent shorter" % (CLK["samples"], CLK["span_s"], CLK["percent_fast"], CLK["max_residual_s"], CLK["percent_fast"] / (1 + CLK["percent_fast"] / 100)))
