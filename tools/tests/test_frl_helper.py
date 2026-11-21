"""tools/frl/helper.py: who may ask, what may be asked, and that nothing reaches frl unchecked. No board is touched."""
import json, pathlib, sys, threading, unittest, urllib.request, urllib.error
from http.server import ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "frl"))
import helper as h

ORIGINS = ["http://localhost:8765"]


class Rules(unittest.TestCase):
    def test_only_reads_are_offered(self):
        self.assertEqual(sorted(h.OPS), ["backup", "detect", "identify"])
        for op in ("flash", "restore", "erase", "run"):
            self.assertIsNone(h.plan(op, {"board": "mspm0l1306", "probe": "ML130001"})[0])

    def test_arguments_are_checked_before_frl_sees_them(self):
        self.assertEqual(h.plan("backup", {"board": "cc2340r5", "probe": "LS470GTU"})[0], ["backup", "--board", "cc2340r5", "--probe", "LS470GTU"])
        # a page sees only the debug-side serial, so it may leave the probe out: frl then picks the one probe on USB
        self.assertEqual(h.plan("backup", {"board": "cc2340r5"})[0], ["backup", "--board", "cc2340r5"])
        for bad in ({"board": "cc2340r5; rm -rf ~", "probe": "LS470GTU"}, {"board": "--image", "probe": "LS470GTU"}, {"board": "cc2340r5", "probe": "../x"}, {"board": "cc2340r5", "probe": ""}, {"probe": "LS470GTU"}, []):
            self.assertIsNone(h.plan("backup", bad)[0], bad)

    def test_a_page_needs_a_listed_origin_and_the_code(self):
        self.assertTrue(h.allowed("http://localhost:8765", "123456", "123456", ORIGINS)[0])
        self.assertEqual(h.allowed("https://evil.example", "123456", "123456", ORIGINS)[1], 403)
        self.assertEqual(h.allowed("http://localhost:8765", "000000", "123456", ORIGINS)[1], 401)
        self.assertEqual(h.allowed("http://localhost:8765", None, "123456", ORIGINS)[1], 401)
        self.assertTrue(h.allowed(None, "123456", "123456", ORIGINS)[0])   # a local program with the code


class Server(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.srv = ThreadingHTTPServer(("127.0.0.1", 0), h.make_handler("123456", ORIGINS, runner=lambda args: self.calls.append(args) or {"ok": True, "args": args}))
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.srv.server_address[1]}"

    def tearDown(self):
        self.srv.shutdown(); self.srv.server_close()

    def ask(self, path, body=None, headers=None):
        req = urllib.request.Request(self.url + path, data=None if body is None else json.dumps(body).encode(), headers=headers or {}, method="GET" if body is None else "POST")
        try:
            with urllib.request.urlopen(req) as r:
                return r.status, json.loads(r.read()), r.headers
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read() or b"{}"), e.headers

    def test_hello_says_what_it_is_and_nothing_else(self):
        s, b, _ = self.ask("/v1/hello")
        self.assertEqual((s, b), (200, {"helper": "frl", "version": 1, "ops": ["backup", "detect", "identify"]}))

    def test_a_paired_page_gets_frls_answer(self):
        s, b, hd = self.ask("/v1/identify", {"board": "am13e230", "probe": "AL130001"}, {"Origin": ORIGINS[0], "X-FRL-Pair": "123456"})
        self.assertEqual((s, b["args"]), (200, ["identify", "--board", "am13e230", "--probe", "AL130001"]))
        self.assertEqual(hd["Access-Control-Allow-Origin"], ORIGINS[0])

    def test_nothing_runs_without_the_code_or_from_another_site(self):
        self.assertEqual(self.ask("/v1/detect", {}, {"Origin": ORIGINS[0]})[0], 401)
        s, _, hd = self.ask("/v1/detect", {}, {"Origin": "https://evil.example", "X-FRL-Pair": "123456"})
        self.assertEqual(s, 403)
        self.assertIsNone(hd["Access-Control-Allow-Origin"])
        self.assertEqual(self.ask("/v1/flash", {"board": "am13e230", "probe": "AL130001"}, {"X-FRL-Pair": "123456"})[0], 400)
        self.assertEqual(self.calls, [])


if __name__ == "__main__":
    unittest.main()
