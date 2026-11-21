#!/usr/bin/env python3
"""The Lab helper: a small program on your own computer that the Digital Lab page can ask to run frl.

Why: a browser reaches a board only through the probe's debug port. Some jobs need TI's desktop tools instead: a radio
board whose program sleeps before the page can read it, a board that will not answer, a chip the page cannot write.
The helper is the page's way to ask this computer to do those with the same frl operations a terminal would run.

  python3 tools/frl/helper.py                      listen on 127.0.0.1:8791 and print a pairing code
  python3 tools/frl/helper.py --origin URL         also accept a page served from URL (repeatable)

The page (site/flash/bench/helper.js) offers a backup through it under a failed run, when it finds a helper listening.

First cut, 2026-11-12: reads only. It lists probes, identifies a board and backs a board up. It has no operation that
writes or erases a board; those stay in the terminal until each has been run on the bench through the helper.

What keeps it safe:
- It listens on this computer only (127.0.0.1), never on the network.
- A page must send the pairing code printed in this terminal (header X-FRL-Pair). The code is new on every start.
- A request from a web page is accepted only from a listed origin (the Digital Lab page served from this computer by default).
- Board ids and probe serials are checked against a strict pattern and passed to frl as arguments, never through a shell.

  GET  /v1/hello                      {"helper": "frl", "version": 1, "ops": [...]}   no code needed; says nothing else
  POST /v1/detect    {}               frl detect
  POST /v1/identify  {board[, probe]} frl identify --board B [--probe S]
  POST /v1/backup    {board[, probe]} frl backup --board B [--probe S]     without a probe frl uses the one on USB
Each answer is frl's own --json result.
"""
import argparse, hmac, json, pathlib, re, secrets, subprocess, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parents[2]
PORT = 8791
ORIGINS = ["http://localhost:8765", "http://127.0.0.1:8765"]     # tools/webflash/serve.py
BOARD, PROBE = re.compile(r"^[a-z0-9][a-z0-9-]{1,31}$"), re.compile(r"^[A-Za-z0-9]{4,24}$")
OPS = {   # name -> (required fields, frl arguments)
    "detect": ((), lambda a: ["detect"]),
    "identify": (("board",), lambda a: ["identify", "--board", a["board"]] + _probe(a)),
    "backup": (("board",), lambda a: ["backup", "--board", a["board"]] + _probe(a)),
}


def _probe(a):
    """--probe when the page named one. A page sees only the probe's debug-side serial, which on some kits is not its USB
    serial, so it may leave the probe out: frl then uses the one probe on USB and refuses when there are several."""
    return ["--probe", a["probe"]] if a.get("probe") else []


def run_frl(args, timeout=600):
    """frl's own JSON answer for one operation. No shell; the arguments were checked by plan()."""
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "frl" / "frl.py"), "--json", *args], capture_output=True, text=True, timeout=timeout)
    try:
        return json.loads(r.stdout)
    except ValueError:
        return {"ok": False, "code": "FRL-HELPER", "message": "frl gave no JSON answer", "exit": r.returncode, "tail": (r.stdout + r.stderr)[-400:]}


def plan(op, body):
    """-> (frl arguments, None) or (None, why not). Pure: no board is touched here."""
    if op not in OPS:
        return None, f"no operation {op!r}; this helper has {', '.join(sorted(OPS))}"
    need, build = OPS[op]
    if not isinstance(body, dict):
        return None, "the request body must be a JSON object"
    for k in need + (("probe",) if body.get("probe") is not None and need else ()):
        v = body.get(k)
        if not isinstance(v, str) or not (BOARD if k == "board" else PROBE).match(v):
            return None, f"{k} is missing or not a plain {'board id' if k == 'board' else 'probe serial'}"
    return build(body), None


def allowed(origin, pair, code, origins):
    """-> (ok, status, why). A page needs a listed origin and the code; a local program (no Origin) needs the code."""
    if origin and origin not in origins:
        return False, 403, "this page's address is not on the helper's list (start the helper with --origin for it)"
    if not pair or not hmac.compare_digest(pair, code):
        return False, 401, "the pairing code is missing or wrong; it is printed in the terminal where the helper runs"
    return True, 200, ""


def make_handler(code, origins, runner=run_frl):
    class H(BaseHTTPRequestHandler):
        def _send(self, status, obj):
            data = json.dumps(obj).encode()
            self.send_response(status)
            origin = self.headers.get("Origin")
            if origin in origins:
                self.send_header("Access-Control-Allow-Origin", origin)
                self.send_header("Vary", "Origin")
                self.send_header("Access-Control-Allow-Headers", "Content-Type, X-FRL-Pair")
                self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
                self.send_header("Access-Control-Allow-Private-Network", "true")   # Chrome asks before a web page may reach this computer
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_OPTIONS(self):
            self._send(204 if self.headers.get("Origin") in origins else 403, {})

        def do_GET(self):
            if self.path == "/v1/hello":
                return self._send(200, {"helper": "frl", "version": 1, "ops": sorted(OPS)})
            self._send(404, {"ok": False, "message": "not found"})

        def do_POST(self):
            ok, status, why = allowed(self.headers.get("Origin"), self.headers.get("X-FRL-Pair"), code, origins)
            if not ok:
                return self._send(status, {"ok": False, "message": why})
            m = re.match(r"^/v1/([a-z-]+)$", self.path)
            n = int(self.headers.get("Content-Length") or 0)
            if not m or n > 4096:
                return self._send(404 if not m else 413, {"ok": False, "message": "not found" if not m else "request too large"})
            try:
                body = json.loads(self.rfile.read(n) or b"{}")
            except ValueError:
                return self._send(400, {"ok": False, "message": "the request body is not JSON"})
            args, why = plan(m.group(1), body)
            if why:
                return self._send(400, {"ok": False, "message": why})
            self._send(200, runner(args))

        def log_message(self, fmt, *a):
            sys.stderr.write("helper: " + fmt % a + "\n")
    return H


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", type=int, default=PORT)
    ap.add_argument("--origin", action="append", default=[], help="another page address to accept, for example https://lab.example")
    a = ap.parse_args()
    code = f"{secrets.randbelow(10**6):06d}"
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), make_handler(code, ORIGINS + a.origin))
    print(f"Lab helper on http://127.0.0.1:{a.port}  (this computer only)\nPairing code: {code}\nReads only: {', '.join(sorted(OPS))}. Ctrl+C stops it.")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        print()


if __name__ == "__main__":
    main()
