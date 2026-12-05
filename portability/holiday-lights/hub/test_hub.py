#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
"""Tests of lights_hub.py: python3 test_hub.py   (builds the C vector helper in link/host with the system cc)."""
import json, os, random, subprocess, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lights_hub as L
import mqtt_min

KEY = bytes(range(16))
RUN_SH = os.path.join(HERE, "..", "link", "host", "run.sh")


def c_vectors():
    out = subprocess.run(["bash", RUN_SH, "--vectors"], capture_output=True, text=True, check=True).stdout
    return [ln.split() for ln in out.splitlines() if ln.strip()]


class Rig:
    """A hub, a simulated box and a shared clock, wired like the real path."""
    def __init__(self, nonce=0x1234ABCD, key=KEY, node_key=KEY):
        self.clock = [1000.0]; self.lines = []
        self.hub = L.Hub(key, log=self.lines.append)
        self.sim = L.SimNode(lambda ln: self.hub.on_line(ln, self.clock[0]), key=node_key, nonce=nonce, rng=random.Random(5))
        self.hub.out = lambda ln: self.sim.hear(ln, self.clock[0])
        self.sim.boot = 400.0

    def at(self, t):
        self.clock[0] = t; self.sim.tick(t); self.hub.tick(t)


class TestCrossCheck(unittest.TestCase):
    """The Python packer against the C one, byte for byte."""
    @classmethod
    def setUpClass(cls):
        cls.v = c_vectors()

    def test_status(self):
        rows = [r[1] for r in self.v if r[0] == "status"]
        mine = [
            L.pack_status(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFFFF, 0, 0),
            L.pack_status(0xBEEF, 0x11223344, 0x55667788, 0x0b, 10, 100, 0xff, 0x80, 0x01, 7, 1234, 4, 65535),
            L.pack_status(1, 0xFFFFFFFF, 1, 0x0f, 3, 55, 0, 0, 0, 2, 0, 1, 12)]
        self.assertEqual([m.hex() for m in mine], rows)
        k, d = L.parse_packet(mine[1]); self.assertEqual((k, d["seq"], d["last_ctr"], d["lux"], d["uptime_min"]), ("status", 0xBEEF, 0x55667788, 1234, 65535))

    def test_event(self):
        rows = [r[1] for r in self.v if r[0] == "event"]
        mine = [L.pack_event(0, 0, 1, 0, 0xFFFF), L.pack_event(0x0102, 0xCAFEF00D, 4, 9, 1234), L.pack_event(65535, 1, 3, 10, 5)]
        self.assertEqual([m.hex() for m in mine], rows)

    def test_command(self):
        rows = [r for r in self.v if r[0] == "cmd"]
        self.assertGreaterEqual(len(rows), 8)
        for _, nonce, ctr, texthex, pkt in rows:
            self.assertEqual(L.pack_command(int(nonce), int(ctr), bytes.fromhex(texthex), KEY).hex(), pkt)

    def test_accept(self):
        rows = [r for r in self.v if r[0] == "acc"]
        self.assertGreaterEqual(len(rows), 10)
        for _, pkt, res, last_ctr, last_result in rows:
            n = L.NodeLink(7); n.last_ctr = 5
            r, _text = n.accept(bytes.fromhex(pkt), KEY)
            self.assertEqual((r, n.last_ctr, n.last_result), (int(res), int(last_ctr), int(last_result)), pkt)

    def test_siphash_reference(self):
        ref = ["310e0edd47db6f72", "fd67dc93c539f874", "5a4fa9d909806c0d", "2d7efbd796666785", "b7877127e09427cf", "8da699cd64557618",
               "cee3fe586e46c9cb", "37d1018bf50002ab", "6224939a79f5f593", "b0e4a90bdf82009e", "f3b9dd94c5bb5d7a", "a7ad6b22462fb3f4",
               "fbe50e86bc8f1e75", "903d84c02756ea14", "eef27a8e90ca23f7", "e545be4961ca29a1"]
        for n, h in enumerate(ref):
            self.assertEqual(L.siphash24(KEY, bytes(range(n))).to_bytes(8, "little").hex(), h, n)
        self.assertEqual(L.siphash24(KEY, bytes(range(15))), 0xa129ca6149be45e5)


