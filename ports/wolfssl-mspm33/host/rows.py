#!/usr/bin/env python3
"""Write RESULTS-ROWS.csv from the graded runs in logs/ (format of data/results/<board>.csv, see data/README.md).
  python3 ports/wolfssl-mspm33/host/rows.py            -> ports/wolfssl-mspm33/RESULTS-ROWS.csv and RESULTS-ROWS-ED25519.csv
Variants: logs/<name>-run<N>.json for each name in NAMES; size lines from logs/<name>-size.txt (written by build.sh's size.txt, copied by hand into logs/)."""
import csv, glob, json, os, re, statistics, sys

HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.dirname(HERE); L = os.path.join(PORT, "logs")
VER = "5.9.4"
# name -> (mhz, short description for conditions)
NAMES = {
    "c-32": (32, "C code only (SP math in C, no assembly); 32 MHz SYSOSC, no flash wait state"),
    "c-160": (160, "C code only; 160 MHz SYSPLL, 2 flash wait states, code cache on"),
    "asm-32": (32, "SP math for ARM Cortex-M in assembly (WOLFSSL_SP_ARM_CORTEX_M_ASM), the rest C; 32 MHz SYSOSC"),
    "asm-32-armasm": (32, "SP assembly plus wolfSSL's Thumb-2 assembly for AES, SHA, ChaCha, Poly1305 and Curve25519 (inline form); 32 MHz SYSOSC"),
}
COLS = "board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(",")
COMMON = "compiler=ticlang-5.1.1.LTS;sdk=mspm33_sdk_1_04_00_00;own unit; wolfSSL v5.9.4-stable wolfCrypt, TI Arm Clang -O2"

def load(name):
    runs = []
    for f in sorted(glob.glob(os.path.join(L, name + "-run*.json"))):
        r = json.load(open(f)); r["bench"] = {re.sub(r"\s+", " ", k): v for k, v in r["bench"].items()}; runs.append(r)
    return [r for r in runs if r.get("ok")]

def med(v): return statistics.median(v)

