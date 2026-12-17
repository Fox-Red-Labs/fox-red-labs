#!/usr/bin/env python3
"""Read the NONMAIN boot configuration of an MSPM33C321A and say what it does.

Reads only files; it never opens a probe and never writes anything.

  nonmain_check.py <file> [<file> ...]       print every field, both CRCs and the flags
  nonmain_check.py --diff <old> <new>        list the fields that differ
  nonmain_check.py --map <image>.map         does the image put bytes in NONMAIN?
  nonmain_check.py --json <file>             the same report as JSON

<file> is any of: an 8,192-byte NONMAIN dump (base 0x80100000), a 2,048-byte dump of the
sector at 0x80101800, a 336-byte BCR or an 80-byte BSL structure (told apart by size), an
Intel hex file, or an ELF object or image with .BCRConfig and .BSLConfig sections.

Exit code: 0 the fields parse and the CRCs match, with nothing to flag; 1 warnings; 2 an
error (a CRC that does not match, or a setting the tool derives from its name to remove the
way back). 0 does not mean writing the file to a chip is safe.

Layout source: NonMain.h.xdt in the MSPM33 SDK (source/ti/driverlib/.meta/nonmain/), the
BCR_Config and BSL_Config structs, packed. The CRC is the SysConfig NONMAIN module's:
an inverted CRC-32 over the structure without its last word, stored little-endian.
Only the bad-CRC rule is checked against a TI document (MSPM33 C3-Series Technical Reference
Manual, SLAU962B, section 2.6.1.8). Every other flag names the SDK define it reads and says
"not checked against a document" for what the chip does with it.
"""
import json
import struct
import sys
import zlib

NM_BASE = 0x80100000
BCR_ADDR = 0x80101800
BSL_ADDR = 0x80101C00
BCR_LEN = 336
BSL_LEN = 80

# ---- value tables (names from the SDK's NonMain.h.xdt defines) -----------------------------
DEBUG = {0xAABB: "level 0 (open)", 0xCCDD: "level 1", 0xDDCC: "level 2", 0x5522: "disabled"}
ENDIS_AA = {0xAABB: "enabled", 0x5522: "disabled"}          # SWD port, BSL pin invoke, bootloader
ENDIS_AA_PW = {0xAABB: "enabled", 0x5522: "disabled", 0xCCDD: "enabled with password"}
HOLD = {0xAABB: "off", 0x5522: "on"}
CSC = {0xAABB: "no customer secure code", 0x5522: "customer secure code exists"}
SWAP = {0xAABB: "off", 0xFFFF: "on"}
FASTBOOT = {0xFFFF: "off", 0xAABB: "on"}
SECBOOT = {0xFFFF: "off", 0xAABB: "CRC check of the application", 0xCCDD: "hash check of the application"}
NMWP = {0xAABB: "off", 0x5522: "on (NONMAIN cannot be rewritten)"}
READOUT = {0xAABB: "memory readout allowed", 0x5522: "memory readout refused"}
ALERT = {0xAABB: "factory reset", 0xCCDD: "BSL disabled", 0xFFFF: "ignored"}
BAUD = {1: 4800, 2: 9600, 3: 19200, 4: 38400, 5: 57600, 6: 115200, 7: 1000000, 8: 2000000, 9: 3000000}


def u16(b, o): return struct.unpack_from("<H", b, o)[0]
def u32(b, o): return struct.unpack_from("<I", b, o)[0]


def crc_nm(data):
    """SysConfig NONMAIN CRC: inverted CRC-32 (JAMCRC)."""
    return (zlib.crc32(data) & 0xFFFFFFFF) ^ 0xFFFFFFFF


def pw_state(words):
    if all(w == 0xFFFFFFFF for w in words):
        return "all ones (not set)"
    if all(w == 0 for w in words):
        return "all zeros"
    return "set (not shown)"


def prot_ranges(a, b, nsec=32, sec_kb=2):
    """Write/erase protection: bit n of A is sector n, bit n of B is block n; 0 means protected."""
    secs = [n for n in range(nsec) if not (a >> n) & 1]
    blocks = [n for n in range(32) if not (b >> n) & 1]
    return secs, blocks


def spans(nums):
    out, i = [], 0
    while i < len(nums):
        j = i
        while j + 1 < len(nums) and nums[j + 1] == nums[j] + 1:
            j += 1
        out.append(f"{nums[i]}" if i == j else f"{nums[i]}-{nums[j]}")
        i = j + 1
    return ",".join(out)


