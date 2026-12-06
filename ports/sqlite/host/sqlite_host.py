#!/usr/bin/env python3
"""Drive the SQLite image on the LP-AM243 over its serial port and compare every answer with the Mac's sqlite3 module.

  sqlite_host.py run <image.out> <log> [--port <console>]   load the image (RAM only), run the script, write the log
  sqlite_host.py ref <log>                                                   run the same script on the Mac build (host/build_ref.sh)

Every statement is one line. The board answers ROW lines and then "OK <rows> <us>" or "ERR <message>". The Mac side runs the same
statements in Python's sqlite3 module (in memory, autocommit) and the rows, the row count and the error text must match. Times are not compared.
The out-of-memory statement is the one exception: Python has memory for it, so the board must answer ERR out of memory and the lines after it must
match Python as if it had never run."""
import os, re, subprocess, sys, time, sqlite3
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
def find_ccs_run():
    """CCStudio's scripting run.sh: FRL_CCS (the ccs folder) first, then the usual TI install folders."""
    import glob
    ccs = os.environ.get("FRL_CCS", "")
    if ccs:
        for c in (os.path.join(ccs, "scripting", "run.sh"), os.path.join(ccs, "ccs", "scripting", "run.sh"), ccs):
            if os.path.isfile(c) and c.endswith("run.sh"): return c
    roots = ["/Applications/ti", os.path.expanduser("~/ti")] + ([os.environ["FRL_TI_ROOT"]] if os.environ.get("FRL_TI_ROOT") else [])
    for r in roots:
        hits = sorted(glob.glob(os.path.join(r, "ccs*", "ccs", "scripting", "run.sh")))
        if hits: return hits[-1]
    sys.exit("CCStudio scripting/run.sh not found: install CCStudio or set FRL_CCS to its ccs folder")
def default_port():
    """The probe's second serial port: FRL_PORT, else the only /dev/cu.usbmodem*1 present, else stop with a message."""
    import glob
    p = os.environ.get("FRL_PORT")
    if p: return p
    hits = sorted(glob.glob("/dev/cu.usbmodem*1"))
    if len(hits) == 1: return hits[0]
    sys.exit("set FRL_PORT or pass --port: %s" % ("several probes found: " + ", ".join(hits) if hits else "no /dev/cu.usbmodem*1 console found"))
RUN = None; RAM_RUN = os.path.join(REPO, "am243x", "tools", "ram_run.js")

