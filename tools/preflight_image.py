#!/usr/bin/env python3
"""Look at an image before it is flashed and say whether it is likely to lock the board out.

  python3 tools/preflight_image.py <board id> <image.out> [--map image.map] [--objdump PATH] [--json]

Exit codes: 0 safe (a check ran and none fired), 1 warn (a heuristic fired, or the disassembler failed), 2 refuse (the image does not fit this chip),
3 not checked (no check could run for this board; says nothing about the image), 2 also for bad arguments.
Checks, with how strong each is:
  (c) wrong chip, REFUSE: the ELF machine type, any loadable segment outside the chip's flash/SRAM, a first-word stack
      pointer outside SRAM, a reset vector outside flash, or a linker map whose flash is larger than the chip's.
      Memory regions come from data/recovery.json ("memory", read from the board's own linker map) or, where none is
      recorded, from the flash and RAM sizes in data/boards.csv assuming flash at 0x0 and RAM at 0x20000000 (ARM only).
      Boards whose program sits in external flash slots (the CC35X1) also record "physical_flash" in "memory". The chip limit is then
      that flash (8 MB) and the layout is the one the image's own map declares (its FLASH regions, two-slot or single-slot), not the
      layout the board happens to hold. An image bigger than the physical flash, or a segment loaded outside the slots its own map
      declares, is REFUSED; the vector table is read at the lowest declared FLASH address.
      A region list may carry "never_write" (one-time-programmable security areas): a loadable segment that touches one is
      REFUSED, because a debugger flash load would program those words for good. For C28x the vector-table checks are replaced
      by an ELF entry-point check, and (a) and (b) are skipped.
  (a) debug pins, WARN, heuristic: the board's SWD pins (data/recovery.json "debug_pins") are reconfigured when the
      disassembly builds or loads the address of their IOMUX pin-control register. Misses code that computes the address
      at run time; can fire on a read of the register.
  (b) sleep with no wake source, WARN, heuristic: the disassembly builds the address of the power-mode register (or the
      debug info names setPowerPolicy<mode>) and the image defines no GPIO interrupt handler (a handler whose address is
      not the default handler's). The SDK documents a GPIO as the STANDBY wake source; a timer-only wake is flagged on
      purpose. It cannot see a wake source set up in a way that needs no handler (a wake by event).
  (d) flash word, a note only (the exit code does not change): a loadable segment that lands in flash does not start and end
      on the flash word (8 bytes MSPM0 and AM13, 16 bytes MSPM33). DSLite erases main flash first and only then refuses such
      an image, which leaves the chip blank; OpenOCD writes it, and this script cannot know which tool will write. The refusal
      is where DSLite is called: the frl and bench DSLite wrappers call flash_word_refusal(), and regress.py refuses its own.
(a) and (b) need a disassembler (arm-none-eabi-objdump, tiarmobjdump or llvm-objdump); without one they are skipped and say so.
"""
import csv, json, pathlib, re, shutil, struct, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
EM = {"arm": 40, "riscv": 243, "c28x": 141}  # 141 = EM_TI_C2000; C28x addresses and region sizes are 16-bit words


def objdumps():
    """Where a disassembler may be. A function: the search of the TI folders takes seconds, and the DSLite wrappers import this file."""
    return ["arm-none-eabi-objdump", "tiarmobjdump", "llvm-objdump", "objdump",
            "/opt/ST/STM32CubeCLT_1.22.0/GNU-tools-for-STM32/bin/arm-none-eabi-objdump",
            *sorted(str(p) for r in ("/Applications/ti", pathlib.Path.home() / "ti", "C:/ti") for p in pathlib.Path(r).glob("**/ti-cgt-armllvm_*/bin/tiarmobjdump") if pathlib.Path(r).is_dir())]   # any TI Arm Clang, standalone or inside CCStudio


GPIO_HANDLER = re.compile(r"^(GPIO[A-Z0-9]*|GROUP\d)_IRQHandler$")