# ---- loading ----------------------------------------------------------------------------------
def load_hex(path):
    mem, base = {}, 0
    for line in open(path):
        line = line.strip()
        if not line.startswith(":"):
            continue
        n = int(line[1:3], 16); addr = int(line[3:7], 16); t = int(line[7:9], 16)
        data = bytes.fromhex(line[9:9 + 2 * n])
        if t == 0:
            for i, v in enumerate(data):
                mem[base + addr + i] = v
        elif t == 4:
            base = int.from_bytes(data, "big") << 16
        elif t == 2:
            base = int.from_bytes(data, "big") << 4
    return mem


def load_elf(raw):
    if raw[4] != 1 or raw[5] != 1:
        raise ValueError("only 32-bit little-endian ELF is read")
    shoff = u32(raw, 0x20); shentsize = u16(raw, 0x2E); shnum = u16(raw, 0x30); shstrndx = u16(raw, 0x32)
    secs = []
    for i in range(shnum):
        o = shoff + i * shentsize
        secs.append(struct.unpack_from("<IIIIIIIIII", raw, o))  # name type flags addr off size ...
    stro = secs[shstrndx][4]
    found = {}
    for s in secs:
        nm = raw[stro + s[0]: raw.index(b"\0", stro + s[0])].decode()
        if nm in (".BCRConfig", ".BSLConfig") and s[1] != 8:  # not NOBITS
            found[nm] = raw[s[4]: s[4] + s[5]]
    return found


def load(path):
    """Return {'bcr': bytes|None, 'bsl': bytes|None, 'nonmain': bytes|None, 'kind': str}."""
    raw = open(path, "rb").read()
    out = {"bcr": None, "bsl": None, "nonmain": None, "kind": ""}
    if raw[:4] == b"\x7fELF":
        f = load_elf(raw)
        out.update(bcr=f.get(".BCRConfig"), bsl=f.get(".BSLConfig"), kind="ELF sections")
    elif raw[:1] == b":":
        mem = load_hex(path)
        def grab(a, n):
            return bytes(mem[a + i] for i in range(n)) if all(a + i in mem for i in range(n)) else None
        out.update(bcr=grab(BCR_ADDR, BCR_LEN), bsl=grab(BSL_ADDR, BSL_LEN), kind="Intel hex")
    elif len(raw) == 8192:
        out.update(bcr=raw[0x1800:0x1800 + BCR_LEN], bsl=raw[0x1C00:0x1C00 + BSL_LEN], nonmain=raw, kind="8 kB NONMAIN dump")
    elif len(raw) == 2048:
        out.update(bcr=raw[:BCR_LEN], bsl=raw[0x400:0x400 + BSL_LEN], kind="2 kB sector dump")
    elif len(raw) == BCR_LEN:
        out.update(bcr=raw, kind="BCR structure")
    elif len(raw) == BSL_LEN:
        out.update(bsl=raw, kind="BSL structure")
    else:
        raise ValueError(f"{len(raw)} bytes: not a NONMAIN dump (8192, 2048, 336 or 80), hex or ELF")
    return out