class TestLink(unittest.TestCase):
    def test_text_limits(self):
        self.assertEqual(len(L.pack_command(1, 1, "x", KEY)), 15)
        self.assertEqual(len(L.pack_command(1, 1, "a" * 40, KEY)), 54)
        for bad in ("", "a" * 41, "a\nb", "a\x7f", "é"):
            with self.assertRaises(ValueError):
                L.pack_command(1, 1, bad, KEY)

    def test_parse_rejects(self):
        st = L.pack_status(1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
        self.assertIsNone(L.parse_packet(st[:23])); self.assertIsNone(L.parse_packet(st + b"\0"))
        self.assertIsNone(L.parse_packet(b"S" + st[1:])); self.assertIsNone(L.parse_packet(b"")); self.assertIsNone(L.parse_packet(b"H\x09" + b"\0" * 20))
        self.assertIsNone(L.parse_packet(L.pack_event(1, 2, 3, 4, 5)[:11]))

    def test_node_rules(self):
        n = L.NodeLink(9)
        ok = lambda ctr, nonce=9, key=KEY: n.accept(L.pack_command(nonce, ctr, "on", key), KEY)[0]
        self.assertEqual(ok(0), L.ACC_OLD_CTR); self.assertEqual(ok(1), L.ACC_OK); self.assertEqual(ok(1), L.ACC_OLD_CTR)
        self.assertEqual(ok(50), L.ACC_OK); self.assertEqual(ok(49), L.ACC_OLD_CTR)
        self.assertEqual(ok(60, nonce=10), L.ACC_WRONG_NONCE); self.assertEqual(n.last_ctr, 50)
        self.assertEqual(ok(60, key=bytes(16)), L.ACC_BAD_TAG); self.assertEqual(n.last_result, 3)

    def test_key_file(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "k")
            def put(t):
                with open(p, "w") as f: f.write(t)
            put("00" * 16 + "\n"); self.assertEqual(L.load_key(p), bytes(16))
            put("zz"); self.assertRaises(ValueError, L.load_key, p)
            put("00" * 15); self.assertRaises(ValueError, L.load_key, p)
            self.assertRaises(ValueError, L.load_key, os.path.join(d, "none"))


class TestMapping(unittest.TestCase):
    def test_light(self):
        f = L.light_command_to_texts
        self.assertEqual(f('{"state":"OFF"}'), ["off"])
        self.assertEqual(f('{"state":"ON"}'), ["on"])
        self.assertEqual(f('{"state":"ON","brightness":255}'), ["on", "bright 100"])
        self.assertEqual(f({"brightness": 128}), ["bright 50"])
        self.assertEqual(f({"brightness": 0}), ["bright 0"])
        self.assertEqual(f({"state": "ON", "effect": "snow"}), ["on", "color off", "mode snow"])
        self.assertEqual(f({"color": {"r": 255, "g": 128, "b": 0}}), ["mode warm", "color ff8000"])   # a steady color needs a mode that draws it
        self.assertEqual(f({"effect": "colors", "color": {"r": 1, "g": 2, "b": 3}}), ["color off", "mode colors", "color 010203"])
        self.assertEqual(f({"effect": "nonsense"}), [])
        self.assertEqual(f("not json"), []); self.assertEqual(f("[1]"), [])
        for m in L.MODES:
            self.assertEqual(f({"effect": m})[-1], "mode " + m)
        self.assertEqual(len(L.MODES), 25)

    def test_allowed(self):
        for ok in ("on", "off", "next", "prev", "stop", "mode snow", "mode 10", "bright 60", "color ff8000", "color off", "song 3", "show 2", "greet on", "speed 100"):
            self.assertTrue(L.allowed_text(ok), ok)
        for bad in ("", "status", "count 5", "date 2026-12-25", "mode 25", "mode nope", "bright 101", "color 12", "greet maybe", "on\n", "song", "sched 1:00 2:00", "x" * 41):
            self.assertFalse(L.allowed_text(bad), bad)


class TestHub(unittest.TestCase):
    def test_flow(self):
        r = Rig(); r.at(1000.0)
        self.assertEqual(r.hub.nonce, 0x1234ABCD)
        self.assertIsNone(r.hub.send("mode colors", 1000.0))
        self.assertEqual(r.sim.mode, 10); self.assertEqual(r.hub.done[-1].state, "ok"); self.assertEqual(r.hub.light_state()["effect"], "colors")
        for t in ("bright 60", "color ff8000", "song 3"):
            r.hub.send(t, 1001.0)
        self.assertEqual(r.sim.log, ["mode colors", "bright 60", "color ff8000", "song 3"])
        self.assertEqual(r.sim.link.last_ctr, 4)
        ls = r.hub.light_state(); self.assertEqual((ls["brightness"], ls["color"]), (153, {"r": 255, "g": 128, "b": 0}))
        self.assertTrue(r.hub.snapshot(1001.0)["playing"])

    def test_no_nonce_waits(self):
        r = Rig(); r.hub.send("on", 999.0)
        self.assertEqual(len(r.hub.jobs), 1); self.assertEqual(r.sim.log, [])
        r.at(1000.0)                              # first status arrives: the waiting command goes out
        self.assertEqual(r.sim.log, ["on"]); self.assertEqual(len(r.hub.jobs), 0)

    def test_refusals(self):
        r = Rig(); r.at(1000.0)
        self.assertIn("not an allowed", r.hub.send("count 5", 1000.0)); self.assertEqual(r.sim.log, [])

    def test_bad_key_reports(self):
        r = Rig(node_key=bytes(16)); r.at(1000.0)
        r.hub.send("on", 1000.0)
        self.assertEqual(r.hub.done[-1].state, "bad_tag"); self.assertEqual(r.sim.log, [])

    def test_lost_and_retry(self):
        r = Rig(); r.at(1000.0)
        real = r.hub.out; drops = [2]                 # the radio loses the first two transmissions
        def lossy(line):
            if drops[0] > 0: drops[0] -= 1; return
            real(line)
        r.hub.out = lossy
        r.hub.send("bright 40", 1000.0)
        self.assertEqual(r.sim.log, [])
        r.at(1003.0); r.at(1006.0)
        self.assertEqual(r.sim.log, ["bright 40"]); self.assertEqual(r.hub.done[-1].state, "ok"); self.assertEqual(r.hub.done[-1].tries, 3)

    def test_gives_up(self):
        r = Rig(); r.at(1000.0); r.hub.out = lambda ln: None
        r.hub.send("on", 1000.0)
        for t in (1003, 1006, 1009, 1012):
            r.at(float(t))
        self.assertEqual(r.hub.done[-1].state, "lost"); self.assertEqual(len(r.hub.jobs), 0)

    def test_next_not_repeated(self):
        r = Rig(); r.at(1000.0); sent = []; r.hub.out = lambda ln: sent.append(ln)
        r.hub.send("next", 1000.0); r.at(1003.0); r.at(1006.0)
        self.assertEqual(len(sent), 1); self.assertEqual(r.hub.done[-1].state, "unconfirmed")

    def test_box_restart(self):
        r = Rig(); r.at(1000.0); r.hub.send("on", 1000.0)
        self.assertEqual(r.hub.ctr, 1)
        r.sim.link = L.NodeLink(0x77777777); r.sim.status(1010.0)         # power cycle: new nonce, counter back to 0
        self.assertEqual(r.hub.nonce, 0x77777777)
        self.assertEqual(r.hub.stats["restores"], 1)                    # the hub put the wanted look ("on") back after the power cycle
        for t in range(1011, 1030): r.at(float(t))
        r.hub.send("off", 1031.0)
        self.assertEqual(r.sim.log[-1], "off"); self.assertIn("on", r.sim.log); self.assertEqual(len(r.hub.jobs), 0)

    def test_counter_behind(self):
        r = Rig(); r.at(1000.0); r.sim.link.last_ctr = 40      # another hub spoke to the box meanwhile
        r.sim.status(1001.0)
        r.hub.send("on", 1001.0); self.assertEqual(r.sim.log, ["on"]); self.assertEqual(r.sim.link.last_ctr, 41)
        r.hub.ctr = 3; r.hub.send("off", 1002.0)                # stale counter in the hub: node says old counter, hub retries above it
        self.assertEqual(r.sim.log[-1], "off")

    def test_event_repeats_dropped(self):
        r = Rig(); got = []; r.hub.on_event = lambda *a: got.append(a); r.at(1000.0)
        r.sim.approach(1001.0)
        self.assertEqual(got, [("near", 0, 120)]); self.assertTrue(r.hub.near); self.assertGreaterEqual(r.hub.stats["repeat"], 2)
        r.sim.leave(1002.0); self.assertEqual([g[0] for g in got], ["near", "left"]); self.assertFalse(r.hub.near)

    def test_bad_lines(self):
        h = L.Hub(KEY, log=lambda m: None)
        h.on_line("garbage", 1); h.on_line("pkt 1 len=24 rssi=-60 status=0x01 data=" + L.pack_status(1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0).hex(), 1)
        self.assertIsNone(h.node); self.assertEqual(h.stats["bad_crc"], 1)
        h.on_line("pkt 2 len=24 rssi=-60 status=0x00 data=48" + "00" * 5, 1)         # length does not match
        h.on_line("pkt 3 len=3 rssi=-60 status=0x00 data=530201", 1)                  # another project's packet, not ours
        self.assertIsNone(h.node); self.assertEqual(h.stats["foreign"], 1)
        h.on_line("pkt 4 len=24 rssi=-71 status=0x00 data=" + L.pack_status(1, 2, 3, 1, 0, 100, 0, 0, 0, 0, 0xFFFF, 0, 0).hex(), 5)
        self.assertEqual((h.node["nonce"], h.lux, h.rssi), (2, None, -71))
        self.assertTrue(h.online(6)); self.assertFalse(h.online(5 + 36))

    def test_song_selection_follows_box(self):
        r = Rig(); r.sim.song = 5; r.at(1000.0)
        self.assertEqual(r.hub.sel_song, 5)

    def test_demo(self):
        clock = [1000.0]; hub = L.Hub(KEY, log=lambda m: None); hub.greet_look = ""   # the demo walks up; no walk-up look here
        sim = L.SimNode(lambda ln: hub.on_line(ln, clock[0]), rng=random.Random(1)); hub.out = lambda ln: sim.hear(ln, clock[0])
        ran = L.run_demo(hub, sim, clock, L.DEMO)
        self.assertEqual(ran, ["on", "bright 50", "color off", "mode colors", "mode warm", "color 00ff00", "song 3", "stop", "greet on", "show 2", "off"])
        self.assertEqual(hub.light_state()["state"], "OFF"); self.assertEqual(len(hub.jobs), 0)


class TestHa(unittest.TestCase):
    def setUp(self):
        self.br = mqtt_min.FakeBroker()
        self.rig = Rig(); self.lines = self.rig.lines
        self.ha = L.HaMqtt(self.rig.hub, "127.0.0.1", self.br.port, simulated=True, birth_delay=0.05)
        self.ha.start(); self.assertTrue(self.ha.client.wait(5))
        self.b = self.ha.base
        self.rig.at(time_now := __import__("time").time()); self.t0 = time_now
        self.assertTrue(self.br.wait(lambda: len(self.br.subs) >= 7))
        self.ha.wake.set()

    def tearDown(self):
        self.ha.client.stop(); self.br.close()

    def test_discovery_and_state(self):
        cfg = self.ha.config_topic
        self.assertTrue(self.br.wait(lambda: self.br.last(cfg) is not None and self.br.last(self.b + "/light") is not None))
        d = json.loads(self.br.last(cfg)); c = d["components"]
        self.assertIn((cfg, True), [(t, r) for t, _, r in self.br.published])
        self.assertEqual(c["light"]["effect_list"], L.MODES); self.assertEqual(c["light"]["schema"], "json")
        for k, plat in (("light", "light"), ("song", "select"), ("play", "button"), ("stop", "button"), ("greet", "switch"), ("near", "binary_sensor"),
                        ("lux", "sensor"), ("online", "binary_sensor"), ("last_seen", "sensor"), ("rssi", "sensor"), ("box_event", "event")):
            self.assertEqual(c[k]["platform"], plat)
        self.assertEqual(len({v["unique_id"] for v in c.values()}), len(c))
        self.assertEqual(d["device"]["name"], "Holiday lights (simulated)")
        self.assertEqual(self.br.last(self.b + "/node"), "online"); self.assertEqual(self.br.last(self.b + "/hub"), "online")
        self.assertEqual(self.br.connects[0]["will"], (self.b + "/hub", "offline", True))
        s = json.loads(self.br.last(self.b + "/state")); self.assertEqual((s["near"], s["lux"], s["rssi"], s["song_name"]), ("OFF", 120, -62, "Song 1"))
        ls = json.loads(self.br.last(self.b + "/light")); self.assertEqual((ls["state"], ls["brightness"], ls["effect"]), ("ON", 255, "warm"))

    def test_commands_from_home_assistant(self):
        sim = self.rig.sim
        self.br.wait(lambda: self.br.last(self.b + "/light") is not None)
        self.br.send(self.b + "/set/light", json.dumps({"state": "ON", "effect": "snow", "brightness": 51}))
        self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["mode snow"]), sim.log)
        self.assertEqual(sim.log, ["on", "bright 20", "color off", "mode snow"])
        self.br.send(self.b + "/set/song", "Song 4"); self.br.send(self.b + "/set/play", "PRESS")
        self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["song 4"]))
        self.br.send(self.b + "/set/stop", "PRESS"); self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["stop"]))
        self.br.send(self.b + "/set/greet", "ON"); self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["greet on"]))
        self.br.send(self.b + "/set/command", "show 2"); self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["show 2"]))
        self.br.send(self.b + "/set/command", "count 9"); self.br.send(self.b + "/set/song", "Song 99")
        self.br.send(self.b + "/set/light", json.dumps({"state": "OFF"})); self.assertTrue(self.br.wait(lambda: sim.log[-1:] == ["off"]))
        self.assertNotIn("count 9", sim.log)
        self.assertTrue(self.br.wait(lambda: json.loads(self.br.last(self.b + "/light"))["state"] == "OFF"))
        # `show 2` made the box report song 2, so the select follows the box
        self.assertTrue(self.br.wait(lambda: json.loads(self.br.last(self.b + "/state"))["song_name"] == "Song 2"))
        self.assertEqual(json.loads(self.br.last(self.b + "/state"))["greet"], "ON")

    def test_event_and_offline(self):
        self.rig.sim.approach(self.t0 + 1)
        self.assertTrue(self.br.wait(lambda: any(t == self.b + "/event" for t, _, _ in self.br.published)))
        ev = [json.loads(p) for t, p, r in self.br.published if t == self.b + "/event"]
        self.assertEqual(len(ev), 1); self.assertEqual(ev[0]["event_type"], "near")
        self.assertTrue(self.br.wait(lambda: json.loads(self.br.last(self.b + "/state"))["near"] == "ON"))
        self.assertFalse([1 for t, p, r in self.br.published if t == self.b + "/event" and r])
        self.rig.hub.last_seen = __import__("time").time() - 100       # nothing heard for 100 s
        self.ha.wake.set()
        self.assertTrue(self.br.wait(lambda: self.br.last(self.b + "/node") == "offline"))

    def test_birth_resends_discovery(self):
        cfg = self.ha.config_topic
        self.assertTrue(self.br.wait(lambda: self.br.last(cfg) is not None))
        n0 = sum(1 for t, _, _ in self.br.published if t == cfg)
        self.br.send("homeassistant/status", "online")
        self.assertTrue(self.br.wait(lambda: sum(1 for t, _, _ in self.br.published if t == cfg) == n0 + 1))


