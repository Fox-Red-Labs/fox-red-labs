#!/usr/bin/env python3
"""The ten-minute walk-in test: you walk, this does the rest.

  walkin_test.py [--probe RI32] [--trials 20] [--room room.json]
  walkin_test.py --selftest            no board, no speaker, no Home Assistant

It needs a room file with the door positions (--room, default room.json beside this script, which calibrate.py
writes). Without doors the room cannot read empty after someone leaves.

Put the radar where it will live, about 1 m up, facing into the room, and keep 20 cm clear of it. Stand just
outside what it sees (behind it, or through the door). Check that the doors in the room file still match where
the radar stands; if it has moved, run calibrate.py again. Then do what the Mac says:

  "Go"        walk in at a normal pace and stop about 2 m from the radar.
  "Walk out"  walk back out to the same place and wait.

That is one trial. Twenty take about ten minutes. Times run from the word "Go", so they include your own
reaction and the walk into view; they are what a person in the room experiences, not the radar's delay.
If Home Assistant is set up (HA_URL and HA_TOKEN, or the home-assistant MCP entry) the script also times how
long after the first track the occupied state reads "on".

It writes the raw radar bytes, a JSON of the trials and one row a trial to data/results/iwrl6432boost.csv."""
import argparse, csv, json, os, shutil, statistics, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import radar_live as rl
import room_state

CSV = os.path.abspath(os.path.join(HERE, "..", "..", "data", "results", "iwrl6432boost.csv"))
OCC = room_state.HAPoster.ENT["occupied"][0]


class Radar(threading.Thread):
    """Reads the port, keeps the raw bytes, and remembers when a frame last held a track."""
    def __init__(self, port, raw):
        super().__init__(daemon=True)
        import serial
        self.s, self.raw = serial.Serial(port, 115200, timeout=0.05), open(raw, "wb")
        self.frames, self.last_frame, self.last_track, self.first_track = 0, 0.0, 0.0, None
        self.state, self.lock, self.stop = None, threading.Lock(), False

    def run(self):
        buf = b""
        while not self.stop:
            chunk = self.s.read(4096)
            if not chunk:
                continue
            self.raw.write(chunk); self.raw.flush()
            frames, buf = rl.split_frames(buf + chunk)
            for fr in frames:
                d, now = rl.decode(fr), time.monotonic()
                with self.lock:
                    self.frames += 1
                    self.last_frame = now
                    if d["tracks"]:
                        self.last_track = now
                        if self.first_track is None:
                            self.first_track = now
                    if self.state:
                        self.state.update(d)

    def quiet_for(self):
        return time.monotonic() - max(self.last_track, 0.0)

    def arm(self, state):
        with self.lock:
            self.first_track, self.state = None, state


def wait(cond, limit):
    end = time.monotonic() + limit
    while time.monotonic() < end:
        v = cond()
        if v:
            return v
        time.sleep(0.02)
    return None


def trial(n, radar, a, say, poster):
    r = {"trial": n}
    say("Stay out of view.")
    if not wait(lambda: radar.last_frame and radar.quiet_for() >= a.quiet, 40):
        r["result"] = "room never cleared" if radar.last_frame else "no frames from the radar"
        return r
    rs = room_state.RoomState(a.room, None)
    if poster:
        rs.listeners.append(poster.on_change)
        poster.on_change(rs.state(), [])
        wait(lambda: poster.get() == "off", 5)
    radar.arm(rs)
    t_go = time.monotonic()
    say("Go")
    if not wait(lambda: radar.first_track, a.detect_limit):
        r["result"] = "not detected"
    else:
        r["detect_s"] = round(radar.first_track - t_go, 2)
        if poster and wait(lambda: poster.get() == "on", 6):
            r["ha_ms_after_track"] = round((time.monotonic() - radar.first_track) * 1000)
        time.sleep(a.stay)
    t_out = time.monotonic()
    say("Walk out")
    if "detect_s" in r:
        if wait(lambda: radar.quiet_for() >= a.quiet and time.monotonic() - t_out > 1, 30):
            r["clear_s"] = round(max(0.0, radar.last_track - t_out), 2)
            r["room_still_occupied"] = rs.state()["occupied"]   # held: no track ended near a known door
    radar.arm(None)
    return r


