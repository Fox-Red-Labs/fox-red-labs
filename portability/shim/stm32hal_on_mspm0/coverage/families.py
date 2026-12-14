#!/usr/bin/env python3
"""Per-family report from a run_coverage.py JSON, and the one-page summary across targets.

  python3 families.py report --target mspm0g5187 --json run.json --wall 312 --out families/ --date 2026-12-08
  python3 families.py summary --out families/ --page FAMILIES.md --rows RESULTS-ROWS-2026-12-08-families.csv

Columns (every number is a compile-and-link number; nothing ran on a board):
  compiles+links   the file compiles with no error and every HAL_/LL_/BSP_ function it calls has a body (the headline of run_coverage.py)
  all-working      of those, files that call no function whose body, on this chip, returns HAL_ERROR, does nothing, or reaches a
                   peripheral the chip lacks (stubscan.py reads the compiled layer; calls made by the layer's own helpers are
                   followed for the missing-peripheral case only)
  work list        greedy: the change that unlocks the most files, then the next given the first, ten times
"""
import argparse, collections, csv, glob, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_coverage as rc

ONE_RUN = {"mspm0g3507", "mspm0g3519", "mspm0g5187", "mspm0l2228", "mspm33c321a"}   # re-measured once after the 2026-12-08 merge; the other rows had two runs
NAME_CLASS = [("LPTIM", None), ("COMP", "COMP"), ("DAC", "DAC"), ("ADC", "ADC"), ("I2C", "I2C"), ("SPI", "SPI"), ("USART", "UART"), ("UART", "UART"), ("TIM", "TIM"),
              ("DMA", "DMA"), ("RTC", "RTC"), ("FDCAN", "CANFD"), ("CAN", "CANFD"), ("ETH", None), ("PCD", None), ("USB", None), ("QSPI", None), ("SD", None), ("SDIO", None),
              ("OPAMP", "OPA"), ("CRC", "CRC"), ("WWDG", "WWDT"), ("IWDG", "WWDT")]

def blockers(r):
    """the ST names and layer functions standing between one file and a pass (as write_report computes them), or None when an error has no name to add"""
    has_ext = bool(r["ext_headers"]); st, other = set(), False
    for kind, name in r["symbols"]:
        if kind == "header": st.add(("header", name)); continue
        if kind == "other": other = True; continue
        base = name.split(".")[0]
        if rc.PROJECT_DEFINED.search(base): continue
        if has_ext and not rc.ST_NAME.match(base): continue
        st.add((kind, name))
    st = {k for k in st if not (k[0] == "header" and k[1] in r["ext_headers"])}
    st |= {("link", s) for s in r.get("link_missing", [])}
    return st, other

def greedy(files, n=10):
    """files: list of blocker sets. Returns [(item, files unlocked by it given the earlier picks, files it appears in)]"""
    chosen, out, done = set(), [], 0
    for _ in range(n):
        cand = collections.Counter(); part = collections.defaultdict(float)
        for b in files:
            rest = b - chosen
            if not rest: continue
            for it in rest:
                part[it] += 1.0 / len(rest)
                if len(rest) == 1: cand[it] += 1
        if not part: break
        best = max(part, key=lambda k: (cand[k], part[k], k))
        chosen.add(best)
        now = sum(1 for b in files if b <= chosen)
        out.append((best, now - done, sum(1 for b in files if best in b)))
        done = now
    return out

def closes(item, desc):
    kind, name = item
    if kind == "link": return "write a body for `%s`" % name
    if kind == "header": return "add a forwarder or umbrella for `%s`" % name
    return "`%s`: %s" % (name, closes_(item, desc))

TI_DRIVER = {"ADC": "ADC.h", "I2C": "I2C.h", "SPI": "SPI.h", "UART": "UART2.h", "TIM": "PWM.h", "WWDT": "Watchdog.h", "COMP": "Comparator.h", "GPIO": "GPIO.h", "DMA": None, "CRC": None, "RTC": None, "CANFD": "CAN.h", "OPA": None, "DAC": None}

def closes_(item, desc):
    kind, name = item
    base = name.split(".")[0]
    names_only = desc and desc.get("layer") == "names"
    if names_only:
        up = base.upper()
        for pre, cls in NAME_CLASS:
            if up.startswith(pre) or up.startswith("LL_" + pre):
                d = TI_DRIVER.get(cls)
                return ("declare it and back it with TI Drivers `%s`" % d) if d else "declare it; the family has no TI Drivers module for it (software version or accepted with no effect)"
        return "declare it in the names and types headers"
    for pre, cls in NAME_CLASS:
        if base.upper().startswith(pre) or base.upper().startswith("__HAL_" + pre) or base.upper().startswith("LL_" + pre):
            have = cls and desc and cls in (desc.get("peripherals") or {})
            if cls is None: return "peripheral with no counterpart on this family: a software version or the name accepted with no effect"
            return ("chip has %s: map it" % cls) if have else ("chip lacks %s: accept the name and return an error, or use another block" % cls)
    return {"type": "declare the type in gen_types", "field": "add the field to the type in gen_types", "ident": "declare the name or constant in gen_names"}.get(kind, "declare it")