class TestCache(unittest.TestCase):
    """Coalescing, the wanted look put back after a restart, presets kept on disk."""
    def test_coalesce(self):
        r = Rig(); r.at(1000.0); r.hub.out = lambda ln: None                # nothing confirms: the first stays in flight
        for c in ("color 110000", "color 220000", "color 330000", "bright 20", "bright 40"):
            r.hub.send(c, 1000.0)
        self.assertEqual([j.text for j in r.hub.jobs], ["color 110000", "color 330000", "bright 40"])
        self.assertEqual(r.hub.stats["coalesced"], 2)
        r.hub.send("song 2", 1000.0); r.hub.send("song 3", 1000.0)       # songs are not coalesced
        self.assertEqual([j.text for j in r.hub.jobs][-2:], ["song 2", "song 3"])

    def test_restore_after_power_cut(self):
        r = Rig(); r.at(1000.0)
        for c in ("on", "bright 60", "mode candy", "speed 200"):
            r.hub.send(c, 1000.0)
        for t in range(1000, 1030): r.at(float(t))
        self.assertEqual(r.sim.mode, L.MODES.index("candy"))
        r.sim.link = L.NodeLink(0x55555555); r.sim.mode, r.sim.bright = L.MODES.index("colors"), 100; r.sim.boot = 1030.0
        r.sim.status(1030.0)
        for t in range(1030, 1060): r.at(float(t))
        self.assertEqual((r.sim.mode, r.sim.bright), (L.MODES.index("candy"), 60))
        self.assertIn("speed 200", r.sim.log[-3:])

    def test_fresh_box_at_hub_start(self):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "want.json"), "w") as fh:
                json.dump({"power": "on", "color": "8000ff"}, fh)
            r = Rig(); r.hub.load_data(d); r.sim.boot = 990.0                 # box up for 10 s when the hub first hears it
            for t in range(1000, 1030): r.at(float(t))
            self.assertEqual(r.sim.color, (0x80, 0x00, 0xff))

    def test_sync_from_box(self):
        r = Rig(); r.at(1000.0); r.hub.send("mode snow", 1000.0)
        for t in range(1000, 1015): r.at(float(t))
        r.sim.mode = L.MODES.index("rainbow")                               # a button press on the box
        for t in range(1015, 1030): r.at(float(t))
        self.assertEqual(r.hub.want["mode"], "rainbow")

    def test_presets(self):
        with tempfile.TemporaryDirectory() as d:
            r = Rig(); r.hub.load_data(d); r.at(1000.0)
            self.assertIsNone(r.hub.apply_preset("Purple", 1000.0))
            for t in range(1000, 1020): r.at(float(t))
            self.assertEqual(r.sim.color, (0x80, 0x00, 0xff))
            r.hub.send("color ff2878", 1020.0); r.hub.send("bright 70", 1020.0)
            self.assertIsNone(r.hub.save_preset("Sofia's pink"))
            self.assertIsNotNone(r.hub.save_preset("bad/name"))
            h2 = L.Hub(KEY, log=lambda m: None); h2.load_data(d)
            self.assertIn("color ff2878", h2.presets["Sofia's pink"]); self.assertIn("bright 70", h2.presets["Sofia's pink"])
            self.assertIsNone(h2.delete_preset("Sofia's pink")); self.assertNotIn("Sofia's pink", h2.presets)

    def test_presets_hidden_when_box_lacks_mode(self):
        saved = L.MODES[:]
        try:
            L.MODES[:] = L.ALL_MODES[:11]
            h = L.Hub(KEY, log=lambda m: None)
            self.assertNotIn("Pink, purple and blue flash", h.preset_options()); self.assertIn("Purple", h.preset_options())
            self.assertIsNotNone(h.apply_preset("Green and white flash", 0.0))
        finally:
            L.MODES[:] = saved