class Poster:
    """HAPoster plus a read of the occupied state."""
    def __init__(self):
        self.p = room_state.HAPoster()
        self.existed = self.get() is not None

    def on_change(self, st, changed):
        self.p.on_change(st, changed)

    def get(self):
        try:
            return self.p.ha.req("GET", f"/api/states/{OCC}")[1]["state"]
        except Exception:
            return None

    def cleanup(self):
        if not self.existed:
            for ent, _, _ in self.p.ENT.values():
                try:
                    self.p.ha.req("DELETE", f"/api/states/{ent}")
                except Exception:
                    pass


def rows(results, stamp, raw):
    day = time.strftime("%Y-%m-%d")
    src = os.path.relpath(raw.replace(".bin", ".json"), os.path.join(HERE, "..", ".."))
    for r in results:
        ok = "detect_s" in r
        note = r.get("result") or "clear %s s; HA %s ms after first track; room %s" % (
            r.get("clear_s", "not seen"), r.get("ha_ms_after_track", "not read"),
            "not checked, the track never cleared" if "room_still_occupied" not in r else
            "still occupied after leaving" if r["room_still_occupied"] else "empty after leaving")
        yield ["iwrl6432boost", "radar_walkin_time", f"{stamp}-walkin-{r['trial']:02d}",
               "measured" if ok else "failed", r.get("detect_s", ""), "", 1 if ok else 0, "",
               "one person; spoken cue Go to first track; includes reaction time and the walk into view",
               day, src, "serial", note]


def room_doors(path):
    """The door positions in the room file; stop with a plain message if there are none to use."""
    fix = "Run calibrate.py with the radar where it will stay, or pass --room <file>."
    if not os.path.isfile(path):
        sys.exit(f"no room file at {path}. {fix}")
    try:
        room = json.load(open(path))
    except ValueError:
        sys.exit(f"the room file {path} is not valid JSON. {fix}")
    doors = room.get("doors") or ([room["door"]] if room.get("door") else [])
    if not doors:
        sys.exit(f"the room file {path} has no door in it. {fix}")
    return doors


def run(a):
    doors = room_doors(a.room)
    say = (lambda s: print("   ", s, flush=True)) if a.no_say else (
        lambda s: (print("   ", s, flush=True), subprocess.Popen(["say", s])))
    stamp = time.strftime("%Y-%m-%d-%H%M")
    os.makedirs(a.out, exist_ok=True)
    raw = os.path.join(a.out, f"{stamp}-walkin.bin")
    port = a.port
    if port == "auto":
        port = rl.find_port(a.probe)
    if not a.no_config:
        print("Resetting the radar and sending its settings (about 20 s).", flush=True)
        bad = rl.configure(port, a.cfg, a.probe)
        if bad:
            sys.exit(f"the radar refused a setting: {bad[0]}. Press its S2 button and run this again.")
    poster = None
    if not a.no_ha:
        try:
            poster = Poster()
        except (Exception, SystemExit) as e:
            print("Home Assistant not used:", type(e).__name__, flush=True)
    radar = Radar(port, raw)
    radar.start()
    if not wait(lambda: radar.frames >= 4, 10):
        sys.exit("no frames from the radar; check the USB cable and run this again")
    print(__doc__.split("\n\n")[3], flush=True)
    print("Doors in the room file (metres right of the radar, metres ahead):",
          ", ".join(f"({d[0]:.1f}, {d[1]:.1f})" for d in doors), flush=True)
    if not a.no_say:
        say("Walk in test. Stand out of view and wait for go.")
        time.sleep(a.lead)
    results = []
    try:
        for n in range(1, a.trials + 1):
            print(f"trial {n} of {a.trials}", flush=True)
            results.append(trial(n, radar, a, say, poster))
            print("   ", results[-1], flush=True)
            if results[-1].get("result") == "no frames from the radar":
                break
    finally:
        radar.stop = True
        radar.join(2)
        json.dump({"date": stamp, "cfg": os.path.basename(a.cfg), "trials": results},
                  open(raw.replace(".bin", ".json"), "w"), indent=1)
        if poster:
            time.sleep(1)
            poster.cleanup()
        if results and not a.no_append:
            with open(CSV, "a", newline="") as f:
                csv.writer(f, lineterminator="\n").writerows(rows(results, stamp, raw))
        d = [r["detect_s"] for r in results if "detect_s" in r]
        print(f"detected {len(d)} of {len(results)}" +
              (f"; Go to first track median {statistics.median(d):.1f} s, worst {max(d):.1f} s" if d else ""))
        say("Test done. Thank you.")
    cmp_ = os.path.abspath(os.path.join(HERE, "..", "..", "ports", "esphome-radar-ti", "tools", "compare_live.py"))
    if not a.selftest and shutil.which(os.environ.get("CXX", "c++")) and os.path.exists(cmp_):
        print("Comparing the ESPHome parser with this recording:", flush=True)
        subprocess.run([sys.executable, cmp_, raw])
    return results