OOM = "WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM c WHERE x<400) INSERT INTO big SELECT x, zeroblob(100000) FROM c"
# (label, line). Labels starting with "T:" are timed rows in the report. All floating-point results are cast or printf'd to text so both sides print the same.
STEPS = [
 ("version", ".ver"),
 ("create t0", "CREATE TABLE t0(a INTEGER, b INTEGER, c TEXT)"),
 ("T:insert 10000 rows, prepared, one transaction, no index", ".ins 10000 t0"),
 ("t0 count and sums", "SELECT count(*), sum(b), min(c), max(c) FROM t0"),
 ("T:select, no index, equality on b (full scan)", "SELECT a, c FROM t0 WHERE b = 5000"),
 ("T:select, no index, LIKE on c (full scan)", "SELECT count(*) FROM t0 WHERE c LIKE '%99%'"),
 ("drop t0", "DROP TABLE t0"),
 ("create t1", "CREATE TABLE t1(a INTEGER, b INTEGER, c TEXT)"),
 ("create index on empty t1", "CREATE INDEX t1b ON t1(b)"),
 ("create t2", "CREATE TABLE t2(k INTEGER PRIMARY KEY, name TEXT, grp INTEGER)"),
 ("T:insert 10000 rows, prepared, one transaction, one index", ".ins 10000"),
 ("t1 count and sums", "SELECT count(*), sum(b), min(c), max(c) FROM t1"),
 ("T:select, no index, equality on a (full scan)", "SELECT b, c FROM t1 WHERE a = 7777"),
 ("T:select, indexed, equality on b", "SELECT a, c FROM t1 WHERE b = 5000"),
 ("T:select, indexed, range on b", "SELECT count(*), sum(a) FROM t1 WHERE b BETWEEN 1000 AND 2000"),
 ("fill t2", "INSERT INTO t2 SELECT a, c, a % 10 FROM t1 WHERE a <= 500"),
 ("T:join t1 and t2, group by", "SELECT t2.grp, count(*), sum(t1.b) FROM t1 JOIN t2 ON t1.a = t2.k GROUP BY t2.grp ORDER BY t2.grp"),
 ("T:aggregate on t2, group by grp", "SELECT grp, count(*), printf('%.3f', avg(k)), max(name) FROM t2 GROUP BY grp ORDER BY grp"),
 ("T:aggregate on t1, no group", "SELECT count(*), sum(a), min(b), max(b), printf('%.3f', avg(b)) FROM t1"),
 ("T:order by on text, limit", "SELECT c FROM t1 ORDER BY c DESC LIMIT 5"),
 ("T:update 1000 rows (unindexed column)", "UPDATE t1 SET c = 'u' || c WHERE a <= 1000"),
 ("after update", "SELECT count(*), min(c), max(c) FROM t1 WHERE c LIKE 'u%'"),
 ("T:delete 20 rows (index entries too)", "DELETE FROM t1 WHERE a > 9980"),
 ("after delete", "SELECT count(*), min(a), max(a), sum(b) FROM t1"),
 ("T:insert 500 rows by SQL (recursive CTE)", "CREATE TABLE t3(x INTEGER, y TEXT); INSERT INTO t3 WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i < 500) SELECT i, printf('v%d', i * 3) FROM c"),
 ("t3 check", "SELECT count(*), sum(x), max(y) FROM t3"),
 ("T:update 500 rows", "UPDATE t3 SET x = x * 2"),
 ("T:delete 250 rows", "DELETE FROM t3 WHERE x > 500"),
 ("t3 after", "SELECT count(*), sum(x), max(y) FROM t3"),
 ("rollback", "BEGIN"),
 ("rollback delete", "DELETE FROM t3"),
 ("rollback inside", "SELECT count(*) FROM t3"),
 ("rollback", "ROLLBACK"),
 ("rollback after", "SELECT count(*) FROM t3"),
 ("types", "SELECT typeof(1), typeof(1.5), typeof('a'), typeof(NULL), typeof(x'00'), hex(x'00ff10'), CAST(1.5*2 AS TEXT), 9223372036854775807, -9223372036854775808, 7 / 2, 7 % 3, abs(-4), length('héllo'), upper('abc'), substr('abcdef', 2, 3), printf('%05.1f|%x|%s', 3.14159, 255, 'z')"),
 ("json", "SELECT json_extract('{\"a\":[1,2,{\"b\":7}]}', '$.a[2].b'), json_array(1,2,3), json_object('k', 'v')"),
 ("date", "SELECT date('2026-12-04', '+1 month'), strftime('%s', '2026-01-01'), julianday('2026-12-04') - julianday('2026-01-01')"),
 ("window", "SELECT a, sum(a) OVER (ORDER BY a ROWS BETWEEN 1 PRECEDING AND CURRENT ROW) FROM t1 WHERE a <= 5"),
 ("recursive cte", "WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM c WHERE x < 1000) SELECT sum(x), count(*) FROM c"),
 ("null and coalesce", "SELECT NULL, coalesce(NULL, 'z'), NULL IS NULL, 1 = NULL"),
 ("bad: syntax", "SELEC 1"),
 ("bad: no table", "SELECT * FROM nosuch"),
 ("bad: duplicate key", "INSERT INTO t2 VALUES(1, 'dup', 1)"),
 ("bad: no column", "SELECT zzz FROM t1"),
 ("bad: prompt still works", "SELECT 41 + 1"),
 ("create big", "CREATE TABLE big(k INTEGER, v BLOB)"),
 ("baseline memory", ".stat"),
 ("OOM", OOM),
 ("big empty after OOM", "SELECT count(*) FROM big"),
 ("prompt alive after OOM", "SELECT count(*), sum(b) FROM t1"),
 ("OOM again", OOM),
 ("t3 after second OOM", "SELECT count(*), sum(x) FROM t3"),
 ("integrity", "PRAGMA integrity_check"),
 ("drop big", "DROP TABLE big"),
 ("memory at end", ".stat"),
]

def render(v):
    return "NULL" if v is None else str(v)

def python_expected(steps):
    """Return, per step, ('ok', rows, count) or ('err', message), or None where the board is checked by rule."""
    con = sqlite3.connect(":memory:", isolation_level=None)
    out = []
    for label, line in steps:
        if line == ".ver": out.append(("ver",)); continue
        if line == ".stat": out.append(("stat",)); continue
        if line == OOM: out.append(("oom",)); continue
        try:
            if line.startswith(".ins "):
                w = line.split(); n = int(w[1]); tab = w[2] if len(w) > 2 else "t1"; before = con.total_changes
                con.execute("BEGIN")
                con.executemany("INSERT INTO %s(a,b,c) VALUES(?,?,?)" % tab, [(i, (i * 7919) % 10007, "item-%05d" % i) for i in range(1, n + 1)])
                con.execute("COMMIT"); out.append(("ok", [], con.total_changes - before)); continue
            before = con.total_changes; rows = []
            # a line may hold several statements: run them one by one, as the board does
            for stmt in [s for s in re.split(r";\s*(?=(?:INSERT|CREATE|SELECT|WITH|DELETE|UPDATE|DROP)\b)", line)] :
                cur = con.execute(stmt); r = cur.fetchall(); rows += r
            body = ["|".join(render(c) for c in row) for row in rows]
            out.append(("ok", body, len(rows) + con.total_changes - before))
        except sqlite3.Error as e:
            out.append(("err", str(e)))
    return out

def parse_reply(lines):
    rows = [l[4:] for l in lines if l.startswith("ROW ")]
    last = lines[-1] if lines else ""
    m = re.match(r"OK (\d+) (\d+)$", last)
    if m: return ("ok", rows, int(m.group(1)), int(m.group(2)))
    if last.startswith("ERR "): return ("err", last[4:])
    return ("none", lines)