class TestPickers(unittest.TestCase):
    def test_pattern_and_colors(self):
        r = Rig(); r.at(1000.0)
        r.hub.pattern, r.hub.colors = "Flash", ["Pink", "Purple", "Blue"]
        self.assertIsNone(r.hub.apply_pickers(1000.0))
        for t in range(1000, 1030): r.at(float(t))
        self.assertEqual(r.sim.pal, ["ff2878", "8c00ff", "0030ff"]); self.assertEqual(r.sim.mode, L.MODES.index("flash"))
        self.assertEqual(r.hub.want["pal"], ["ff2878", "8c00ff", "0030ff"])
        r.hub.pattern, r.hub.colors = "Steady", ["Red", "None", "None"]
        self.assertIsNone(r.hub.apply_pickers(1030.0))
        for t in range(1030, 1060): r.at(float(t))
        self.assertEqual((r.sim.mode, r.sim.color), (L.MODES.index("warm"), (255, 0, 0)))

    def test_pickers_hidden_on_old_firmware(self):
        saved = L.MODES[:]
        try:
            L.MODES[:] = L.ALL_MODES[:11]
            h = L.Hub(KEY, log=lambda m: None)
            self.assertFalse(h.pickers_on()); self.assertFalse(L.allowed_text("pal ff0000"))
            self.assertIsNotNone(h.apply_pickers(0.0))
            ha = L.HaMqtt(h, "localhost", client=type("C", (), {"connected": False})())
            self.assertNotIn("pattern", ha.discovery()["components"])
        finally:
            L.MODES[:] = saved


