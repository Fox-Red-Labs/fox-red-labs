#!/usr/bin/env python3
"""The Mac side of the comparison, written to logs/: what mruby/c (POSIX build of the same VM) prints for every test, how CRuby differs, and the list of
statements mruby/c cannot run.   mac_reference.py <mrubyc-ref> <mrb-dir>
  logs/mac-tests.txt      one line per test: lines printed, lines that differ from CRuby
  logs/cruby-diff.txt     the differing lines, test by test (< mruby/c, > CRuby)
  logs/unsupported.txt    each statement of ruby/wide that mruby/c could not run: file, line, the exception class, the statement, and whether CRuby ran it
  logs/mac-probes.txt     the probe programs on the Mac build and on upstream's own sample runner (exit status)"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.join(HERE, ".."); LOGS = os.path.join(PORT, "logs"); RB = os.path.join(PORT, "ruby")
ref, mdir = sys.argv[1:3]
def run(cmd, **kw): return subprocess.run(cmd, capture_output=True, text=True, timeout=60, **kw)
tests = sorted(f[:-3] for f in os.listdir(os.path.join(RB, "tests")) if f.endswith(".rb"))
mt, cd = open(os.path.join(LOGS, "mac-tests.txt"), "w"), open(os.path.join(LOGS, "cruby-diff.txt"), "w")
mt.write("CRuby is %s\n" % run(["ruby", "-v"]).stdout.strip())
for n in tests:
    if n.startswith(("t10", "t11", "t12")): continue          # tasks and board classes have no CRuby counterpart
    r = run([ref, os.path.join(mdir, n + ".mrb")]).stdout.split("\n")
    c = run(["ruby", "-W0", os.path.join(RB, "tests", n + ".rb")]).stdout.split("\n")
    diffs = [(i + 1, a, b) for i, (a, b) in enumerate(zip(r, c)) if a != b]
    if len(r) != len(c): diffs.append((0, "%d lines" % len(r), "%d lines" % len(c)))
    mt.write("%-18s mruby/c printed %3d lines; %2d differ from CRuby\n" % (n, len([x for x in r if x]), len(diffs)))
    for i, a, b in diffs: cd.write("%s line %d\n  < %s\n  > %s\n" % (n, i, a, b))
# unsupported statements
un = open(os.path.join(LOGS, "unsupported.tsv")).read().split("\n")
out = open(os.path.join(LOGS, "unsupported.txt"), "w")
out.write("file\tline in ruby/wide\terror on mruby/c (Mac and board)\tCRuby ran it\tstatement\n")
byfile = {}
for l in un:
    if l.strip():
        f, ln, cls = l.split("\t"); byfile.setdefault(f, []).append((int(ln), cls))
for f, items in sorted(byfile.items()):
    src = os.path.join(RB, "wide", f + ".rb")
    lst = dict((int(x.split("\t")[0]), x.split("\t", 1)[1]) for x in run(["ruby", "-W0", os.path.join(HERE, "wrap.rb"), "--list", src]).stdout.strip().split("\n"))
    w = run(["ruby", "-W0", os.path.join(HERE, "wrap.rb"), src]).stdout
    open("/tmp/_w.rb", "w").write(w)
    cr = run(["ruby", "-W0", "/tmp/_w.rb"]).stdout
    cr_fail = set(int(x.split()[1][1:]) for x in cr.split("\n") if x.startswith("!! L"))
    for ln, cls in items:
        out.write("%s\t%d\t%s\t%s\t%s\n" % (f, ln, cls, "no" if ln in cr_fail else "yes", lst.get(ln, "")))
# probes
pr = open(os.path.join(LOGS, "mac-probes.txt"), "w")
for n in sorted(f[:-4] for f in os.listdir(mdir) if f.startswith("p0") and f.endswith(".mrb")):
    if n == "p03_out_of_memory": continue
    r = run([ref, os.path.join(mdir, n + ".mrb")])
    pr.write("%s: mruby/c 4.0.0 POSIX build of this port: exit status %d (%s)\n" % (n, r.returncode, "killed by signal %d" % -r.returncode if r.returncode < 0 else "normal"))
    up = os.environ.get("UPSTREAM_SAMPLE")
    if up and os.path.exists(up):
        r = run([up, os.path.join(mdir, n + ".mrb")]); pr.write("%s: upstream sample_scheduler, default config: exit status %d\n" % (n, r.returncode))