# ---- decoding -----------------------------------------------------------------------------------
def decode_bcr(b):
    """List of (field, address, raw value text, meaning) plus a dict of raw values."""
    A = BCR_ADDR
    v = {}
    rows = []

    def add(name, off, size, table=None, note=""):
        val = u16(b, off) if size == 2 else u32(b, off) if size == 4 else b[off]
        v[name] = val
        txt = table.get(val, "NOT A DEFINED VALUE") if table else note
        rows.append((name, A + off, f"0x{val:0{size * 2}X}", txt))

    add("BCR_CONFIG_ID", 0, 4, None, "structure signature")
    add("DEBUG_ACCESS", 4, 2, DEBUG)
    add("SWDP_MODE", 6, 2, ENDIS_AA)
    add("BSL_PIN_INVOKE", 8, 2, ENDIS_AA)
    add("DEBUG_HOLD", 10, 2, HOLD)
    add("CSC_EXISTS", 12, 2, CSC)
    add("FLASH_BANK_SWAP_POLICY", 14, 2, SWAP)
    add("FAST_BOOT_MODE", 16, 2, FASTBOOT)
    add("BOOTLOADER_MODE", 18, 2, ENDIS_AA)
    add("MASS_ERASE_MODE", 20, 2, ENDIS_AA_PW)
    add("FACTORY_RESET_MODE", 22, 2, ENDIS_AA_PW)
    for i, nm in enumerate(["MASS_ERASE", "FACTORY_RESET", "DEBUG_LOCK", "DEBUG_NS_LOCK", "RSVD_PSWD"]):
        w = [u32(b, 24 + 32 * i + 4 * k) for k in range(8)]
        v["PW_" + nm] = w
        rows.append(("PASSWORD." + nm, A + 24 + 32 * i, "8 words", pw_state(w)))
    add("SECURE_BOOT_MODE", 184, 2, SECBOOT)
    add("USER_SECURE_APP_START_ADDR", 188, 4, None, "start of the secure application")
    add("USER_SECURE_APP_LENGTH", 192, 4, None, "length of the secure application")
    h = [u32(b, 196 + 4 * k) for k in range(8)]
    v["USER_SECURE_APP_HASH"] = h
    rows.append(("USER_SECURE_APP_HASH", A + 196, "8 words", "all ones (not set)" if all(x == 0xFFFFFFFF for x in h) else "set"))
    add("BANK0_NM_USER_CONFIG", 228, 2, NMWP)
    for bank, off in (("BANK0", 232), ("BANK1", 260)):
        for k, nm in enumerate(["WRITE_ERASE_PROTECTION_A", "WRITE_ERASE_PROTECTION_B", "SECURITY_PROTECTION_A",
                                "SECURITY_PROTECTION_B", "PRIVILEGE_PROTECTION_A", "PRIVILEGE_PROTECTION_B"]):
            val = u32(b, off + 4 * k)
            v[f"{bank}.{nm}"] = val
            note = ""
            if nm.startswith("WRITE_ERASE_PROTECTION"):
                secs, blocks = prot_ranges(val if nm.endswith("A") else 0xFFFFFFFF, val if nm.endswith("B") else 0xFFFFFFFF)
                lst = secs if nm.endswith("A") else blocks
                note = ("nothing protected" if not lst else
                        ("sectors " if nm.endswith("A") else "blocks ") + spans(lst) + " protected (bit 0 = protected)")
            rows.append((f"{bank}.{nm}", A + off + 4 * k, f"0x{val:08X}", note))
    for k, nm in enumerate(["WRITE_ERASE_PROTECTION", "SECURITY_PROTECTION", "PRIVILEGE_PROTECTION"]):
        val = u32(b, 288 + 4 * k)
        v["DBANK." + nm] = val
        rows.append(("DBANK." + nm, A + 288 + 4 * k, f"0x{val:08X}", "bit 0 = protected" if nm.startswith("WRITE") else ""))
    for k, nm in enumerate(["SYSPLL_CONFIG", "SYSPLL_CONFIG_QDIV", "SYSPLL_CONFIG_RDIV", "SYSPLL_SOURCE",
                            "SYSPLL_SETTLING_TIME", "HFXT_STARTUP_MONITOR_TIME"]):
        add(nm, 304 + k, 1, None, "")
    got = u32(b, 332)
    calc = crc_nm(b[:332])
    v["CRC"] = got; v["CRC_calc"] = calc
    rows.append(("CRC", A + 332, f"0x{got:08X}", "matches" if got == calc else f"WRONG, the data gives 0x{calc:08X}"))
    return rows, v


def decode_bsl(b):
    A = BSL_ADDR
    v = {}
    rows = []
    v["BSL_CONFIG_ID"] = u32(b, 0)
    rows.append(("BSL_CONFIG_ID", A, f"0x{v['BSL_CONFIG_ID']:08X}", "structure signature"))
    pins = ["UART_RXD", "UART_TXD", "I2C_SDA", "I2C_SCL", "MCAN_RX", "MCAN_TX"]
    for i, p in enumerate(pins):
        pad, mux = b[4 + 2 * i], b[5 + 2 * i]
        v["PIN_" + p] = (pad, mux)
        rows.append((f"BLINTERFACE_PINS.{p}", A + 4 + 2 * i, f"pad {pad}, mux {mux}", ""))
    v["BSLPIN_INVOKE"] = (b[16], b[17])
    rows.append(("BSLPIN_INVOKE", A + 16, f"0x{b[16]:02X} 0x{b[17]:02X}", "invoke pin data 0 and 1"))
    v["READOUT"] = u16(b, 18)
    rows.append(("READOUT", A + 18, f"0x{v['READOUT']:04X}", READOUT.get(v["READOUT"], "NOT A DEFINED VALUE")))
    w = [u32(b, 20 + 4 * k) for k in range(8)]
    v["PASSWORD"] = w
    rows.append(("PASSWORD", A + 20, "8 words", pw_state(w)))
    rows.append(("APP_REV_POINTER", A + 52, f"0x{u32(b, 52):08X}", ""))
    v["SECURITY_ALERT_LEVEL"] = u16(b, 56)
    rows.append(("SECURITY_ALERT_LEVEL", A + 56, f"0x{v['SECURITY_ALERT_LEVEL']:04X}",
                 "wrong BSL password: " + ALERT.get(v["SECURITY_ALERT_LEVEL"], "NOT A DEFINED VALUE")))
    v["UART_BAUD_RATE"] = u16(b, 58)
    rows.append(("UART_BAUD_RATE", A + 58, f"0x{v['UART_BAUD_RATE']:04X}", f"{BAUD.get(v['UART_BAUD_RATE'], '?')} baud"))
    rows.append(("I2C_SLAVE_ADDR", A + 60, f"0x{u16(b, 60):04X}", ""))
    got = u32(b, 76); calc = crc_nm(b[:76])
    v["CRC"] = got; v["CRC_calc"] = calc
    rows.append(("CRC", A + 76, f"0x{got:08X}", "matches" if got == calc else f"WRONG, the data gives 0x{calc:08X}"))
    return rows, v