class TestScores(unittest.TestCase):
    LIONS = {"name": "Lions", "path": "x", "abbr": "DET", "colors": ["0076b6", "c0c0c0"], "look": "Lions"}

    @staticmethod
    def doc(state, det, chi=0, ev="401"):
        return {"team": {"nextEvent": [{"id": ev, "competitions": [{"status": {"type": {"state": state}}, "competitors": [
            {"team": {"abbreviation": "DET"}, "score": {"value": float(det)}}, {"team": {"abbreviation": "CHI"}, "score": {"value": float(chi)}}]}]}]}}

    def rig(self):
        r = Rig(); r.at(1000.0)
        r.hub.presets["Lions"] = ["on", "color off", "pal 0076b6 c0c0c0", "mode stripes"]
        r.hub.send("on", 1000.0); r.hub.send("mode candy", 1000.0)
        for t in range(1000, 1015): r.at(float(t))
        return r

    def test_game_look_while_live_then_back(self):
        r = self.rig()
        docs = [self.doc("in", 7), self.doc("in", 7, 3), self.doc("in", 14, 3), self.doc("post", 14, 3)]
        w = L.ScoreWatch(r.hub, [self.LIONS], fetch=lambda p: docs.pop(0))
        self.assertEqual(w.poll(1015.0), 20.0)
        for t in range(1015, 1030): r.at(float(t))
        self.assertEqual(r.hub.overlay["kind"], "game"); self.assertEqual(r.sim.mode, L.MODES.index("stripes"))
        self.assertEqual(r.hub.want["mode"], "candy")
        w.poll(1030.0)                                                    # the other team scored: no burst
        self.assertIsNone(r.hub.burst_until)
        w.poll(1031.0)                                                    # ours: a 10 s burst of flash
        for t in range(1031, 1036): r.at(float(t))
        self.assertEqual(r.sim.mode, L.MODES.index("flash"))
        for t in range(1036, 1050): r.at(float(t))
        self.assertEqual(r.sim.mode, L.MODES.index("stripes"))           # back to the game look
        w.poll(1050.0)                                                    # final: the wanted look comes back
        for t in range(1050, 1070): r.at(float(t))
        self.assertIsNone(r.hub.overlay); self.assertEqual(r.sim.mode, L.MODES.index("candy"))

    def test_game_look_ends_by_itself_when_the_feed_stops(self):
        r = self.rig()
        w = L.ScoreWatch(r.hub, [self.LIONS], fetch=lambda p: self.doc("in", 0))
        w.poll(1015.0)
        for t in range(1015, 1015 + int(L.GAME_HOLD_S) + 30, 5): r.at(float(t))
        self.assertIsNone(r.hub.overlay); self.assertEqual(r.sim.mode, L.MODES.index("candy"))

    def test_lights_off_stay_off_for_a_game(self):
        r = self.rig(); r.hub.send("off", 1015.0)
        for t in range(1015, 1025): r.at(float(t))
        self.assertFalse(r.hub.game("Lions", "Lions", 1025.0)); self.assertFalse(r.sim.on)

    def test_person_wins_over_a_game(self):
        r = self.rig()
        r.hub.game("Lions", "Lions", 1015.0)
        r.hub.send("mode warm", 1016.0)
        self.assertIsNone(r.hub.overlay); self.assertEqual(r.hub.want["mode"], "warm")

    def test_walk_up_greeting_then_back_and_game_outranks_it(self):
        r = self.rig()
        r.sim.approach(1015.0)
        for t in range(1015, 1030): r.at(float(t))
        self.assertEqual(r.hub.overlay["kind"], "greet"); self.assertEqual(r.sim.mode, L.MODES.index("candy"))
        r.hub.game("Lions", "Lions", 1030.0)
        self.assertEqual(r.hub.overlay["kind"], "game")
        r.hub.walk_up(1031.0)
        self.assertEqual(r.hub.overlay["kind"], "game")

    def test_old_firmware_shows_the_first_team_color(self):
        saved = L.MODES[:]
        try:
            L.MODES[:] = L.ALL_MODES[:11]
            h = L.Hub(KEY, log=lambda m: None)
            self.assertEqual(h.compat(["on", "color off", "pal 00a03c ffffff", "mode stripes"]), ["on", "mode warm", "color 00a03c"])
            self.assertIsNone(h.compat(["on", "color off", "mode police"]))
            self.assertIn("Green and white stripes", h.preset_options()); self.assertNotIn("Police lights", h.preset_options())
        finally:
            L.MODES[:] = saved


if __name__ == "__main__":
    unittest.main(verbosity=1)