# Flash word in bytes, by the start of a board id or ccxml name. DSLite erases main flash and then refuses an image with a block
# off this boundary. AM13 is 8: DSLite wrote and verified a 0x6258 byte block there (ports/nanomodbus-am13/logs).
FLASH_WORD = {"mspm0": 8, "mspm33": 16, "am13": 8}
# [start, end) of what is flash on those parts: main, MSPM33 main, MSPM0 NONMAIN and data flash, MSPM33 data flash.
FLASH_AT = ((0, 0x00400000), (0x10000000, 0x10400000), (0x41C00000, 0x41E00000), (0x80000000, 0x80100000))


def flash_word(name):
    """The flash word of a board id or ccxml file name, or None for a part with no recorded rule."""
    return next((w for p, w in FLASH_WORD.items() if str(name).lower().startswith(p)), None)


def unaligned(blocks, word):
    """The (address, length) blocks in flash that do not both start and end on the flash word."""
    return [(a, n) for a, n in blocks if any(lo <= a < hi for lo, hi in FLASH_AT) and (a % word or n % word)]


def load_blocks(path):
    """(address, length) of what a debugger would load: ELF segments, or Intel hex records joined where they touch.
    A .bin has no address of its own and is taken at 0, so only its length counts."""
    data = pathlib.Path(path).read_bytes()
    if data[:4] == b"\x7fELF":
        return [(s["paddr"], s["filesz"]) for s in parse_elf(path)["segs"] if s["filesz"]]
    if str(path).lower().endswith(".bin"):
        return [(0, len(data))]
    if not data.startswith(b":"):
        raise ValueError("not an ELF, Intel hex or .bin image")
    upper, recs = 0, []
    for line in data.decode("ascii").split():
        r = bytes.fromhex(line[1:])
        if line[0] != ":" or len(r) != r[0] + 5 or sum(r) & 0xFF:
            raise ValueError("bad Intel hex record")
        if r[3] in (2, 4):
            upper = int.from_bytes(r[4:6], "big") << (4 if r[3] == 2 else 16)
        elif r[3] == 0 and r[0]:
            recs.append((upper + int.from_bytes(r[1:3], "big"), r[0]))
    blocks = []
    for a, n in sorted(recs):
        if blocks and sum(blocks[-1]) == a:
            blocks[-1] = (blocks[-1][0], blocks[-1][1] + n)
        else:
            blocks.append((a, n))
    return blocks


def flash_word_text(odd, word):
    return (f"flash load not on the {word} byte flash word (DSLite erases main flash, then refuses it): "
            + ", ".join(f"{a:#x}+{n:#x}" for a, n in odd))


def flash_word_refusal(name, image):
    """Why DSLite must not be given this image, or None. An image that is there but cannot be read is refused too."""
    word = flash_word(name)
    if not word or not pathlib.Path(image).exists():      # no file: nothing to load, DSLite says so itself
        return None
    try:
        odd = unaligned(load_blocks(image), word)
    except (OSError, ValueError, IndexError, struct.error) as e:
        return f"cannot read {image} to check its flash word alignment: {e}"
    return flash_word_text(odd, word) if odd else None


