#!/usr/bin/env python3
"""Stack use of Berry's parser per nesting level on the LP-MSPM0L2228, measured with the painted stack.

  depth_probe.py <label> <first N> <last N>      (needs PROBE_SERIAL; the image is already flashed; REFLASH=<image> flashes it again after a fault)

For each shape (nested parentheses, nested `if` blocks, nested list literals) and each nesting N, the board is restarted
(\\x01R), the script is run once through the streaming loader and once typed at the prompt, and the stack bytes never
used are read back (\\x01H). Prints one CSV line per case: label,mode,shape,N,rc,stack_unused,output.
"""
import os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from console import Console
from berry_host import stream_test, heap_report, norm, type_line

SHAPES = {
    "paren": lambda n: "var x = " + "(" * n + "1" + ")" * n,
    "if":    lambda n: "if true " * n + "end " * n,
    "list":  lambda n: "var x = " + "[" * n + "]" * n,
    "map":   lambda n: "var x = " + "{1:" * n + "1" + "}" * n,
    "call":  lambda n: "def f(x) return x end " + "f(" * n + "1" + ")" * n,
    "lambda": lambda n: "var x = " + "/x -> " * n + "1",
    "ternary": lambda n: "var x = " + "1 ? " * n + "1" + " : 2" * n,
    "unary": lambda n: "var x = " + "-" * n + "1",
    "not":   lambda n: "var x = " + "!" * n + "1",
    "while": lambda n: "while false " * n + "end " * n,
    "def":   lambda n: "def f() " * n + "end " * n,
    "mix":   lambda n: "var x = " + "".join(["(", "[", "{1:", "/x -> "][i % 4] for i in range(n)) + "1" + "".join([")", "]", "}", ""][i % 4] for i in reversed(range(n))),
}
ONLY = os.environ.get("SHAPES")             # comma list to run fewer shapes
MODES = os.environ.get("MODES", "stream,typed").split(",")


def restart(con):
    con.write("\x01R\r"); con.until(re.compile(rb"\x01H [^\n]*\n"), 15); con.until(b"> ", 5)


def main():
    label, nlo, nmax = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    reflash = os.environ.get("REFLASH")      # image to flash again after a hard fault (the chip stops in its fault handler)
    con = Console(); con.drain(0.5)
    ns = list(range(nlo, nmax + 1))
    for mode in MODES:
        for shape, mk in SHAPES.items():
            if ONLY and shape not in ONLY.split(","): continue
            for n in ns:
                src = mk(n)
                if mode == "typed" and len(src) > 190: continue     # the board's line buffer is 200 bytes
                try:
                    restart(con)
                    if mode == "stream":
                        out, rc, ms = stream_test(con, "d.be", src.encode(), timeout=12)
                    else:
                        out, _ = type_line(con, src, timeout=12); rc = 0
                    out = out.strip().replace("\n", " | ")[:90]
                    h = heap_report(con)
                    print("%s,%s,%s,%d,%d,%d,%s" % (label, mode, shape, n, rc, h["stack_unused"], out), flush=True)
                except Exception as e:
                    print("%s,%s,%s,%d,FAULT,,%s" % (label, mode, shape, n, norm(con.buf + b"")[-200:].replace("\n", " | ") or str(e)[:100]), flush=True)
                    con.drain(0.5); con.buf = b""
                    if not reflash: return
                    os.close(con.fd)
                    subprocess.run(["bash", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "mspm0l2228", "bench", "dsflash.sh"), reflash], check=True, capture_output=True)
                    con = Console(); con.drain(1.0)

main()