def selftest(trials=20):
    """A fake radar on a pseudo terminal, with a door: after each Go a track comes from the door to a spot 2 m
    ahead, and after each Walk out it goes back through the door."""
    global CSV
    import tempfile, tty
    from frames import encode
    master, slave = os.openpty()
    tty.setraw(slave)
    said = {"word": None, "t": 0.0}
    door, spot = (1.5, 3.5), (0.0, 2.0)

    def feed():
        n = 0
        while True:
            n += 1
            age = time.monotonic() - said["t"]
            f = None                                                  # None: nobody in view
            if said["word"] == "Go" and age >= 0.2:
                f = min(1.0, (age - 0.2) / 0.2)
            elif said["word"] == "Walk out" and age < 0.3:
                f = max(0.0, 1 - age / 0.2)
            tr = [] if f is None else [{"id": 1, "x": door[0] + f * (spot[0] - door[0]),
                                        "y": door[1] + f * (spot[1] - door[1]), "z": 0,
                                        "vx": 0.0 if f in (0.0, 1.0) else 0.5, "vy": 0.0}]
            os.write(master, encode({"frame": n, "tracks": tr, "points": []}))
            time.sleep(0.02)   # faster than the radar: room_state times by frame number, 0.25 s a frame

    real_say, real_csv = subprocess.Popen, CSV

    def fake(cmd, *a, **k):
        if cmd[0] == "say" and cmd[1] in ("Go", "Walk out"):
            said.update(word=cmd[1], t=time.monotonic())

    subprocess.Popen = fake
    threading.Thread(target=feed, daemon=True).start()
    try:
        with tempfile.TemporaryDirectory() as d:
            room = os.path.join(d, "room.json")
            json.dump({"doors": [list(door)]}, open(room, "w"))
            CSV = os.path.join(d, "rows.csv")
            a = argparse.Namespace(port=os.ttyname(slave), probe=None, no_config=True, no_ha=True, no_say=False,
                                   no_append=False, out=d, cfg="none", room=room, trials=trials,
                                   quiet=0.4, stay=0.2, detect_limit=5, lead=0, selftest=True)
            res = run(a)
            got = list(csv.reader(open(CSV)))
    finally:
        subprocess.Popen, CSV = real_say, real_csv
    assert len(res) == trials and all(0.2 <= r["detect_s"] <= 0.8 and "clear_s" in r
                                      and r["room_still_occupied"] is False for r in res), res
    assert len(got) == trials and all(len(g) == 13 and g[3] == "measured" for g in got), got
    print("SELFTEST_OK")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--probe", default="RI32", help="serial of the radar's XDS110 probe")
    ap.add_argument("--port", default="auto")
    ap.add_argument("--cfg", default=os.path.join(HERE, "cfg", "people-count-250ms.cfg"))
    ap.add_argument("--room", default=os.path.join(HERE, "room.json"))
    ap.add_argument("--trials", type=int, default=20)
    ap.add_argument("--out", default=os.path.join(HERE, "runs"))
    ap.add_argument("--quiet", type=float, default=4.0, help="seconds with no track that count as an empty room")
    ap.add_argument("--stay", type=float, default=3.0, help="seconds to stay in view after being seen")
    ap.add_argument("--detect-limit", type=float, default=12.0)
    ap.add_argument("--lead", type=float, default=8.0, help="seconds to get out of view before trial 1")
    for f in ("no-config", "no-ha", "no-say", "no-append", "selftest"):
        ap.add_argument("--" + f, action="store_true")
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    run(a)


if __name__ == "__main__":
    sys.exit(main())
