#!/usr/bin/env python3
"""A small Z80 assembler, only the instructions the port's own CP/M test programs use.
  z80asm.py in.asm out.com
Syntax: one instruction per line, ';' comments, 'label:', 'org n', 'db a,b,'text'', 'dw n', 'ds n', 'equ'.
Numbers: 123, 0x7f, 7fh, 'c', labels, label+n, label-n. Anything not in the tables is an error, not a guess."""
import re, sys

R8 = {"b": 0, "c": 1, "d": 2, "e": 3, "h": 4, "l": 5, "(hl)": 6, "a": 7}
R16 = {"bc": 0, "de": 1, "hl": 2, "sp": 3}
CC = {"nz": 0, "z": 1, "nc": 2, "c": 3, "po": 4, "pe": 5, "p": 6, "m": 7}


def parse_num(tok, syms, pc, final):
    tok = tok.strip()
    m = re.match(r"^(.*?)([+-])(\w+)$", tok)
    if m and not re.match(r"^[0-9a-fA-F]+h$", tok) and not tok.startswith("0x"):
        a = parse_num(m.group(1), syms, pc, final)
        b = parse_num(m.group(3), syms, pc, final)
        return a + b if m.group(2) == "+" else a - b
    if tok == "$":
        return pc
    if re.match(r"^'.'$", tok):
        return ord(tok[1])
    if re.match(r"^0x[0-9a-fA-F]+$", tok):
        return int(tok, 16)
    if re.match(r"^[0-9][0-9a-fA-F]*h$", tok, re.I):
        return int(tok[:-1], 16)
    if re.match(r"^[0-9]+$", tok):
        return int(tok)
    if tok in syms:
        return syms[tok]
    if final:
        raise ValueError("undefined symbol " + tok)
    return 0


def split_args(s):
    out, cur, q = [], "", False
    for ch in s:
        if ch == "'":
            q = not q
        if ch == "," and not q:
            out.append(cur.strip()); cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def enc(mn, args, syms, pc, final):
    n = lambda t: parse_num(t, syms, pc, final)
    w = lambda v: [v & 255, (v >> 8) & 255]
    a = [x.lower() if not x.startswith("'") else x for x in args]
    ind = lambda t: t.startswith("(") and t.endswith(")") and t not in ("(hl)",)
    inner = lambda t: t[1:-1].strip()
    if mn == "nop": return [0]
    if mn == "halt": return [0x76]
    if mn == "ret" and not a: return [0xC9]
    if mn == "ret": return [0xC0 | CC[a[0]] << 3]
    if mn == "ldir": return [0xED, 0xB0]
    if mn == "rra": return [0x1F]
    if mn == "rrca": return [0x0F]
    if mn == "rlca": return [0x07]
    if mn == "cpl": return [0x2F]
    if mn == "ex" and a == ["de", "hl"]: return [0xEB]
    if mn == "xor" and a[0] == "a": return [0xAF]
    if mn == "xor" and a[0] in R8: return [0xA8 | R8[a[0]]]
    if mn in ("or", "and", "cp", "sub") and a[0] in R8:
        return [{"or": 0xB0, "and": 0xA0, "cp": 0xB8, "sub": 0x90}[mn] | R8[a[0]]]
    if mn in ("or", "and", "cp", "sub", "xor"):
        return [{"or": 0xF6, "and": 0xE6, "cp": 0xFE, "sub": 0xD6, "xor": 0xEE}[mn], n(args[0]) & 255]
    if mn == "add" and a[0] == "a":
        if a[1] in R8: return [0x80 | R8[a[1]]]
        return [0xC6, n(args[1]) & 255]
    if mn == "adc" and a[0] == "a" and a[1] in R8: return [0x88 | R8[a[1]]]
    if mn == "add" and a[0] == "hl": return [0x09 | R16[a[1]] << 4]
    if mn == "sbc" and a[0] == "hl": return [0xED, 0x42 | R16[a[1]] << 4]
    if mn == "inc" and a[0] in R16: return [0x03 | R16[a[0]] << 4]
    if mn == "dec" and a[0] in R16: return [0x0B | R16[a[0]] << 4]
    if mn == "inc" and a[0] in R8: return [0x04 | R8[a[0]] << 3]
    if mn == "dec" and a[0] in R8: return [0x05 | R8[a[0]] << 3]
    if mn == "push": return [0xC5 | ({"bc": 0, "de": 1, "hl": 2, "af": 3}[a[0]] << 4)]
    if mn == "pop": return [0xC1 | ({"bc": 0, "de": 1, "hl": 2, "af": 3}[a[0]] << 4)]
    if mn == "in" and a[0] == "a": return [0xDB, n(inner(args[1])) & 255]
    if mn == "out" and a[1] == "a": return [0xD3, n(inner(args[0])) & 255]
    if mn == "djnz": return [0x10, (n(args[0]) - (pc + 2)) & 255]
    if mn == "jr":
        if len(a) == 1: return [0x18, (n(args[0]) - (pc + 2)) & 255]
        return [0x20 | {"nz": 0, "z": 1, "nc": 2, "c": 3}[a[0]] << 3, (n(args[1]) - (pc + 2)) & 255]
    if mn == "jp":
        if len(a) == 1: return [0xC3] + w(n(args[0]))
        return [0xC2 | CC[a[0]] << 3] + w(n(args[1]))
    if mn == "call":
        if len(a) == 1: return [0xCD] + w(n(args[0]))
        return [0xC4 | CC[a[0]] << 3] + w(n(args[1]))
    if mn == "ld":
        d, s = a
        if d in R8 and s in R8 and not (d == "(hl)" and s == "(hl)"): return [0x40 | R8[d] << 3 | R8[s]]
        if d in R8 and not ind(args[1]) and s not in R16: return [0x06 | R8[d] << 3, n(args[1]) & 255]
        if d in R16 and not ind(args[1]): return [0x01 | R16[d] << 4] + w(n(args[1]))
        if d == "a" and ind(s):
            if inner(s) == "de": return [0x1A]
            if inner(s) == "bc": return [0x0A]
            return [0x3A] + w(n(inner(args[1])))
        if s == "a" and ind(d):
            if inner(d) == "de": return [0x12]
            if inner(d) == "bc": return [0x02]
            return [0x32] + w(n(inner(args[0])))
        if d == "hl" and ind(s): return [0x2A] + w(n(inner(args[1])))
        if s == "hl" and ind(d): return [0x22] + w(n(inner(args[0])))
        if d == "de" and ind(s): return [0xED, 0x5B] + w(n(inner(args[1])))
        if s == "de" and ind(d): return [0xED, 0x53] + w(n(inner(args[0])))
        if d == "bc" and ind(s): return [0xED, 0x4B] + w(n(inner(args[1])))
        if s == "bc" and ind(d): return [0xED, 0x43] + w(n(inner(args[0])))
    raise ValueError("cannot encode: %s %s" % (mn, ", ".join(args)))