def parse_elf(path):
    d = pathlib.Path(path).read_bytes()
    if d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
        raise ValueError("not a 32-bit little-endian ELF file")
    machine = struct.unpack_from("<H", d, 18)[0]
    phoff, shoff = struct.unpack_from("<II", d, 28)
    phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from("<HHHHH", d, 42)
    segs = []
    for i in range(phnum):
        t, off, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", d, phoff + i * phentsize)
        if t == 1 and ms:
            # ELF sizes are bytes; C28x addresses count 16-bit words, so its address spans are half the byte sizes
            u = 2 if machine == 141 else 1
            segs.append({"vaddr": va, "paddr": pa, "filesz": fs, "memsz": ms, "off": off,
                         "loadn": (fs + u - 1) // u, "runn": (ms + u - 1) // u})
    secs = []
    for i in range(shnum):
        nm, ty, fl, ad, off, sz, lk, inf, al, es = struct.unpack_from("<10I", d, shoff + i * shentsize)
        secs.append({"name_off": nm, "type": ty, "addr": ad, "off": off, "size": sz, "link": lk, "entsize": es})
    strsec = secs[shstrndx] if secs else None
    def name(o, base):
        e = d.index(b"\0", base + o)
        return d[base + o:e].decode(errors="replace")
    for s in secs:
        s["name"] = name(s["name_off"], strsec["off"]) if strsec else ""
    syms = {}
    for s in secs:
        if s["type"] == 2 and s["entsize"]:  # SYMTAB
            strs = secs[s["link"]]
            for j in range(s["size"] // s["entsize"]):
                nm, val, sz, info, oth, shn = struct.unpack_from("<IIIBBH", d, s["off"] + j * 16)
                if nm:
                    syms.setdefault(name(nm, strs["off"]), val & ~1)
    return {"entry": struct.unpack_from("<I", d, 24)[0], "data": d, "machine": machine, "segs": segs, "secs": secs, "syms": syms}


def read_at(elf, addr, n):
    for s in elf["segs"]:
        if s["filesz"] and s["paddr"] <= addr and addr + n <= s["paddr"] + s["filesz"]:
            o = s["off"] + addr - s["paddr"]
            return elf["data"][o:o + n]
    return None


def regions_for(board, csvrow):
    m = board.get("memory")
    if m:
        fl = [(n, int(a, 16), int(a, 16) + sz) for n, a, sz in m["regions"] if n.startswith("FLASH")]
        pf_ = [(n, int(a, 16), int(a, 16) + sz) for n, a, sz in m.get("physical_flash", [])]
        ram = [(n, int(a, 16), int(a, 16) + sz) for n, a, sz in m["regions"] if not n.startswith("FLASH")]
        cfg = [(n, int(a, 16), int(a, 16) + sz) for n, a, sz in m.get("config", [])]
        nw = [(n, int(a, 16), int(a, 16) + sz) for n, a, sz in m.get("never_write", [])]
        # A second address for a region the record already has (TrustZone non-secure view): same size, other base.
        size = {n: sz for n, a, sz in m["regions"]}
        for n, a, of in m.get("aliases", []):
            if of not in size:
                raise SystemExit(f"data/recovery.json: alias {n} names region {of}, which this board does not have")
            (fl if of.startswith("FLASH") else ram).append((n, int(a, 16), int(a, 16) + size[of]))
        return fl, ram, cfg + nw, m.get("arch", "arm"), "data/recovery.json memory (" + m["source"] + ")", pf_
    try:
        fk, rk = float(csvrow["flash_kb"]), float(csvrow["ram_kb"])
    except (TypeError, ValueError):
        return [], [], [], None, "no memory sizes recorded", []
    if fk <= 0 or "Cortex-M" not in csvrow.get("core", ""):
        return [], [], [], None, "no usable memory sizes for this core in data/boards.csv", []
    return ([("FLASH", 0, int(fk * 1024))], [("SRAM", 0x20000000, 0x20000000 + int(rk * 1024))], [], "arm",
            "data/boards.csv sizes, assuming flash at 0x0 and RAM at 0x20000000 (heuristic)", [])


def inside(lo, hi, regs):
    return any(a <= lo and hi <= b for _, a, b in regs)


def parse_map(path):
    rows = []
    for ln in pathlib.Path(path).read_text(errors="ignore").splitlines():
        m = re.match(r"\s+([A-Za-z_][\w]*)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+[0-9a-f]{8}\s+[0-9a-f]{8}\s+\S+", ln)
        if m:
            rows.append((m.group(1), int(m.group(2), 16), int(m.group(3), 16)))
        elif ln.startswith("SEGMENT ALLOCATION"):
            break
    return rows


def find_objdump(given):
    for c in ([given] if given else []) + objdumps():
        p = shutil.which(c) or (c if pathlib.Path(c).exists() else None)
        if p:
            return p
    return None


def constants(objdump, image):
    r = subprocess.run([objdump, "-d", image], capture_output=True, text=True, timeout=300)
    if r.returncode or not r.stdout.strip():
        raise RuntimeError(f"{objdump} exited {r.returncode}" + (f": {r.stderr.strip().splitlines()[0][:120]}" if r.stderr.strip() else " with no output"))
    out = r.stdout.splitlines()
    consts, last_movw, stores = set(), {}, []
    for i, ln in enumerate(out):
        m = re.search(r"\bmovw\s+(r\d+), #(\d+)", ln)
        if m:
            last_movw[m.group(1)] = (int(m.group(2)), i)
        m = re.search(r"\bmovt\s+(r\d+), #(\d+)", ln)
        if m and m.group(1) in last_movw and i - last_movw[m.group(1)][1] <= 6:
            c = (int(m.group(2)) << 16) | last_movw[m.group(1)][0]
            consts.add(c)
            stores.append((c, m.group(1), i))
        m = re.search(r"\.word\s+0x([0-9a-f]{8})\b", ln)
        if m:
            consts.add(int(m.group(1), 16))
    return consts, stores, out, any(re.search(r"\bwfi\b", x) for x in out)


def stored_values(addr, stores, out):
    """Immediate values stored through a register that was loaded with addr (best effort, small window)."""
    vals = []
    for c, reg, i in stores:
        if c != addr:
            continue
        for j in range(i + 1, min(i + 8, len(out))):
            m = re.search(r"\bstr\s+(r\d+), \[%s(?:, #0)?\]" % reg, out[j])
            if m:
                for k in range(j - 1, max(i, j - 6), -1):
                    mv = re.search(r"\bmovs?(?:\.w)?\s+%s, #(\d+)" % m.group(1), out[k])
                    if mv:
                        vals.append(int(mv.group(1)))
                        break
                break
    return vals


def run(board_id, image, mapfile=None, objdump=None):
    rec = json.loads((ROOT / "data" / "recovery.json").read_text())
    if board_id not in rec["boards"]:
        raise SystemExit(f"unknown board id {board_id}; ids are the keys of data/recovery.json")
    board = rec["boards"][board_id]
    csvrow = next(r for r in csv.DictReader((ROOT / "data" / "boards.csv").open()) if r["board"] == board_id)
    try:
        elf = parse_elf(image)
    except (OSError, ValueError, struct.error) as e:
        raise SystemExit(f"cannot read {image}: {e}")
    F = []  # (level, check, text)
    fl, ram, cfg, arch, src, phys = regions_for(board, csvrow)
    mp = mapfile or (str(pathlib.Path(image).with_suffix(".map")) if pathlib.Path(image).with_suffix(".map").exists() else None)
    maprows = parse_map(mp) if mp else []
    declared = fl
    if phys:   # slotted flash: the image's own map declares its layout; the chip limit is the physical flash
        mf = [(n, a, a + l) for n, a, l in maprows if n.upper().startswith("FLASH") and inside(a, a + 1, phys)]
        declared = mf or fl
        fl = declared
    nwnames = {x[0] for x in (board.get("memory") or {}).get("never_write", [])}
    notes = [f"memory source: {src}"]

    ran = []   # the checks that really looked at this image
    # (c) wrong chip
    if arch:
        ran.append("c")
        if elf["machine"] != EM.get(arch, -1):
            F.append((2, "c", f"ELF machine type {elf['machine']} is not {arch} ({EM.get(arch)}) for {board_id}"))
        allr = (phys or fl) + ram + cfg
        for s in elf["segs"]:
            for what, lo, n in (("load", s["paddr"], s["loadn"]), ("run", s["vaddr"], s["runn"])):
                if n and not inside(lo, lo + n, allr):
                    F.append((2, "c", f"segment {what} range 0x{lo:08x}-0x{lo + n:08x} is outside this chip's flash and SRAM"))
            if phys and maprows and s["filesz"] and inside(s["paddr"], s["paddr"] + s["loadn"], phys) \
                    and not inside(s["paddr"], s["paddr"] + s["loadn"], declared):
                F.append((2, "c", f"segment load range 0x{s['paddr']:08x}-0x{s['paddr'] + s['loadn']:08x} is outside the flash slots this image's map declares"))
            for n, a, b in cfg:
                if n in nwnames and s["filesz"] and s["paddr"] < b and a < s["paddr"] + s["loadn"]:
                    F.append((2, "c", f"image loads 0x{s['paddr']:08x}-0x{s['paddr'] + s['loadn']:08x}, which touches {n} (0x{a:08x}-0x{b:08x}): one-time-programmable, a flash load would burn those words for good"))
            if s["filesz"] and any(inside(s["paddr"], s["paddr"] + s["loadn"], [r]) for r in cfg if r[0] not in nwnames):
                F.append((1, "c", f"image writes a configuration region at 0x{s['paddr']:08x} (NONMAIN, BCR or BSL area); check it is intended"))
        if arch == "c28x":
            if not inside(elf["entry"], elf["entry"] + 1, fl):
                F.append((2, "c", f"ELF entry point 0x{elf['entry']:08x} is outside this chip's flash"))
            vt = None
        else:
            # the vector table: at the base of a flash region that holds data; for a board with address aliases
            # (a non-secure image starts part-way into flash) at the lowest flash address the image loads
            vt = next((v for v in (read_at(elf, r[1], 8) for r in sorted(fl, key=lambda r: r[1])) if v), None)
            if phys:
                # slotted flash (the CC35X1): the map's first flash region starts with an image header the ELF does not
                # load, so the table is at the lowest address the image loads there, not at the base of a later region
                vt = None
                for r in sorted(fl, key=lambda r: r[1]):
                    lows = [s["paddr"] for s in elf["segs"] if s["filesz"] and inside(s["paddr"], s["paddr"] + 1, [r])]
                    if lows:
                        vt = read_at(elf, min(lows), 8)
                        break
            if not vt and (board.get("memory") or {}).get("aliases"):
                lows = [s["paddr"] for s in elf["segs"] if s["filesz"] and inside(s["paddr"], s["paddr"] + 1, fl)]
                vt = read_at(elf, min(lows), 8) if lows else None
        if vt:
            sp, rv = struct.unpack("<II", vt)
            if not any(a < sp <= b for _, a, b in ram):
                F.append((2, "c", f"vector table: stack pointer 0x{sp:08x} is outside this chip's SRAM"))
            if not (rv & 1) or not inside(rv & ~1, (rv & ~1) + 2, fl):
                F.append((2, "c", f"vector table: reset vector 0x{rv:08x} is not an odd address inside this chip's flash"))
        elif fl and arch != "c28x":
            F.append((1, "c", "no data loaded at the flash base, so no vector table was checked"))
    else:
        notes.append("check (c) skipped: no memory map for this board")
    if mp and fl:
        rows = maprows
        mflash = sum(l for n, a, l in rows if n.upper().startswith("FLASH"))
        chip_flash = sum(b - a for _, a, b in (phys or fl))
        if mflash > chip_flash:
            F.append((2, "c", f"linker map {pathlib.Path(mp).name} describes {mflash // 1024} kB of flash; this chip has {chip_flash // 1024} kB"))
        mram = sum(l for n, a, l in rows if n.upper().startswith(("SRAM", "RAM")))
        chip_ram = sum(b - a for _, a, b in ram)
        if mram > chip_ram:
            F.append((2, "c", f"linker map describes {mram // 1024} kB of RAM; this chip has {chip_ram // 1024} kB"))
    elif fl:
        notes.append("no .map beside the image; the map-size check was skipped")

    word = flash_word(board_id)
    odd = word and unaligned([(s["paddr"], s["filesz"]) for s in elf["segs"] if s["filesz"]], word)
    if odd:     # not a finding: every route of these boards in data/routes.json writes with OpenOCD, which takes such an image
        notes.append("pad before DSLite; OpenOCD is not affected: " + flash_word_text(odd, word))

    # (a) and (b) need the disassembly
    od = find_objdump(objdump)
    if arch == "c28x":
        notes.append("checks (a) and (b) skipped: they read Arm/RISC-V disassembly; C28x has no check for debug pins or sleep")
    elif not od:
        notes.append("checks (a) and (b) skipped: no objdump found")
    else:
        try:
            consts, stores, out, has_wfi = constants(od, image)
        except (RuntimeError, OSError, subprocess.SubprocessError) as e:
            F.append((1, "a", f"checks (a) and (b) did not run: the disassembler failed ({e}); use --objdump with one that reads this ELF"))
            consts = None
    if od and arch != "c28x" and consts is not None:
        dp = board.get("debug_pins")
        if dp:
            ran.append("a")
            # PA numbers do not index PINCM. The mapping differs by device.
            for key in ("swdio", "swclk"):
                pin, nm = dp[key], key.upper()
                address = dp.get(key + "_register")
                if not address:
                    F.append((1, "a", f"{pin} ({nm}) has no verified pin-control address"))
                    continue
                a = int(address, 16)
                if a in consts:
                    F.append((1, "a", f"the image builds the address of {pin} ({nm}) pin control, 0x{a:08x}: it may reconfigure a debug pin (heuristic, can also be a read)"))
        else:
            notes.append("check (a) skipped: no debug pin data for this board")
        pm = board.get("power_mode")
        if pm:
            ran.append("b")
            a = int(pm["register"], 16)
            raw = elf["data"]
            named = sorted(set(m.group(0).decode() for m in re.finditer(rb"setPowerPolicy(?:STANDBY\d?|STOP\d?|SHUTDOWN)", raw)))
            hit = a in consts
            if hit or named:
                vals = stored_values(a, stores, out)
                syms = elf["syms"]
                dflt = syms.get("Default_Handler")
                gpio = [n for n, v in syms.items() if GPIO_HANDLER.match(n) and v != dflt]
                what = []
                if hit:
                    what.append(f"builds the power-mode register address 0x{a:08x}" + (f" and stores {vals}" if vals else ""))
                if named:
                    what.append("debug info names " + ", ".join(named))
                if not gpio:
                    F.append((1, "b", "the image sets a power mode (" + "; ".join(what) + (", with WFI" if has_wfi else "") +
                                      ") and defines no GPIO interrupt handler, so no GPIO wake source is visible (heuristic)"))
                else:
                    notes.append("sets a power mode and defines GPIO handler(s) " + ", ".join(gpio) + ": wake source not verified")
        else:
            notes.append("check (b) skipped: no power-mode register recorded for this board")
    level = max([f[0] for f in F], default=0)
    if not ran and not F:
        level = 3   # nothing looked at this image: never report that as SAFE
        notes.append(f"no check could run for {board_id}: data/recovery.json has no memory map, debug pin or power-mode data for it")
    return level, F, notes


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    opt = lambda k: argv[argv.index(k) + 1] if k in argv else None
    if "--map" in argv: args.remove(opt("--map"))
    if "--objdump" in argv: args.remove(opt("--objdump"))
    if len(args) != 2:
        print(__doc__)
        return 2
    try:
        level, F, notes = run(args[0], args[1], opt("--map"), opt("--objdump"))
    except SystemExit as e:
        print(e.code, file=sys.stderr)
        return 2
    if "--json" in argv:
        print(json.dumps({"level": level, "findings": F, "notes": notes}))
    else:
        for lv, ck, tx in F:
            print(("REFUSE" if lv == 2 else "WARN  ") + f" ({ck}) {tx}")
        for n in notes:
            print("note:", n)
        print({0: "SAFE: no check fired (this is not proof; the checks are heuristic)", 1: "WARN: review the findings before flashing",
               2: "REFUSE: do not flash this image to this board",
               3: "NOT CHECKED: no check ran for this board, so this says nothing about the image"}[level])
    return level


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