def rows_for(name):
    mhz, desc = NAMES[name]; runs = load(name)
    if not runs:
        bad = [json.load(open(f)) for f in sorted(glob.glob(os.path.join(L, name + "-run*.json")))]
        if not bad: return [], []
        first = "GMAC" if all("GMAC" not in r["tests"] or not r["tests"]["GMAC"] for r in bad) else "a test"
        return [["mspm33c321a", "port_host_checks", "wolfcrypt-%s-%s" % (VER, name), "failed", "", "", len(bad), mhz, "%s; %s; wolfcrypt_test stops at the first failing algorithm" % (COMMON, desc), "2026-12-14", "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "the %s test fails in %d of %d runs after %d algorithms pass (test.c line 22679); the image builds and the later algorithms are not tested; cause not isolated (wolfSSL's Thumb-2 inline assembly under TI Arm Clang, or the way it is configured here)" % (first, len(bad), len(bad), bad[0]["pass_count"])]], []
    hz = mhz * 1e6; n = len(runs)
    size = {}
    sf = os.path.join(L, name + "-size.txt")
    if os.path.exists(sf):
        for m in re.finditer(r"(\w+)=(\d+)", open(sf).readline()): size[m.group(1)] = int(m.group(2))
    date = "2026-12-14"; main, pending = [], []
    def add(dst, test, variant, value, cond, src, checked, note, status="measured", hi=""):
        dst.append(["mspm33c321a", test, variant, status, value, hi, n if status != "not_run" else 0, mhz, "%s; %s; %s" % (COMMON, desc, cond), date, src, checked, note])
    v = "wolfcrypt-%s-%s" % (VER, name)
    if size:
        add(main, "port_flash_bytes", v, size["flash_used"], "linker map of the whole image: wolfcrypt_test, benchmark_test, board layer, DriverLib", "ports/wolfssl-mspm33/logs/%s-size.txt" % name, "linker", "of 1,048,576 B; the test file's own vectors are most of it")
        stat = size["ram_used"] - size["stack_bytes"] - size["heap_bytes"]
        add(main, "port_ram_bytes", v + "-static", stat, ".data and .bss of the linker map", "ports/wolfssl-mspm33/logs/%s-size.txt" % name, "linker", "wolfSSL here allocates from the heap (WOLFSSL_SMALL_STACK)")
    hw = [r.get("heap_high_water") for r in runs if r.get("heap_high_water")]
    sw = [r.get("stack_high_water") for r in runs if r.get("stack_high_water")]
    if hw: add(main, "port_ram_bytes", v + "-heap-high-water", int(max(hw)), "heap painted before the tests, scanned after test and benchmark; heap size %d B" % runs[0]["heap_bytes"], "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "highest address malloc handed out, so fragmentation is included; largest of %d runs" % n)
    if sw: add(main, "port_ram_bytes", v + "-stack-high-water", int(max(sw)), "stack painted before the tests, scanned after; stack size %d B" % runs[0]["stack_bytes"], "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "largest of %d runs" % n)
    add(main, "port_host_checks", v, int(med([r["pass_count"] for r in runs])), "wolfcrypt_test lines ending 'test passed!' with no 'failed' line, TRNG check OK, benchmark completed; host/run.py", "ports/wolfssl-mspm33/logs/%s-grade1.txt" % name, "serial", "same count in all %d runs" % n)
    def thr(key): return [r["bench"][key]["kib_s"] for r in runs if key in r["bench"]]
    def ops(key): return [r["bench"][key]["ms_per_op"] for r in runs if key in r["bench"]]
    def cpb(key): k = thr(key); return None if not k else med([hz / (x * 1024.0) for x in k])
    c = cpb("SHA-256")
    if c: add(main, "sha256_cpb", "wolfcrypt-%s-%s-ticlang-o2" % (VER, name), round(c, 2), "wolfCrypt benchmark_test, 1,024-byte blocks over at least 1 s; cycles per byte = CPU Hz / bytes per second; median of %d runs" % n, "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "SHA-256 line of the benchmark; the wolfCrypt self-test checks the digest")
    for key, test_variant, text in (("AES-128-GCM-enc", "gcm128-enc", "AES-128-GCM encrypt"), ("AES-128-CBC-enc", "cbc128-enc", "AES-128-CBC encrypt")):
        c = cpb(key)
        if c: add(main, "aes_sw_cpb", "wolfcrypt-%s-%s-%s-ticlang-o2" % (VER, name, test_variant), round(c, 1), "%s of 1,024-byte blocks over at least 1 s; cycles per byte = CPU Hz / bytes per second; median of %d runs" % (text, n), "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "software tables, no hardware AES; GCM uses the 4-bit table")
    for key, test in (("ECDSA [ SECP256R1] 256 sign", "ecdsa_p256_sign"), ("ECDSA [ SECP256R1] 256 verify", "ecdsa_p256_verify")):
        m = ops(key)
        if m: add(main, test, "wolfcrypt-%s-%s-ticlang-o2" % (VER, name), int(round(med(m) * hz / 1000.0)), "wolfCrypt benchmark_test average over at least 1 s of repeated operations; cycles = ms per op x CPU Hz; median of %d runs" % n, "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "%.2f ms per operation; the self-test checks sign and verify with known keys; includes wolfSSL's hash and DRBG calls in the operation" % med(m))
    for key, test in (("ED 25519 sign", "ed25519_sign"), ("ED 25519 verify", "ed25519_verify")):
        m = ops(key)
        if m: add(pending, test, "wolfcrypt-%s-%s-ticlang-o2" % (VER, name), int(round(med(m) * hz / 1000.0)), "wolfCrypt benchmark_test average over the benchmark's own window; cycles = ms per op x CPU Hz; median of %d runs" % n, "ports/wolfssl-mspm33/logs/%s-run1.txt" % name, "serial", "%.1f ms per operation; 512-byte message" % med(m))
    cl = [r["clock"] for r in runs if r.get("clock") and r["clock"].get("ppm") is not None]
    if cl: add(main, "port_clock_error_ppm", v, int(med([x["ppm"] for x in cl])), "line fit of the device's own seconds (DWT cycle counter at the nominal clock) against the Mac's clock through %d stamps over %.0f s, from the host's arrival times of 'FRL T' lines" % (cl[0]["points"], cl[0]["span_s"]), "ports/wolfssl-mspm33/logs/%s-run1.json" % name, "host-clock", "positive: the board's clock runs fast against the Mac; arrival jitter of tens of ms over %.0f s resolves about 100 ppm" % cl[0]["span_s"])
    return main, pending

def main():
    allm, allp = [], []
    for name in NAMES:
        m, p = rows_for(name); allm += m; allp += p
    for fn, rows in (("RESULTS-ROWS.csv", allm), ("RESULTS-ROWS-ED25519.csv", allp)):
        with open(os.path.join(PORT, fn), "w", newline="") as f:
            w = csv.writer(f); w.writerow(COLS); w.writerows(rows)
        print(fn, len(rows), "rows")

if __name__ == "__main__":
    main()