def assemble(text):
    lines = []
    for raw in text.splitlines():
        line, q = "", False
        for ch in raw:
            if ch == "'":
                q = not q
            if ch == ";" and not q:
                break
            line += ch
        line = line.strip()
        if line:
            lines.append(line)
    syms = {}
    out = None
    for final in (False, True):
        pc, org, out = 0x100, 0x100, bytearray()
        for line in lines:
            m = re.match(r"^(\w+):\s*(.*)$", line)
            if m:
                syms[m.group(1)] = pc
                line = m.group(2)
                if not line:
                    continue
            m = re.match(r"^(\w+)\s+equ\s+(.*)$", line, re.I)
            if m:
                syms[m.group(1)] = parse_num(m.group(2), syms, pc, final)
                continue
            parts = line.split(None, 1)
            mn = parts[0].lower()
            args = split_args(parts[1]) if len(parts) > 1 else []
            if mn == "org":
                pc = org = parse_num(args[0], syms, pc, final)
                continue
            if mn == "db":
                b = bytearray()
                for t in args:
                    if len(t) >= 2 and t[0] == "'" and t[-1] == "'" and len(t) != 3:
                        b += t[1:-1].encode("latin-1")
                    else:
                        b.append(parse_num(t, syms, pc, final) & 255)
                out += b; pc += len(b); continue
            if mn == "dw":
                for t in args:
                    v = parse_num(t, syms, pc, final); out += bytes([v & 255, (v >> 8) & 255]); pc += 2
                continue
            if mn == "ds":
                k = parse_num(args[0], syms, pc, final); out += bytes(k); pc += k; continue
            b = bytes(enc(mn, args, syms, pc, final))
            out += b; pc += len(b)
    return bytes(out)


if __name__ == "__main__":
    open(sys.argv[2], "wb").write(assemble(open(sys.argv[1]).read()))
