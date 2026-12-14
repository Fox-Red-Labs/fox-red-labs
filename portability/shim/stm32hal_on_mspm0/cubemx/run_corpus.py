#!/usr/bin/env python3
"""Converts every .ioc under a folder for one or more boards, counts full, partial and none, ranks the reasons, and
optionally runs SysConfig on a diverse sample of the generated scripts.

    python3 run_corpus.py --corpus <folder of .ioc files> --boards mspm0g3507,mspm0l1306 --out <folder> [--sample 12] [--check-all]

Writes <out>/<board>/summary.json and summary.md; with --sample, also <out>/<board>/sample/<n>/<name>.syscfg and the SysConfig logs."""
import argparse, collections, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ioc2ti, check_syscfg

def find_iocs(root):
    out = []
    for d, _, fs in os.walk(root):
        out += [os.path.join(d, f) for f in fs if f.endswith(".ioc")]
    return sorted(out)

def signature(res):
    return tuple(sorted({m["ti_fn"].split(".")[0].rstrip("0123456789_") for m in res["mapped"]}))

def run_board(files, board, out, sample, check_all):
    stats = collections.Counter()
    reasons = collections.Counter()
    reason_files = collections.defaultdict(set)
    rows = []
    errors = []
    sig_seen = collections.defaultdict(list)
    for f in files:
        try:
            res, syscfg, header, report = ioc2ti.convert(f, board, None, write=False)
        except Exception as e:                       # a crash is a result too
            errors.append((os.path.basename(f), repr(e)))
            stats["error"] += 1
            continue
        stats[res["status"]] += 1
        for u in res["unmapped"]:
            key = u["code"]
            reasons[key] += 1
            reason_files[key].add(os.path.basename(f))
        rows.append({"file": os.path.relpath(f, os.path.commonpath(files)) if len(files) > 1 else os.path.basename(f),
                     "status": res["status"], "mapped": len(res["mapped"]), "unmapped": len(res["unmapped"]),
                     "unmapped_codes": sorted({u["code"] for u in res["unmapped"]})})
        if res["mapped"]:
            sig_seen[(signature(res), res["status"] == "full")].append(f)
    n = len(files)
    summary = {"board": board, "files": n, "status": dict(stats), "reasons": [[k, v, len(reason_files[k])] for k, v in reasons.most_common()],
               "errors": errors, "rows": rows}
    bd = os.path.join(out, board)
    os.makedirs(bd, exist_ok=True)
    # sample: one file per distinct set of peripheral kinds, full ones first, then fill up
    picks = []
    if sample:
        keys = sorted(sig_seen, key=lambda k: (-len(k[0]), not k[1]))
        for k in keys:
            if len(picks) < sample:
                picks.append(sig_seen[k][len(sig_seen[k]) // 2])
        for k in keys:
            for f in sig_seen[k]:
                if len(picks) < sample and f not in picks:
                    picks.append(f)
    if check_all:
        picks = [f for fs in sig_seen.values() for f in fs]
    chk = []
    if picks:
        sd = os.path.join(bd, "sample")
        paths = []
        for i, f in enumerate(picks):
            name = "p%03d" % i
            d = os.path.join(sd, name)
            ioc2ti.convert(f, board, d, name)
            paths.append(os.path.join(d, name + ".syscfg"))
            open(os.path.join(d, "SOURCE.txt"), "w").write(os.path.basename(f) + "\n")
        db = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "afdb", board + ".json")))
        sdk = check_syscfg.tp("mspm33_sdk" if db["sdk"] == "mspm33" else "mspm0_sdk", True)
        sdk_json = os.path.join(sdk, ".metadata", "product.json")
        cli = check_syscfg.tp("sysconfig")
        logd = os.path.join(bd, "syscfg-logs")
        os.makedirs(logd, exist_ok=True)
        for f, p in zip(picks, paths):
            base = os.path.splitext(os.path.basename(p))[0]
            ok, msg = check_syscfg.check(p, sdk_json, cli, os.path.join(sd, base, "gen"), os.path.join(logd, base + ".log"))
            chk.append({"sample": base, "source": os.path.basename(f), "pass": ok, "msg": msg})
        summary["syscfg"] = {"checked": len(chk), "pass": sum(1 for c in chk if c["pass"]), "fail": sum(1 for c in chk if not c["pass"]), "results": chk}
    json.dump(summary, open(os.path.join(bd, "summary.json"), "w"), indent=1)
    md = [f"# {board}: {n} .ioc files", "", f"full {stats['full']}, partial {stats['partial']}, none {stats['none']}, trivial {stats['trivial']}, converter errors {stats['error']}", "",
          "| Reason code | Pins | Files |", "|---|---|---|"] + [f"| {k} | {v} | {c} |" for k, v, c in summary["reasons"]]
    if "syscfg" in summary:
        s = summary["syscfg"]
        md += ["", f"SysConfig: {s['pass']} pass, {s['fail']} fail of {s['checked']}"]
        md += [f"- FAIL {c['sample']} ({c['source']}): {c['msg']}" for c in chk if not c["pass"]]
    open(os.path.join(bd, "summary.md"), "w").write("\n".join(md) + "\n")
    print("\n".join(md[:3]))
    if "syscfg" in summary:
        print(md[-1] if not [c for c in chk if not c["pass"]] else f"SysConfig: {summary['syscfg']['pass']} pass, {summary['syscfg']['fail']} fail of {summary['syscfg']['checked']}")
    return summary

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus", required=True)
    ap.add_argument("--boards", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--sample", type=int, default=0)
    ap.add_argument("--check-all", action="store_true")
    a = ap.parse_args()
    files = find_iocs(a.corpus)
    if not files:
        sys.exit(f"run_corpus.py: no .ioc files under {a.corpus} (wrong --corpus folder?)")
    for b in a.boards.split(","):
        run_board(files, b, a.out, a.sample, a.check_all)
