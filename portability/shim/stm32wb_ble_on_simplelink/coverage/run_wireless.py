#!/usr/bin/env python3
"""Coverage harness for ST's BLE application code on a SimpleLink target: compiles every .c of ST's BLE applications (STM32CubeWB, board
P-NUCLEO-WB55; STM32CubeWBA, board NUCLEO-WBA55CG) and of third-party projects that use ST's BLE interface, unchanged, against the layer,
and says how many compile and how many link. It reuses the error normalizer of the HAL layer's run_coverage.py and does not touch that
harness or its 793-file corpus.

  python3 run_wireless.py --corpus <dir> --out <scratch> --report <report.md> [--json f.json] [--target cc2340r5|cc2755p10] [--jobs 4]

Corpus (see CORPUS-wireless.md; fetch.sh fills it): <dir>/STM32CubeWB, <dir>/STM32CubeWBA, <dir>/wpan-wb, <dir>/wpan-wba, <dir>/libs/Fox-Red-Labs_<repo>.
A file counts as compiling when TI Arm Clang accepts it with the layer's header forced in and the project's own include folders on the path.
It counts as linking when every API symbol it calls (aci_, hci_, SVCCTL_, SHCI_, HW_TS_, UTIL_, BSP_, HAL_, LL_, TL_) is defined by the layer, by ST's
middleware compiled for the same family, or by another file of the same project. For STM32WBA the BLE stack is a prebuilt ST library, so aci_ calls
have no definition here: those files compile, and the report lists the missing calls instead of claiming a link.
"""
import argparse, collections, concurrent.futures as cf, glob, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)
REPO = os.path.abspath(os.path.join(LAYER, "..", "..", ".."))
sys.path.insert(0, os.path.join(LAYER, "..", "stm32hal_on_mspm0", "coverage"))
sys.path.insert(0, LAYER)
import run_coverage as rc          # normalize(), ERR, ST_NAME: the error normalizer of the HAL layer's harness
import wb_fwd_headers as fwd

SKIP_DIRS = {"ewarm", "mdk-arm", "stm32cubeide", "debug", "release", "build", "drivers", "cmsis", "binary", "_htmresc", ".git", "test", "tests",
             "stm32wbxx_hal_driver", "stm32wbaxx_hal_driver", "threadx", "filex", "freertos", "usbx", "levelx", "netxduo", "tx_api", "third_party"}
PLATFORM = re.compile(r"^(main|system_stm32\w+|stm32wb\w*_it|stm32wb\w*_hal_msp|stm32wb\w*_hal_timebase\w*|hw_ipcc|hw_uart|hw_timerserver|stm32_lpm_if|syscalls|sysmem|startup_\w+)\.c$")
WPAN_SKIP = re.compile(r"/(thread|zigbee|mac_802_15_4|phy|_htmresc|mbedtls)(/|$)")
API = re.compile(r"^(aci_|hci_|SVCCTL_|SHCI_|HW_TS_|UTIL_|BSP_|HAL_|LL_|TL_|APPE_|APP_BLE|BLEPLAT_|BLE_|LST_|CircularQueue_|OTP_|hw_)")

def tool_paths():
    tp = os.path.join(REPO, "tools", "frl", "toolpath.py")
    q = lambda *a: subprocess.run([sys.executable, tp, *a], capture_output=True, text=True, check=True).stdout.strip()
    return q("f3_sdk", "--path"), q("ticlang", "--path", "--version", "5.1.1")

TARGETS = {"cc2340r5": ["-mcpu=cortex-m0plus", "-march=thumbv6m", "-mfloat-abi=soft", "-mthumb"],
           "cc2755p10": ["-mcpu=cortex-m33", "-mfloat-abi=hard", "-mfpu=fpv5-sp-d16", "-mthumb"]}

def dirs_with_headers(root, skip_wpan=False):
    out = []
    for r, ds, fs in os.walk(root):
        ds[:] = [d for d in ds if not d.startswith(".") and d.lower() not in ("ewarm", "mdk-arm", "stm32cubeide", "_htmresc", "binary")]
        if skip_wpan and WPAN_SKIP.search(r.replace(os.sep, "/") + "/"): continue
        if any(f.endswith((".h", ".hpp")) for f in fs): out.append(r)
    return out