# ---- flags --------------------------------------------------------------------------------------
def flags_bcr(v):
    """(severity, text, source). ERROR = removes the way back or stops the boot; WARN = costs something."""
    f = []
    if v["CRC"] != v["CRC_calc"]:
        f.append(("ERROR", "BCR CRC does not match: the boot ROM reports a boot configuration error and retries 3 times, then does not start the application until a power-on or brown-out reset (TRM SLAU962B section 2.6.1.8).", "TRM SLAU962B 2.6.1.8"))
    for k in ("DEBUG_ACCESS", "SWDP_MODE", "BSL_PIN_INVOKE", "BOOTLOADER_MODE", "MASS_ERASE_MODE", "FACTORY_RESET_MODE"):
        pass
    dbg_off = v["DEBUG_ACCESS"] == 0x5522 or v["SWDP_MODE"] == 0x5522
    me_off = v["MASS_ERASE_MODE"] == 0x5522
    fr_off = v["FACTORY_RESET_MODE"] == 0x5522
    bsl_off = v["BOOTLOADER_MODE"] == 0x5522
    if v["SWDP_MODE"] == 0x5522:
        f.append(("WARN", "SWD port disabled (BC_CFG_SW_DP_DIS). Not checked against a document: what this leaves reachable.", "SDK BC_CFG_SW_DP_DIS"))
    if v["DEBUG_ACCESS"] in (0xCCDD, 0xDDCC):
        f.append(("WARN", "Debug access level above 0 (BC_CFG_DEBUG_L1 or BC_CFG_DEBUG_L2). Not checked against a document: what a level hides.", "SDK BC_CFG_DEBUG_L1/L2"))
    if v["DEBUG_ACCESS"] == 0x5522:
        f.append(("WARN", "Debug access disabled (BC_CFG_DEBUG_DIS). Not checked against a document: what this leaves reachable.", "SDK BC_CFG_DEBUG_DIS"))
    if dbg_off and me_off and fr_off:
        f.append(("ERROR", "Debug off AND mass erase off AND factory reset off: derived from the setting names (BC_CFG_DEBUG_DIS, BC_CFG_MASS_ERASE_DIS, BC_CFG_FACTORY_RESET_DIS) to leave no way to recover the chip over SWD. Not checked against a document, not run on a chip.", "derived from names"))
    elif me_off and fr_off:
        f.append(("WARN", "Mass erase and factory reset both disabled (BC_CFG_MASS_ERASE_DIS, BC_CFG_FACTORY_RESET_DIS). Derived from the setting names; not checked against a document.", "derived from names"))
    if dbg_off and bsl_off:
        f.append(("WARN", "Debug and bootloader both off (BC_CFG_BOOTLOADER_MODE_DIS). Derived from the setting names; not checked against a document.", "derived from names"))
    if v["MASS_ERASE_MODE"] not in ENDIS_AA_PW or v["FACTORY_RESET_MODE"] not in ENDIS_AA_PW:
        f.append(("ERROR", "A mass erase or factory reset mode holds a value the SDK does not define.", "SDK NonMain.h.xdt"))
    for k, tab in (("DEBUG_ACCESS", DEBUG), ("SWDP_MODE", ENDIS_AA), ("CSC_EXISTS", CSC), ("FLASH_BANK_SWAP_POLICY", SWAP),
                   ("SECURE_BOOT_MODE", SECBOOT), ("BANK0_NM_USER_CONFIG", NMWP)):
        if v[k] not in tab:
            f.append(("ERROR", f"{k} holds 0x{v[k]:X}, not a value the SDK defines.", "SDK NonMain.h.xdt"))
    if v["FLASH_BANK_SWAP_POLICY"] == 0xFFFF:
        f.append(("WARN", "Flash bank swap policy on (BC_CFG_FLASH_BS_EN). Not checked against a document: what it does to rewriting NONMAIN.", "SDK BC_CFG_FLASH_BS_EN"))
    if v["CSC_EXISTS"] == 0x5522:
        f.append(("WARN", "Customer secure code exists (BC_CFG_CSC_EXIST). Not checked against a document: what the boot ROM does with it, or what happens when no such code is in flash.", "SDK BC_CFG_CSC_EXIST"))
    if v["SECURE_BOOT_MODE"] in (0xAABB, 0xCCDD):
        f.append(("WARN", "Secure boot on (BC_CFG_SECURE_BOOT_CRC_EN or BC_CFG_SECURE_BOOT_HASH_EN). Not checked against a document: what the boot ROM checks or refuses.", "SDK BC_CFG_SECURE_BOOT_*"))
    if v["BANK0_NM_USER_CONFIG"] == 0x5522:
        f.append(("WARN", "NONMAIN write protection on (BC_CFG_NONMAIN_WRITE_PROTECT_EN). Not checked against a document, not run on a chip: whether this configuration can still be rewritten.", "SDK BC_CFG_NONMAIN_WRITE_PROTECT_EN"))
    secs, _ = prot_ranges(v["BANK0.WRITE_ERASE_PROTECTION_A"], 0xFFFFFFFF)
    if secs:
        f.append(("WARN", f"Bank 0 sectors {spans(secs)} are write/erase protected (2 kB each from 0x10000000): a debugger or recovery script that writes there is refused. Measured on this board with sectors 0-31 (ports/nonmain-mspm33).", "ports/nonmain-mspm33/README.md"))
    secs1, _ = prot_ranges(v["BANK1.WRITE_ERASE_PROTECTION_A"], 0xFFFFFFFF)
    if secs1:
        f.append(("WARN", f"Bank 1 sectors {spans(secs1)} are write/erase protected (field name WRITE_ERASE_PROTECTION_A of bank 1). Not measured on this board.", "SDK NonMain.h.xdt"))
    for nm in ("MASS_ERASE", "FACTORY_RESET"):
        mode = v["MASS_ERASE_MODE" if nm == "MASS_ERASE" else "FACTORY_RESET_MODE"]
        if mode == 0xCCDD and all(x == 0xFFFFFFFF for x in v["PW_" + nm]):
            f.append(("WARN", f"{nm} needs a password but the password is all ones; the password nobody can type is what is stored.", "derived from names"))
    if v["DEBUG_HOLD"] == 0x5522:
        f.append(("INFO", "Debug hold on (BC_CFG_DEBUG_HOLD_EN). Not checked against a document: what it does at reset.", "SDK BC_CFG_DEBUG_HOLD_EN"))
    return f


