#!/usr/bin/env python3
"""Time from a radar frame reaching this computer to Home Assistant holding the new state, with no person.

  ha_latency.py --room room.json [--runs runs] [--out runs/<date>-ha-latency.json] [--only name,name]

Saved runs are turned back into bytes (frames.py) and written into a pseudo terminal at the recorded spacing.
radar_live's own reader, room rules and HAPoster do the rest. For every entity whose value changes, the clock
starts when the last byte of the frame that caused it was written and stops when GET /api/states/<entity>
returns the new value. Not included: the radar's own delay (seeing a person, forming a track), and the time a
frame takes on the 115,200 baud UART. The stop time is late by up to one GET round trip, which is reported.

Creates only HAPoster's own radar_room_* states, refuses to start if any of them already exists (another
service is posting), and deletes them at the end."""
import argparse, json, os, statistics, sys, threading, time, tty

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import radar_live as rl
import room_state
from frames import encode, saved_runs

ENT = {k: v[0] for k, v in room_state.HAPoster.ENT.items()}


def value(st, k):
    v = st[k] == "up" if k == "link" else st[k]
    return ("on" if v else "off") if isinstance(v, bool) else str(v)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--room", required=True)
    ap.add_argument("--runs", default=os.path.join(HERE, "runs"))
    ap.add_argument("--out", default=os.path.join(HERE, "runs", time.strftime("%Y-%m-%d") + "-ha-latency.json"))
    ap.add_argument("--only")
    a = ap.parse_args()

    poster = room_state.HAPoster()
    ha = poster.ha

    def get(ent):
        try:
            return ha.req("GET", f"/api/states/{ent}")[1]["state"]
        except Exception as e:
            if getattr(e, "code", None) == 404:
                return None
            raise

    already = [e for e in ENT.values() if get(e) is not None]
    if already:
        sys.exit(f"these entities already exist, something else is posting: {already}")

    rtt = []
    for _ in range(30):
        t = time.monotonic(); ha.req("GET", "/api/"); rtt.append((time.monotonic() - t) * 1000)

    master, slave = os.openpty()
    tty.setraw(slave)
    hub = rl.Hub()
    events, written, latest, lock, waits = [], {}, {}, threading.Lock(), []
    expected = {}
    cur = {"run": None, "last_write": 0.0}

    def watch(ev, k, want):
        ent, t_end = ENT[k], time.monotonic() + 6
        while time.monotonic() < t_end:
            if get(ent) == want:
                ev["ms"] = round((time.monotonic() - ev["t_in"]) * 1000, 1)
                return
            if latest.get(k) != want:
                ev["result"] = "replaced before it was seen"
                return
            time.sleep(0.005)
        ev["result"] = "not seen in 6 s"

    def note(st, changed):
        now = time.monotonic()
        kinds = [c["event"] for c in changed]
        link = "link_down" in kinds or "link_up" in kinds
        frame = rl_last["frame"]
        t_in = cur["last_write"] if link else written.get(frame, now)
        with lock:
            for k in ENT:
                v = value(st, k)
                if expected.get(k) == v:
                    continue
                expected[k] = latest[k] = v
                ev = {"run": cur["run"], "frame": frame, "entity": k, "state": v, "link_change": link,
                      "t_in": t_in, "rule_ms": round((now - t_in) * 1000, 1)}
                events.append(ev)
                th = threading.Thread(target=watch, args=(ev, k, v))
                th.start(); waits.append(th)

    # the frame number being processed, taken on the reader thread just before the room rules run
    rl_last = {"frame": None}
    push = hub.push
    def push_and_note(msg):
        rl_last["frame"] = msg["frame"]
        push(msg)
    hub.push = push_and_note

    started = False
    try:
        for name, frames in saved_runs(a.runs):
            if a.only and name not in a.only.split(","):
                continue
            written.clear()
            rs = room_state.RoomState(a.room, None)
            hub.room_state = rs
            # a known starting point, posted and confirmed before the first frame
            base = dict(rs.state(), link="up" if not started else "down")
            rs.link = base["link"]
            with lock:
                for k in ENT:
                    expected[k] = latest[k] = value(base, k)
            poster.last = base
            poster.on_change(base, [])
            for k, e in ENT.items():
                t_end = time.monotonic() + 6
                while get(e) != value(base, k) and time.monotonic() < t_end:
                    time.sleep(0.02)
            rs.listeners += [note, poster.on_change]
            cur["run"] = name
            if not started:
                threading.Thread(target=rl.reader, args=(hub, os.ttyname(slave), None, None), daemon=True).start()
                started = True
                time.sleep(0.5)
            hub.link = rs.link          # the reader marks the link up again on the first frame
            t0, first = time.monotonic(), frames[0].get("t", 0)
            for i, f in enumerate(frames):
                due = t0 + (f.get("t", i * 0.25) - first)
                time.sleep(max(0, due - time.monotonic()))
                left = memoryview(encode(f))
                # stamped just before the write, so the figure includes the write itself (under a millisecond)
                cur["last_write"] = written[f["frame"]] = time.monotonic()
                while left:
                    left = left[os.write(master, left):]
            # the reader calls the link down 3 s after the last frame
            time.sleep(5)
            for th in waits:
                th.join()
            waits.clear()
            print(name, len(frames), "frames,", len([e for e in events if e["run"] == name]), "state changes", flush=True)
    finally:
        deleted = []
        for h in (hub.room_state,):
            if h:
                h.listeners.clear()
        time.sleep(2)
        for e in ENT.values():
            try:
                ha.req("DELETE", f"/api/states/{e}"); deleted.append(e)
            except Exception as ex:
                print("delete failed", e, type(ex).__name__)

    for ev in events:
        ev.pop("t_in")

    def stats(rows):
        v = sorted(r["ms"] for r in rows if "ms" in r)
        if not v:
            return {"n": 0}
        return {"n": len(v), "median_ms": round(statistics.median(v), 1), "worst_ms": v[-1], "best_ms": v[0],
                "p90_ms": v[int(0.9 * (len(v) - 1))], "not_seen": len(rows) - len(v)}

    room = [e for e in events if not e["link_change"]]
    out = {"date": time.strftime("%Y-%m-%d %H:%M"), "get_round_trip_ms_median": round(statistics.median(rtt), 1),
           "posts_ok": poster.ok, "posts_failed": poster.fail,
           "room_changes": stats(room),
           "by_entity": {k: stats([e for e in room if e["entity"] == k]) for k in ENT},
           "link_off_after_last_frame": stats([e for e in events if e["entity"] == "link" and e["state"] == "off"]),
           "link_on_after_first_frame": stats([e for e in events if e["entity"] == "link" and e["state"] == "on"]),
           "deleted_after": deleted, "events": events}
    json.dump(out, open(a.out, "w"), indent=1)
    print(json.dumps({k: v for k, v in out.items() if k != "events"}, indent=1))


if __name__ == "__main__":
    main()