VENDOR_DIR = re.compile(r"(?i)(freertos|3rdparty|thirdparty|third_party|lwip|fatfs|littlefs|usb_device|usbd|tinyusb|mbedtls|cmsis|stm32\w*_hal_driver|rtos)")

def project_sources(proj):
    files = []
    for r, ds, fs in os.walk(proj):
        ds[:] = [d for d in ds if d.lower() not in SKIP_DIRS and not d.startswith(".") and not VENDOR_DIR.search(d)]
        files += [os.path.join(r, f) for f in fs if f.endswith(".c")]
    return sorted(files)

def discover(corpus):
    """[(suite, project label, family, files, include dirs, defines)]"""
    projs = []
    fam = {"wb": ("STM32CubeWB/Projects/P-NUCLEO-WB55.Nucleo/Applications/BLE", "wpan-wb", ["-DSTM32WB55xx", "-DUSE_HAL_DRIVER"]),
           "wba": ("STM32CubeWBA/Projects/NUCLEO-WBA55CG/Applications/BLE", "wpan-wba", ["-DSTM32WBA55xx", "-DUSE_HAL_DRIVER"])}
    for f, (base, wp, defs) in fam.items():
        wpan = os.path.join(corpus, wp)
        cube = os.path.join(corpus, "STM32CubeWB" if f == "wb" else "STM32CubeWBA")
        mid = dirs_with_headers(wpan, True) + dirs_with_headers(os.path.join(cube, "Utilities")) + dirs_with_headers(os.path.join(cube, "Projects", "Common")) + [wpan]
        for p in sorted(glob.glob(os.path.join(corpus, base, "*"))):
            if not os.path.isdir(p): continue
            files = project_sources(p)
            if not files: continue
            projs.append((f, f + "/" + os.path.basename(p), f, files, dirs_with_headers(p) + mid, defs))
    for d in sorted(glob.glob(os.path.join(corpus, "libs", "*"))):
        files = project_sources(d)
        wpan = os.path.join(corpus, "wpan-wb")
        mid = dirs_with_headers(wpan, True) + dirs_with_headers(os.path.join(corpus, "STM32CubeWB", "Utilities"))
        projs.append(("g", "lib/" + os.path.basename(d), "wb", files, dirs_with_headers(d) + mid, ["-DSTM32WB55xx", "-DUSE_HAL_DRIVER"]))
    return projs

def compile_file(job):
    cc, arch, out, fwdd, f, incs, defs, label = job
    base = os.path.join(out, "obj", label.replace("/", "__")); os.makedirs(base, exist_ok=True)
    obj = os.path.join(base, os.path.relpath(f, os.path.commonpath([f, os.path.dirname(f)])).replace(os.sep, "_") + "." + str(abs(hash(f)) % 10**6) + ".o")
    stub = obj + ".stub"
    errors, ext = [], []
    for _ in range(8):
        cmd = [cc + "/bin/tiarmclang", *arch, "-O0", "-w", "-ferror-limit=0", "-include", os.path.join(LAYER, "stm32wb_tiport.h"), *defs, "-c", f, "-o", obj,
               "-I" + os.path.dirname(f), "-I" + os.path.join(LAYER, "include"), "-I" + LAYER, "-I" + fwdd, "-I" + stub] + ["-I" + i for i in incs]
        r = subprocess.run(cmd, capture_output=True, text=True)
        errors = [(m.group("sev"), m.group("msg"), os.path.basename(m.group("file")) + ":" + m.group("line")) for m in map(rc.ERR.match, r.stderr.splitlines()) if m]
        hdr = [rc.normalize(e[1]) for e in errors if e[0] == "fatal error"]
        hdr = [h[1] for h in hdr if h and h[0] == "header"]
        if hdr and not hdr[0].startswith("stm32"):
            p = os.path.join(stub, hdr[0]); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").close(); ext.append(hdr[0]); continue
        break
    syms, where = [], []
    for sev, msg, w in errors:
        n = rc.normalize(msg)
        syms.append(list(n) if n else ["other", msg[:90]])
        if not n and len(where) < 6: where.append(w + " " + msg[:100])
    return {"file": f, "label": label, "ok": r.returncode == 0 and not errors, "obj": obj if r.returncode == 0 else None, "ext_headers": ext, "symbols": syms, "other_where": where}

