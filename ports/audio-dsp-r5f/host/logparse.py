import re, struct, numpy as np
def parse(path):
    """-> (T lines {name: dict}, OUT blocks {name: list of hex tokens}, other lines {key: line})"""
    T = {}; OUT = {}; cur = None; other = []
    for l in open(path, errors="replace"):
        l = l.rstrip("\n")
        if l.startswith("T "):
            d = dict(re.findall(r"(\w+)=(\S+)", l)); T[d["name"]] = {k: (int(v) if v.lstrip("-").isdigit() else v) for k, v in d.items()}
        elif l.startswith("OUT ") : cur = l.split()[1]; OUT[cur] = []
        elif l.startswith("OUTEND"): cur = None
        elif l.startswith("O ") and cur: OUT[cur] += l.split()[1:]
        else: other.append(l)
    return T, OUT, other
def f32(tokens): return np.array([struct.unpack("<f", struct.pack("<I", int(t, 16)))[0] for t in tokens], dtype=np.float32)
def s16(tokens): return np.array([struct.unpack("<h", struct.pack("<H", int(t, 16)))[0] for t in tokens], dtype=np.int16)