def flags_bsl(v):
    f = []
    if v["CRC"] != v["CRC_calc"]:
        f.append(("ERROR", "BSL CRC does not match.", "derived"))
    if v["SECURITY_ALERT_LEVEL"] == 0xAABB:
        f.append(("INFO", "SECURITY_ALERT_LEVEL is BSL_CFG_SECURITY_FACTORY_RESET. Not checked against a document: what a wrong BSL password triggers and what that erases.", "SDK BSL_CFG_SECURITY_FACTORY_RESET"))
    if v["READOUT"] == 0x5522:
        f.append(("INFO", "BSL memory readout refused (BSL_CFG_MEMORY_READOUT_DISABLE).", "SDK BSL_CFG_MEMORY_READOUT_DISABLE"))
    return f


# ---- reports ------------------------------------------------------------------------------------
def report(path, as_json=False):
    d = load(path)
    out = {"file": path, "kind": d["kind"], "bcr": None, "bsl": None, "flags": []}
    lines = [f"{path}  ({d['kind']})"]
    if d["bcr"] is not None:
        if len(d["bcr"]) != BCR_LEN:
            lines.append(f"  BCR is {len(d['bcr'])} bytes, expected {BCR_LEN}: layout of another SDK version?")
            out["flags"].append(("ERROR", f"BCR size {len(d['bcr'])}, expected {BCR_LEN}", "derived"))
        else:
            rows, v = decode_bcr(d["bcr"])
            out["bcr"] = rows
            fl = flags_bcr(v)
            out["flags"] += fl
            lines.append("  BCR (0x80101800, 336 bytes)")
            for r in rows:
                lines.append(f"    {r[1]:#010x}  {r[0]:<34} {r[2]:<12} {r[3]}")
    if d["bsl"] is not None and len(d["bsl"]) == BSL_LEN:
        rows, v = decode_bsl(d["bsl"])
        out["bsl"] = rows
        out["flags"] += flags_bsl(v)
        lines.append("  BSL (0x80101C00, 80 bytes)")
        for r in rows:
            lines.append(f"    {r[1]:#010x}  {r[0]:<34} {r[2]:<12} {r[3]}")
    elif d["bsl"] is not None:
        out["flags"].append(("ERROR", f"BSL size {len(d['bsl'])}, expected {BSL_LEN}", "derived"))
    if d["bcr"] is None and d["bsl"] is None:
        out["flags"].append(("INFO", "No BCR or BSL content in this file: it does not write NONMAIN.", "derived"))
    sev = {"ERROR": 2, "WARN": 1, "INFO": 0}
    lines.append("  Flags (exit 0 means the fields parse and the CRCs match, not that writing this is safe)")
    if not out["flags"]:
        lines.append("    none")
    for s, t, src in sorted(out["flags"], key=lambda x: -sev[x[0]]):
        lines.append(f"    {s:<5} {t}  [{src}]")
    worst = max([sev[s] for s, _, _ in out["flags"]] + [0])
    out["worst"] = worst
    return out, "\n".join(lines), worst


