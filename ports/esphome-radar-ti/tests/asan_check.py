#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Does an empty C++ program built with -fsanitize=address run on this Mac? Writes logs/asan-empty-program.txt.
The child is killed by subprocess on the time limit (by its own process id)."""
import os, subprocess, tempfile, time, datetime
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
out = ["# %s empty program built with AddressSanitizer, time limit 40 s per step" % datetime.date.today()]
with tempfile.TemporaryDirectory() as d:
    open(os.path.join(d, "empty.cpp"), "w").write("int main() { return 0; }\n")
    for name, cmd in (("compile", ["clang++", "-fsanitize=address", os.path.join(d, "empty.cpp"), "-o", os.path.join(d, "empty")]),
                      ("run", [os.path.join(d, "empty")])):
        out.append("$ " + " ".join(["clang++ -fsanitize=address empty.cpp -o empty"] if name == "compile" else ["./empty"]))
        t = time.time()
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
            out.append("%s: exit %d after %.1f s %s" % (name, r.returncode, time.time() - t, r.stderr.strip()[:200]))
        except subprocess.TimeoutExpired:
            out.append("%s: no exit after 40 s, stopped" % name)
open(os.path.join(root, "logs/asan-empty-program.txt"), "w").write("\n".join(out) + "\n")
print("\n".join(out))
