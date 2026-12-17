#!/usr/bin/env python3
"""Host proof for the micro-ROS node on the LP-AM13E230. Runs inside the agent container (rclpy, ROS 2 Jazzy) through run_proof.sh.
Checks: (1) am13/counter for 60 s: strictly consecutive values and the message rate; also am13/temp and am13/boot_ms arrive;
(2) 100 echoes (publish i on am13/echo_in, wait for i on am13/echo_out), latency per message; (3) 10 calls of am13/add_two_ints;
(4) reset: publish to am13/reset, time until the counter restarts (host view), and the board's own boot_ms. Prints pass counts and PASS/FAIL lines."""
import os, sys, time, statistics, threading
import rclpy
from rclpy.node import Node
from rclpy.executors import SingleThreadedExecutor
from std_msgs.msg import Int32
from sensor_msgs.msg import Temperature
from example_interfaces.srv import AddTwoInts

SECS = float(os.environ.get("COUNTER_SECS", "60")); NECHO = 100; NCALL = 10; NRESET = int(os.environ.get("NRESET", "3"))
fails = []
def check(name, ok, detail):
    print(("PASS " if ok else "FAIL ") + name + ": " + detail, flush=True)
    if not ok: fails.append(name)

class N(Node):
    def __init__(s):
        super().__init__("proof")
        s.cnt = []; s.tmp = []; s.boot = []; s.echo = {}
        s.create_subscription(Int32, "am13/counter", lambda m: s.cnt.append((time.perf_counter(), m.data)), 10)
        s.create_subscription(Temperature, "am13/temp", lambda m: s.tmp.append((time.perf_counter(), m.temperature, m.header.frame_id)), 10)
        s.create_subscription(Int32, "am13/boot_ms", lambda m: s.boot.append((time.perf_counter(), m.data)), 10)
        s.create_subscription(Int32, "am13/echo_out", lambda m: s.echo.__setitem__(m.data, time.perf_counter()), 100)
        s.pub_echo = s.create_publisher(Int32, "am13/echo_in", 100)
        s.pub_reset = s.create_publisher(Int32, "am13/reset", 10)
        s.cli = s.create_client(AddTwoInts, "am13/add_two_ints")

rclpy.init(); n = N(); ex = SingleThreadedExecutor(); ex.add_node(n)
th = threading.Thread(target=ex.spin, daemon=True); th.start()
def wait(cond, t):
    t0 = time.time()
    while time.time() - t0 < t:
        if cond(): return True
        time.sleep(0.02)
    return False

ok = wait(lambda: len(n.cnt) > 3 and n.pub_echo.get_subscription_count() > 0 and n.cli.service_is_ready(), 30)
check("discovery", ok, f"counter msgs {len(n.cnt)}, echo subscribers {n.pub_echo.get_subscription_count()}, service ready {n.cli.service_is_ready()}")
if not ok: print("RESULT FAIL"); os._exit(1)

# (1) counter, temperature, boot_ms
n.cnt.clear(); n.tmp.clear(); n.boot.clear(); t0 = time.perf_counter(); time.sleep(SECS); t1 = time.perf_counter()
c = list(n.cnt); vals = [v for _, v in c]; gaps = sum(1 for a, b in zip(vals, vals[1:]) if b != a + 1)
span = c[-1][0] - c[0][0]; rate = (len(c) - 1) / span
dts = [b[0] - a[0] for a, b in zip(c, c[1:])]
check("counter continuity", gaps == 0 and len(c) > 0, f"{len(c)} messages in {t1 - t0:.1f} s, values {vals[0]}..{vals[-1]}, {gaps} gaps or repeats")
check("counter rate", abs(rate - 10.0) < 0.1, f"{rate:.3f} Hz over {span:.1f} s (limit 10.0 +-0.1); interval min {min(dts)*1000:.1f} ms max {max(dts)*1000:.1f} ms")
tm = list(n.tmp)
check("temperature topic", len(tm) >= int(SECS) - 3 and all(t[2] == "am13" for t in tm), f"{len(tm)} messages in {SECS:.0f} s, frame_id {tm[0][2] if tm else None}, first {tm[0][1] if tm else None} C (synthetic value)")
check("boot_ms topic", len(n.boot) >= int(SECS) - 3, f"{len(n.boot)} messages, value {n.boot[-1][1] if n.boot else None} ms")
boot_ms = n.boot[-1][1] if n.boot else -1

# (2) echo
lat = []; miss = 0; bad = 0
base = int(time.time()) % 1000000 * 100
for i in range(NECHO):
    v = base + i; n.echo.pop(v, None); m = Int32(); m.data = v; ts = time.perf_counter(); n.pub_echo.publish(m)
    if wait(lambda: v in n.echo, 2.0): lat.append((n.echo[v] - ts) * 1000)
    else: miss += 1
    time.sleep(0.02)
lat.sort()
check("echo", miss == 0 and len(lat) == NECHO, f"{len(lat)} of {NECHO} returned with the same value, {miss} missing; latency ms min {lat[0]:.1f} mean {statistics.mean(lat):.1f} median {statistics.median(lat):.1f} p95 {lat[int(len(lat)*0.95)-1]:.1f} max {lat[-1]:.1f}" if lat else "none returned")

# (3) service
good = 0; pairs = [(1, 2), (-5, 3), (1000000, 2345678), (0, 0), (-7, -9), (40, 2), (123, 456), (2147483000, 600), (-2147483000, -600), (99, 1)]
for a, b in pairs[:NCALL]:
    r = AddTwoInts.Request(); r.a = a; r.b = b; f = n.cli.call_async(r)
    if wait(f.done, 3.0):
        s = f.result().sum; exp = ((a + b + 2**63) % 2**64) - 2**63
        if s == exp: good += 1
        else: print(f"  call {a}+{b}: got {s} expected {exp}")
check("service", good == NCALL, f"{good} of {NCALL} calls returned the right sum (64-bit sums, including values above 2^31)")

# (4) reset to session
rt = []; bm = []
for k in range(NRESET):
    time.sleep(2); last = n.cnt[-1][1] if n.cnt else 10**9; n.cnt.clear(); n.boot.clear()
    m = Int32(); m.data = 1; t0 = time.perf_counter(); n.pub_reset.publish(m)
    ok = wait(lambda: any(t > t0 and v < last - 5 for t, v in list(n.cnt)), 40)
    first = next(((t, v) for t, v in list(n.cnt) if t > t0 and v < last - 5), None)
    if first and wait(lambda: len(n.boot) > 0, 5): rt.append(first[0] - t0); bm.append(n.boot[-1][1])
    else: rt.append(None)
good = [x for x in rt if x is not None]
check("reset to first counter message", len(good) == NRESET, f"seconds {', '.join('%.2f' % x if x else 'none' for x in rt)}; board boot_ms {bm}")
# the echo and service still work after the resets
m = Int32(); m.data = 4242; n.echo.pop(4242, None); n.pub_echo.publish(m)
check("echo after reset", wait(lambda: 4242 in n.echo, 5), "echo after the last reset")
print("RESULT " + ("PASS" if not fails else "FAIL " + ",".join(fails)), flush=True)
rclpy.shutdown(); os._exit(0 if not fails else 1)