def fields_of(path):
    d = load(path)
    m = {}
    if d["bcr"] and len(d["bcr"]) == BCR_LEN:
        for r in decode_bcr(d["bcr"])[0]:
            m["BCR." + r[0]] = (r[1], r[2], r[3])
    if d["bsl"] and len(d["bsl"]) == BSL_LEN:
        for r in decode_bsl(d["bsl"])[0]:
            m["BSL." + r[0]] = (r[1], r[2], r[3])
    return m


def diff(a, b):
    fa, fb = fields_of(a), fields_of(b)
    n = 0
    for k in fa:
        if k in fb and fa[k][1:] != fb[k][1:]:
            n += 1
            print(f"{k} at {fa[k][0]:#010x}: {fa[k][1]} ({fa[k][2]}) -> {fb[k][1]} ({fb[k][2]})")
    print(f"{n} fields differ")
    return 0 if n == 0 else 1


def check_map(path):
    """A TI linker map lists memory regions (BCR_CONFIG at 0x80101800, BSL_CONFIG at 0x80101C00)
    with their used size, and output sections by address. Bytes used in either place mean the
    image writes NONMAIN."""
    hit, seen = 0, 0
    for line in open(path, errors="replace"):
        p = line.split()
        if len(p) >= 4 and p[0] in ("BCR_CONFIG", "BSL_CONFIG"):
            used = int(p[3], 16); seen += 1
            print(f"{p[0]} origin {p[1]} used 0x{used:X}")
            hit += used
        elif len(p) >= 3 and p[0].lower() in ("80101800", "80101c00") and p[1].lower() not in ("00000000",):
            try:
                n = int(p[1], 16)
            except ValueError:
                continue
            if n:
                print(f"section at 0x{p[0]}: {n} bytes ({p[2] if len(p) > 2 else ''})")
                hit += n; seen += 1
    if not seen:
        print("no NONMAIN region or section in this map")
    print("this image WRITES NONMAIN" if hit else "this image leaves NONMAIN alone")
    return 1 if hit else 0


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if argv[0] == "--diff" and len(argv) == 3:
        return diff(argv[1], argv[2])
    if argv[0] == "--map" and len(argv) == 2:
        return check_map(argv[1])
    as_json = argv[0] == "--json"
    files = argv[1:] if as_json else argv
    worst = 0
    for f in files:
        try:
            out, text, w = report(f)
        except (ValueError, OSError, struct.error) as e:
            print(f"{f}: cannot read: {e}")
            worst = max(worst, 2)
            continue
        worst = max(worst, w)
        if as_json:
            print(json.dumps(out, indent=1, default=str))
        else:
            print(text)
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