def check(steps, replies, exp):
    """Compare. Returns (passed, total, details list)."""
    res = []; base_mem = None
    for (label, line), rep, e in zip(steps, replies, exp):
        ok = False; note = ""
        if e[0] == "ver":
            ok = any(l.startswith("VER 3.54.1 ") for l in rep["lines"]); note = " ".join(l for l in rep["lines"] if l.startswith("VER"))
        elif e[0] == "stat":
            m = re.search(r"mem_used=(\d+) mem_high=(\d+)", " ".join(rep["lines"])); ok = bool(m); note = " ".join(rep["lines"][:1])
            if m and base_mem is None: base_mem = int(m.group(1))
            elif m and base_mem is not None: note += " (baseline mem_used %d)" % base_mem
        elif e[0] == "oom":
            p = parse_reply(rep["lines"]); ok = p == ("err", "out of memory"); note = str(p)
        else:
            p = parse_reply(rep["lines"])
            if e[0] == "ok": ok = p[0] == "ok" and p[1] == e[1] and p[2] == e[2]; note = "" if ok else "board %s / python %s" % (str(p)[:200], str(e)[:200])
            else: ok = p[0] == "err" and p[1] == e[1]; note = "" if ok else "board %s / python %s" % (str(p)[:200], str(e)[:200])
        res.append((label, line, ok, note, rep.get("us")))
    return res

def drive(port, steps):
    replies = []
    for label, line in steps:
        port.reset_input_buffer() if False else None
        port.write((line + "\n").encode()); port.flush()
        buf = b""; lines = []; t0 = time.time(); done = False
        while time.time() - t0 < 60 and not done:
            buf += port.read(4096)
            parts = buf.replace(b"\r", b"").split(b"\n")
            lines = [p.decode("latin-1") for p in parts[:-1]]
            done = any(l.startswith("OK ") or l.startswith("ERR ") for l in lines)
        m = re.match(r"OK (\d+) (\d+)", next((l for l in lines if l.startswith("OK ")), ""))
        replies.append({"lines": lines, "us": int(m.group(2)) if m else None, "wall": time.time() - t0})
    return replies

def report(steps, res, replies, log):
    npass = sum(1 for r in res if r[2])
    for (label, line, ok, note, us), rep in zip(res, replies):
        log.write("%-4s %-52s %s%s\n" % ("PASS" if ok else "FAIL", label[:52], ("%9s us" % us) if us is not None else "", ("  " + note) if note else ""))
        if not ok:
            for l in rep["lines"][:6]: log.write("       board: %s\n" % l[:160])
    log.write("RESULT %d of %d statements match\n" % (npass, len(res)))
    return npass, len(res)

def main():
    cmd = sys.argv[1]
    exp = python_expected(STEPS)
    if cmd == "ref":
        sql = "\n".join(l for _, l in STEPS) + "\n"; tmp = "/tmp/frl-sqlite-ref.sql"; open(tmp, "w").write(sql)
        ref = os.path.join(HERE, "..", "out-ref", "ref")
        out = subprocess.run([ref, tmp], capture_output=True, text=True).stdout.split("\n")
        # split the output into one reply per statement
        replies = []; cur = []
        for l in out[1:]:
            if not l: continue
            cur.append(l)
            if l.startswith("OK ") or l.startswith("ERR "):
                m = re.match(r"OK (\d+) (\d+)", l); replies.append({"lines": cur, "us": int(m.group(2)) if m else None}); cur = []
        with open(sys.argv[2], "w") as log:
            log.write("# Mac reference run: SQLite 3.54.1 native, -O2, same statements (out-of-memory limit set to the board's heap)\n")
            res = check(STEPS, replies, exp); report(STEPS, res, replies, log)
        return
    image, logpath = os.path.abspath(sys.argv[2]), sys.argv[3]
    portname = sys.argv[sys.argv.index("--port") + 1] if "--port" in sys.argv else default_port()
    with serial.Serial(portname, 115200, timeout=0.2) as port, open(logpath, "w") as log:
        time.sleep(0.5); port.reset_input_buffer()
        load = subprocess.run([RUN or find_ccs_run(), RAM_RUN, image], capture_output=True, text=True, timeout=240)
        if "FRL_RUN" not in load.stdout: sys.exit("load failed:\n" + load.stdout[-800:] + load.stderr[-800:])
        t0 = time.time(); buf = b""
        while time.time() - t0 < 20 and b"READY" not in buf: buf += port.read(1024)
        time.sleep(0.3); buf += port.read(1024)
        log.write("# board banner: %s\n" % buf.decode("latin-1").replace("\r", "").strip())
        if b"READY" not in buf: log.write("FAIL no banner\n"); print("no banner"); sys.exit(1)
        replies = drive(port, STEPS)
        res = check(STEPS, replies, exp); npass, n = report(STEPS, res, replies, log)
        # the raw dump of everything the board said, for the record
        log.write("\n# raw\n")
        for (label, line), rep in zip(STEPS, replies):
            log.write("> %s\n" % line[:200])
            for l in rep["lines"][:12]: log.write("  %s\n" % l[:200])
    print("%d of %d" % (npass, n))

main()