def nm(cc, objs, flags):
    if not objs: return []
    r = subprocess.run([cc + "/bin/tiarmnm", *flags, *objs], capture_output=True, text=True)
    return [l.split()[-1] for l in r.stdout.splitlines() if l.strip() and not l.endswith(":")]

def build_support(cc, arch, out, wp, cube, incs, defs, fwdd):
    """objects of the layer and of ST's middleware (WB) for the link check"""
    srcs = [os.path.join(LAYER, n) for n in ("st_tl.c", "st_hal.c", "st_main.c", "st_dbgtrace.c")]
    srcs += sorted(glob.glob(os.path.join(wp, "ble/core/auto/ble_*.c"))) + [os.path.join(wp, "ble/core/template/osal.c")]
    srcs += sorted(glob.glob(os.path.join(wp, "ble/svc/Src/*.c")))
    srcs += [os.path.join(wp, "interface/patterns/ble_thread", p) for p in ("tl/hci_tl.c", "tl/hci_tl_if.c", "tl/shci_tl.c", "tl/shci_tl_if.c", "shci/shci.c")]
    srcs += [os.path.join(wp, "utilities", n) for n in ("stm_list.c", "stm_queue.c")] + [os.path.join(cube, "Utilities/sequencer/stm32_seq.c"), os.path.join(cube, "Utilities/lpm/tiny_lpm/stm32_lpm.c")]
    # the layer files need an application's configuration headers: the p2pServer project stands in
    app = os.path.join(cube, "Projects/P-NUCLEO-WB55.Nucleo/Applications/BLE/BLE_p2pServer")
    objs = []
    for s in srcs:
        o = os.path.join(out, "support", os.path.basename(s) + ".o"); os.makedirs(os.path.dirname(o), exist_ok=True)
        cmd = [cc + "/bin/tiarmclang", *arch, "-O0", "-w", "-include", os.path.join(LAYER, "stm32wb_tiport.h"), *defs, "-c", s, "-o", o, "-I" + fwdd, "-I" + os.path.join(LAYER, "include"), "-I" + LAYER,
               "-I" + os.path.join(app, "Core/Inc"), "-I" + os.path.join(app, "STM32_WPAN/App")] + ["-I" + i for i in incs]
        # FreeRTOS and TI Drivers for st_hal.c / st_main.c
        if os.path.basename(s) in ("st_hal.c", "st_main.c"): continue          # these need a generated ti_drivers_config.h: their symbols are listed by hand in LAYER_DEFINES
        if subprocess.run(cmd, capture_output=True, text=True).returncode == 0: objs.append(o)
    return objs