def analyze(js, desc):
    files = js["files"]; M = len(files)
    ok = [r for r in files if r["ok"]]
    stubs = (js.get("layer") or {}).get("stubs") or {}
    bad = set(stubs.get("error", [])) | set(stubs.get("noop", []))
    absent = set(stubs.get("absent", []))
    working, strict, stubcalls, abscalls = 0, 0, collections.Counter(), collections.Counter()
    for r in ok:
        hit = [s for s in r.get("undef_hl", []) if s in bad]
        ah = [s for s in r.get("undef_hl", []) if s in absent] + list(r.get("absent_refs", []))
        if not hit: working += 1
        if not hit and not ah: strict += 1
        for s in set(hit): stubcalls[s] += 1
        for s in set(ah): abscalls[s] += 1
    sets, nother = [], 0
    for r in files:
        if r["ok"]: continue
        b, other = blockers(r)
        if other: nother += 1; continue
        if b: sets.append(b)
    count = collections.Counter(); alone = collections.Counter()
    for r in files:
        if r["ok"]: continue
        b, other = blockers(r)
        for it in b: count[it] += 1
        if len(b) == 1 and not other: alone[next(iter(b))] += 1
    return {"files": M, "compiles_links": len(ok), "compile_only": sum(1 for r in files if r.get("ok_compile")), "all_working": working, "no_stand_in": strict,
            "stub_calls": stubcalls.most_common(10), "absent_calls": abscalls.most_common(10), "top_blockers": [(k, n, alone[k]) for k, n in sorted(count.items(), key=lambda x: (-x[1], x[0]))[:5]],
            "worklist": greedy(sets), "blocked_by_other_only": nother, "layer": js.get("layer")}

def report(a):
    js = json.load(open(a.json)); t = rc.JT[a.target]
    s = analyze(js, t); s.update(target=a.target, wall=a.wall, family=t["family"], core=t["core"], layer_kind=t["layer"], date=a.date)
    L = s["layer"]
    md = ["# %s: ST corpus, compile and link, %s\n" % (a.target, a.date),
          "Compile-and-link numbers only; nothing ran on a board. Corpus: 793 files (ST's CubeG0 and CubeF4 examples plus 22 libraries), `coverage/CORPUS.md`.\n",
          "| Measure | Files of %d |\n|---|---|" % s["files"],
          "| compiles and links | **%d** |" % s["compiles_links"], "| of those, call no function that returns HAL_ERROR or does nothing | **%d** |" % s["all_working"], "| of those, also touch no stand-in block (a block this chip lacks) | %d |" % s["no_stand_in"],
          "| compiles with no error (link not required) | %d |" % s["compile_only"],
          "| wall time, full corpus (jobs %s) | %s |" % (a.jobs, a.wall)]
    md.append("\nCore %s, device define `%s`, layer kind: %s. Wall time includes the layer build and the link scan.\n" % (t["core"], t["device_define"], t["layer"]))
    if L:
        md.append("## The layer on this chip\n")
        src = L.get("sources") or []
        if src:
            md.append("| Layer source | Builds | Errors | First error |\n|---|---|---|---|")
            for x in src: md.append("| %s | %s | %d | %s |" % (x["source"], "yes" if x["ok"] else "no", x["errors"], (x["first"][0] if x["first"] else "").replace("|", "/")))
        else: md.append("No layer sources are compiled for this target (names and types only).")
        if any(not x["ok"] for x in src):
            md.append("\nA source that does not build adds no function to the link check, so a file that calls one of its functions counts as not linking%s." % ("; these three need `ti_drivers_config.h`, which SysConfig writes for a real build, so the 36 is a floor for this layer" if "am243x" in a.target else ""))
        st = L.get("stubs") or {}
        if st: md.append("\nFunctions defined by the layer on this chip: %d. Returning HAL_ERROR and nothing else: %d. Doing nothing (callbacks and IRQ hooks excluded): %d. Reaching a block the chip lacks (stand-in): %d. Returning HAL_OK and nothing else (not counted against a file): %d." % (st["defined"], len(st["error"]), len(st["noop"]), len(st["absent"]), len(st["ok0"])))
        if L.get("absent_refs"): md.append("\nStand-ins for missing peripherals the layer still reaches: %s." % ", ".join("`%s`" % x[10:] for x in L["absent_refs"]))
        if L.get("driverlib_missing"): md.append("\nDriverLib functions the layer calls that this chip's library does not define (%d): %s." % (len(L["driverlib_missing"]), ", ".join("`%s`" % x for x in L["driverlib_missing"][:12])))
    md.append("\n## Top five blocking symbols\n\n| Symbol | Files | Alone | What closes it |\n|---|---|---|---|")
    for (kind, name), n, al in s["top_blockers"]: md.append("| `%s` (%s) | %d | %d | %s |" % (name, kind, n, al, closes((kind, name), t)))
    md.append("\n## Work list: the ten changes that gain the most files (greedy)\n\nEach row counts the files newly passing once its change and the rows above it are done. Files held back by an error with no name to add (syntax, a language feature) are %d and are not in this list.\n" % s["blocked_by_other_only"])
    md.append("| # | Change | Gains | Appears in |\n|---|---|---|---|")
    tot = 0
    for i, ((kind, name), g, ap) in enumerate(s["worklist"], 1):
        tot += g; md.append("| %d | %s | +%d (to %d) | %d |" % (i, closes((kind, name), t), g, s["compiles_links"] + tot, ap))
    if s["stub_calls"]:
        md.append("\n## Passing files that call a function that does not work on this chip\n\nBodies that return HAL_ERROR or do nothing, by passing files calling them: " + ", ".join("`%s` %d" % x for x in s["stub_calls"]))
    if s["absent_calls"]:
        md.append("\nFunctions whose code reaches a stand-in block (a dispatch on the port or instance counts, so this is an upper bound; the function may work for the blocks the chip has): " + ", ".join("`%s` %d" % x for x in s["absent_calls"]))
    os.makedirs(a.out, exist_ok=True)
    open(os.path.join(a.out, "%s-%s.md" % (a.target, a.date)), "w").write("\n".join(md) + "\n")
    json.dump(s, open(os.path.join(a.out, "%s-%s.json" % (a.target, a.date)), "w"), indent=1)
    print(a.target, s["compiles_links"], s["all_working"], "of", s["files"])

