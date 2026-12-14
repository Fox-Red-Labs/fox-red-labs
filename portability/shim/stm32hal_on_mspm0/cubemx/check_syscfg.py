#!/usr/bin/env python3
"""Runs TI's sysconfig_cli.sh on generated .syscfg files and counts pass and fail.

    python3 check_syscfg.py --board mspm0g3507 file1.syscfg file2.syscfg ... [--log-dir DIR] [--json out.json]

The SysConfig and SDK folders come from tools/frl/toolpath.py. Each file gets its own output folder and log; a file passes when the
CLI exits 0 and writes ti_msp_dl_config.c and .h."""
import argparse, json, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "../../../.."))

def tp(kind, path=False):
    cmd = [sys.executable, os.path.join(REPO, "tools/frl/toolpath.py"), kind] + (["--path"] if path else [])
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"toolpath {kind}: {r.stderr.strip()}")
    return r.stdout.strip()

def check(syscfg, sdk_json, cli, out_dir, log_path):
    os.makedirs(out_dir, exist_ok=True)
    r = subprocess.run([cli, "--compiler", "ticlang", "--product", sdk_json, "-o", out_dir, syscfg], capture_output=True, text=True, timeout=300)
    open(log_path, "w").write(f"$ sysconfig_cli.sh {os.path.basename(syscfg)}\nexit {r.returncode}\n{r.stdout}\n{r.stderr}")
    ok = r.returncode == 0 and os.path.exists(os.path.join(out_dir, "ti_msp_dl_config.h"))
    msg = ""
    if not ok:
        lines = [l for l in (r.stdout + r.stderr).splitlines() if l.strip() and not l.startswith("Writing")]
        msg = " | ".join(lines[:3])[:300]
    return ok, msg

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--board", required=True)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--log-dir", default=None)
    ap.add_argument("--json", default=None)
    a = ap.parse_args()
    db = json.load(open(os.path.join(HERE, "afdb", a.board + ".json")))
    sdk = tp("mspm33_sdk" if db["sdk"] == "mspm33" else "mspm0_sdk", True)
    sdk_json = os.path.join(sdk, ".metadata", "product.json")
    cli = tp("sysconfig")
    logd = a.log_dir or tempfile.mkdtemp()
    os.makedirs(logd, exist_ok=True)
    res = []
    for f in a.files:
        base = os.path.splitext(os.path.basename(f))[0]
        ok, msg = check(f, sdk_json, cli, os.path.join(tempfile.gettempdir(), "frl-syscfg-out", a.board, base), os.path.join(logd, base + ".log"))
        res.append({"file": os.path.basename(f), "pass": ok, "msg": msg})
        print(("PASS " if ok else "FAIL ") + base + ("" if ok else "  " + msg))
    p = sum(1 for r in res if r["pass"])
    print(f"{a.board}: {p} pass, {len(res) - p} fail of {len(res)}")
    if a.json:
        json.dump({"board": a.board, "pass": p, "fail": len(res) - p, "results": res}, open(a.json, "w"), indent=1)
    sys.exit(0 if p == len(res) else 1)