# symbols st_hal.c and st_main.c define (built in the full TI project by build.sh, not here: they include TI Drivers' generated configuration)
LAYER_DEFINES = {"HAL_Init", "HAL_GetTick", "HAL_GetTickFreq", "HAL_IncTick", "HAL_SuspendTick", "HAL_ResumeTick", "HAL_NVIC_SystemReset", "HAL_EXTI_GenerateSWI",
                 "HAL_GPIO_Init", "HAL_GPIO_DeInit", "HAL_GPIO_WritePin", "HAL_GPIO_ReadPin", "HAL_GPIO_TogglePin", "HAL_NVIC_SetPriority", "HAL_NVIC_EnableIRQ", "HAL_NVIC_DisableIRQ",
                 "BSP_LED_Init", "BSP_LED_DeInit", "BSP_LED_On", "BSP_LED_Off", "BSP_LED_Toggle", "BSP_LED_GetState", "BSP_PB_Init", "BSP_PB_DeInit", "BSP_PB_GetState", "BSP_PB_IRQHandler",
                 "HW_TS_Init", "HW_TS_Create", "HW_TS_Start", "HW_TS_Stop", "HW_TS_Delete", "HW_TS_RTC_Wakeup_Handler", "HW_UART_Receive_IT", "HW_UART_Init", "OTP_Read",
                 "UTIL_PowerDriver", "Error_Handler", "StApp_start", "StApp_wake"}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus", required=True); ap.add_argument("--out", required=True); ap.add_argument("--report", required=True)
    ap.add_argument("--json"); ap.add_argument("--jobs", type=int, default=4); ap.add_argument("--target", default="cc2340r5", choices=list(TARGETS)); ap.add_argument("--label", default="run")
    ap.add_argument("--only", help="substring filter on project name")
    a = ap.parse_args()
    sdk, cc = tool_paths(); arch = TARGETS[a.target]
    os.makedirs(a.out, exist_ok=True)
    projs = [p for p in discover(a.corpus) if not a.only or a.only in p[1]]
    jobs, meta = [], {}
    fw = os.path.join(a.out, "fwd"); os.makedirs(fw, exist_ok=True)
    famfwd = {}                                    # one forwarder folder per ST family, scanned once
    for suite, name, fam, files, incs, defs in projs:
        wp = os.path.join(a.corpus, "wpan-wba" if fam == "wba" else "wpan-wb")
        if suite == "g":
            fwdd = os.path.join(a.out, "fwd", name.replace("/", "__"))
            fwd.write(fwdd, [os.path.join(a.corpus, "libs", name[4:]), wp])
        else:
            fwdd = famfwd.setdefault(fam, os.path.join(a.out, "fwd", fam))
            if not os.path.isdir(fwdd): fwd.write(fwdd, [os.path.join(a.corpus, "STM32CubeWBA" if fam == "wba" else "STM32CubeWB", "Projects"), wp, os.path.join(a.corpus, "STM32CubeWBA" if fam == "wba" else "STM32CubeWB", "Utilities")])
        for f in files:
            jobs.append((cc, arch, a.out, fwdd, f, incs, defs, name)); meta[f] = (suite, name, fam)
    wbmid = [os.path.join(a.corpus, "wpan-wb")]
    support = build_support(cc, arch, a.out, os.path.join(a.corpus, "wpan-wb"), os.path.join(a.corpus, "STM32CubeWB"),
                            dirs_with_headers(os.path.join(a.corpus, "wpan-wb"), True) + dirs_with_headers(os.path.join(a.corpus, "STM32CubeWB", "Utilities")),
                            ["-DSTM32WB55xx", "-DUSE_HAL_DRIVER"], os.path.join(a.out, "fwd", "wb"))
    with cf.ThreadPoolExecutor(a.jobs) as ex: res = list(ex.map(compile_file, jobs))
    for r in res: r["suite"], r["project"], r["family"] = meta[r["file"]]; r["platform"] = bool(PLATFORM.match(os.path.basename(r["file"]))); r["rel"] = os.path.relpath(r["file"], a.corpus)
    sup_defs = set(nm(cc, support, ["-g", "--defined-only"])) | LAYER_DEFINES if support else set(LAYER_DEFINES)
    byp = collections.defaultdict(list)
    for r in res: byp[r["project"]].append(r)
    def scan(p):
        rs = byp[p]; objs = [r["obj"] for r in rs if r["obj"] and os.path.exists(r["obj"])]
        defd, und = set(), collections.defaultdict(set)
        if objs:
            out = subprocess.run([cc + "/bin/tiarmnm", "-A", "-g", *objs], capture_output=True, text=True).stdout
            for line in out.splitlines():
                m = re.match(r"^(.*\.o):\s*(?:[0-9a-fA-F]*)\s+([A-Za-z])\s+(\S+)$", line)
                if not m: continue
                f, kind, sym = m.groups()
                (und[f].add(sym) if kind == "U" else defd.add(sym))
        fam = rs[0]["family"]
        for r in rs:
            miss = sorted(s for s in und.get(r["obj"], ()) if s not in defd and API.match(s) and (s not in sup_defs or fam == "wba" and s.startswith(("aci_", "hci_"))) ) if r["obj"] else []
            r["link_missing"] = miss; r["compiles"] = r["ok"]; r["ok"] = r["ok"] and not miss
    with cf.ThreadPoolExecutor(a.jobs) as ex: list(ex.map(scan, list(byp)))
    if a.json: json.dump({"target": a.target, "files": res}, open(a.json, "w"), indent=1)
    write_report(a, res, projs)