ORDER = ["mspm0g3507", "mspm0g3519", "mspm0g5187", "mspm0l1306", "mspm0l2228", "mspm0c1104", "mspm33c321a", "am243x", "cc2340r5", "cc2755p10", "cc1354p10"]
CLOSE = {"hal": "stand-ins stay until each missing block gets a software or other-peripheral version; then the ST names left (table in the target report)",
         "names": "a TI Drivers backend: handle types, GPIO/UART/SPI/I2C/timer bodies (see families/TI-DRIVERS-BACKEND.md)",
         "am243x": "the layer covers QSPI and Ethernet only: GPIO, UART, SPI, I2C, timers and the handle types"}

def top5(s_):
    return ", ".join("`%s` %d" % (n, c) for (k, n), c, al in [(tuple(x[0]), x[1], x[2]) for x in s_["top_blockers"]])

def summary(a):
    rows = []
    for t in ORDER:
        f = os.path.join(a.out, "%s-%s.json" % (t, a.date))
        if os.path.exists(f): rows.append(json.load(open(f)))
    json.dump(rows, open(os.path.join(a.out, "summary-%s.json" % a.date), "w"), indent=1)
    by = {r["target"]: r for r in rows}
    pct = lambda n, m: "%.1f" % (100.0 * n / m)
    shipped = {}
    for t in ORDER:
        p = os.path.join(HERE, "adapt", t, "as_is.json")
        if os.path.exists(p): shipped[t] = sum(json.load(open(p))["errors_as_shipped"].values())
    wall = lambda t: str(by[t]["wall"]).split(" ")[0]
    L = ["# ST corpus on every TI family: compile and link, %s\n" % a.date,
         "Compile-and-link numbers only; nothing ran on a board. 793 ST files (ST's examples and 22 libraries) compiled unchanged against each chip's SDK, core flags and device define. A file counts if it compiles with no error and every `HAL_`, `LL_` and `BSP_` function it calls has a body. **All working** drops files that call a body returning `HAL_ERROR` or doing nothing. **No stand-in** also drops files that reach a block the chip lacks.\n",
         "| Target | Core | Compiles and links | All working | No stand-in | Layer builds as shipped | Seconds |", "|---|---|---|---|---|---|---|"]
    for t in ORDER:
        if t not in by: continue
        s_ = by[t]
        built = ("yes" if shipped.get(t, 1) == 0 else "no (%d errors); stand-ins" % shipped.get(t, 0)) if s_["layer_kind"] == "hal" else ("no layer" if s_["layer_kind"] == "names" else "QSPI and Ethernet only")
        L.append("| %s | %s | **%d** (%s%%) | %d | %d | %s | %s |" % (t, s_["core"].replace("Cortex-", ""), s_["compiles_links"], pct(s_["compiles_links"], s_["files"]), s_["all_working"], s_["no_stand_in"], built, wall(t)))
    g = by["mspm0g3507"]
    L.append("\nThe seven MSPM0 and MSPM33 rows share one layer; they differ in how many lean on a missing block. Re-measured after the layers merged (`final-2026-12-08.md`, one run each): mspm0g3507, mspm0g3519, mspm0g5187, mspm0l2228 and mspm33c321a. The mspm0l1306 and mspm0c1104 rows are from the layer before the merge (632) and were not repeated. `--target mspm0` (the series number) and `mspm0g3507` pass the same files (700).\n")
    L.append("## Top five blocking symbols (files)\n")
    L.append("- MSPM0 and MSPM33 rows: %s. Closed by register names and handle types in the generated headers, plus one body, `SPI_TransferError_Callback`." % top5(g))
    L.append("- cc2340r5, cc2755p10, cc1354p10 (names only): %s. These close with a TI Drivers backend: handle types, instance names, then GPIO, UART, SPI, I2C and timers (`families/TI-DRIVERS-BACKEND.md`)." % top5(by["cc2340r5"]))
    L.append("- am243x: %s. The held layer covers QSPI and Ethernet; GPIO, UART, SPI, I2C and timers are missing." % top5(by["am243x"]))
    L.append("- f2800137 (C2000): all 793 fail first on `uint8_t`; with a 16-bit stand-in 124 parse. A full layer is not a sensible target (`C2000-FEASIBILITY.md`).\n")
    L.append("## Notes\n")
    L.append("- Where a chip lacks a block the layer names (GPIOB, TIMG6, UART1 and others), `adapt/<target>/fr_adapt.h` stands in for it so the compile reaches the real gaps. On those rows the first number is not a port; the No stand-in column is the one that falls.")
    L.append("- The ranked ten-change work list for each target is in `families/<target>-%s.md`; the largest single gains are `HAL_IncTick` (+28 on names-only rows) and the register-name group (`ISR`, +9, MSPM0 rows)." % a.date)
    L.append("- Before the merge two runs per target agreed file for file; the five rows re-measured after it are one run each. Seconds are the first run, 8 jobs, on a loaded shared machine; the first read of the corpus took 650 s and is cached since. Predicted before the runs (`EXPECTATION-families-%s.txt`): 632 on the MSPM0 rows (right), 10 names-only (measured 66), 15 on the AM243x (36). The five rows re-measured after the merge (4 jobs, one run, a loaded machine) follow `EXPECTATION-integrated-%s.txt`. Rows: `RESULTS-ROWS-%s-families.csv`." % (a.date, a.date, a.date))
    open(a.page, "w").write("\n".join(L) + "\n")
    hdr = "board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note"
    out = [hdr]
    for s_ in rows:
        cond = "compile and link check only; nothing ran on a board; %d ST corpus files; %s layer%s" % (s_["files"], {"hal": "the MSPM0", "names": "names and types only, no", "am243x": "the AM243x"}[s_["layer_kind"]], "" if s_["layer_kind"] != "hal" or s_["target"] in ("mspm0g3507", "mspm0g3519", "mspm0g5187") else " with stand-ins for blocks the chip lacks")
        src = "portability/shim/stm32hal_on_mspm0/coverage/families/%s-%s.md" % (s_["target"], s_["date"])
        for var, key, what in (("stm32-corpus-families-links", "compiles_links", "files compile and link"), ("stm32-corpus-families-all-working", "all_working", "of those call no function that returns an error or does nothing on this chip"), ("stm32-corpus-families-no-stand-in", "no_stand_in", "of those also reach no stand-in for a block the chip lacks")):
            out.append('%s,port_build_rate,%s,measured,%s,,%d,,"%s; %d %s",%s,%s,build-log,files that pass as a percent of %d' % (s_["target"], var, pct(s_[key], s_["files"]), 1 if s_["target"] in ONE_RUN else 2, cond, s_[key], what, s_["date"], src, s_["files"]))
    open(a.rows, "w").write("\n".join(out) + "\n")
    print(len(rows), "targets")

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("mode", choices=["report", "summary"])
    ap.add_argument("--target"); ap.add_argument("--json"); ap.add_argument("--wall", default="?"); ap.add_argument("--jobs", default="?")
    ap.add_argument("--out", default=os.path.join(HERE, "families")); ap.add_argument("--date", default="2026-12-08")
    ap.add_argument("--page"); ap.add_argument("--rows")
    a = ap.parse_args()
    report(a) if a.mode == "report" else summary(a)