def write_report(a, res, projs):
    def cnt(rs): return sum(1 for r in rs if r["compiles"]), sum(1 for r in rs if r["ok"]), len(rs)
    L = [f"# Wireless corpus report: {a.label}", "", f"Target `{a.target}`, TI Arm Clang 5.1.1, the layer's header forced in, each project's own include folders. A file is **compiling** when it builds unchanged; **linking** when every ST BLE API symbol it calls is defined by the layer, ST's middleware or its own project.", ""]
    names = {"wb": "ST applications, STM32CubeWB, P-NUCLEO-WB55 (BLE folder)", "wba": "ST applications, STM32CubeWBA, NUCLEO-WBA55CG (BLE folder)", "g": "third-party projects"}
    L += ["| Suite | Files | Compiling | Linking | Compiling without chip-specific files |", "|---|---|---|---|---|"]
    tot = [0, 0, 0, 0, 0]
    for s in ("wb", "wba", "g"):
        rs = [r for r in res if r["suite"] == s]
        if not rs: continue
        c, l, n = cnt(rs); app = [r for r in rs if not r["platform"]]; ca, _, na = cnt(app)
        L.append(f"| {names[s]} | {n} | {c} | {l} | {ca} of {na} |")
        for i, v in enumerate((n, c, l, ca, na)): tot[i] += v
    L += [f"| **all** | **{tot[0]}** | **{tot[1]}** | **{tot[2]}** | **{tot[3]} of {tot[4]}** |", "",
          "Chip-specific files (named `main`, `system_stm32*`, `*_it`, `*_hal_msp`, `hw_ipcc`, `hw_uart`, `hw_timerserver`, `stm32_lpm_if`, start-up and syscalls) program STM32 registers; the layer replaces their job (the layer's `st_main.c`, `st_hal.c`, `st_tl.c`), so they are not expected to compile.", ""]
    L += ["## Per project", "", "| Project | Files | Compiling | Linking | First failing symbols |", "|---|---|---|---|---|"]
    byp = collections.defaultdict(list)
    for r in res: byp[r["project"]].append(r)
    for p in sorted(byp):
        rs = byp[p]; c, l, n = cnt(rs)
        bad = collections.Counter(f"{k}:{v}" for r in rs if not r["compiles"] for k, v in r["symbols"] if k != "other")
        L.append(f"| {p} | {n} | {c} | {l} | {', '.join(x for x, _ in bad.most_common(3))} |")
    blocked = collections.Counter(); ex = {}
    for r in res:
        if r["compiles"]: continue
        for k in {(k, v) for k, v in r["symbols"]}:
            blocked[k] += 1; ex.setdefault(k, r["rel"])
    L += ["", "## What blocks the most files (compile)", "", "| Symbol | Kind | Files | Example |", "|---|---|---|---|"]
    for (k, v), n in blocked.most_common(25): L.append(f"| `{v}` | {k} | {n} | {ex[(k, v)]} |")
    lk = collections.Counter(); lkex = {}
    for r in res:
        for s in r["link_missing"]: lk[s] += 1; lkex.setdefault(s, r["rel"])
    L += ["", "## Called but defined nowhere (link)", "", "| Symbol | Files | Example |", "|---|---|---|"]
    for s, n in lk.most_common(25): L.append(f"| `{s}` | {n} | {lkex[s]} |")
    open(a.report, "w").write("\n".join(L) + "\n")
    print("\n".join(L[:14]))

if __name__ == "__main__":
    main()
