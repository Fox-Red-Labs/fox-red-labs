# SPDX-License-Identifier: BSD-3-Clause
"""chirptool explain <file.cfg> | chirptool design --range-res M --max-range M --max-speed M/S --frame-ms MS"""
import argparse
import sys

from . import calc, cfg, design as dsg, explain as ex


def cmd_explain(a):
    lines = cfg.parse_file(a.file)
    fields, problems = ex.render_fields(lines)
    print("== Commands in %s" % a.file)
    print("\n".join(fields))
    p, pr, _ = calc.params_from_lines(lines)
    problems += pr
    if p is None:
        print("\n== Cannot derive numbers")
        print("\n".join(ex.render_messages({"msgs": []}, problems)))
        return 2
    d = calc.derive(p)
    print("\n== Derived numbers")
    print("\n".join(ex.render_derived(d)))
    msgs = ex.render_messages(d, problems)
    print("\n== Warnings (%d)" % len(msgs))
    print("\n".join(msgs) if msgs else "none")
    print("\n== Sources\n" + "\n".join(ex.legend()))
    return 2 if any(l == "error" for l, _ in d["msgs"]) or problems else 0


def cmd_design(a):
    try:
        p, d, notes = dsg.design(a.range_res, a.max_range, a.max_speed, a.frame_ms, vel_res=a.vel_res, device=a.device,
                                 fstart=a.start_freq, tx_mask=a.tx_mask, rx_mask=a.rx_mask)
    except dsg.DesignError as e:
        print("no design: %s" % e)
        return 1
    print("== Targets: range resolution <= %g m, max range >= %g m, max speed >= %g m/s, frame %g ms%s"
          % (a.range_res, a.max_range, a.max_speed, a.frame_ms, (", velocity resolution <= %g m/s" % a.vel_res) if a.vel_res else ""))
    print("== Proposed lines (%s mode)" % d["design_mode"])
    lines = dsg.cfg_lines(p)
    print("\n".join(lines))
    print("lowPowerCfg 1    (the design assumes low-power modes on: interchirp idle minimum 6 us, T2 sec.1)")
    if a.out:
        with open(a.out, "w") as f:
            f.write("% chirptool design: range res <= %g m, max range >= %g m, max speed >= %g m/s, frame %g ms. Chirp and frame lines only.\n" % (a.range_res, a.max_range, a.max_speed, a.frame_ms))
            f.write("\n".join(lines) + "\n")
        print("wrote %s" % a.out)
    print("\n== Explanation of the proposal")
    fields, _ = ex.render_fields(cfg.parse_text("\n".join(lines)))
    print("\n".join(fields))
    print("\n== Derived numbers")
    print("\n".join(ex.render_derived(d)))
    msgs = ex.render_messages(d, [])
    print("\n== Warnings (%d)" % (len(msgs) + len(notes)))
    out = msgs + ["NOTE  " + n for n in notes]
    print("\n".join(out) if out else "none")
    print("\n== Sources\n" + "\n".join(ex.legend()))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="chirptool", description="Explain, check and design the chirp configuration of a TI low-power 60 GHz radar (IWRL6432 class). Offline; no sensor needed.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    e = sub.add_parser("explain", help="print what a .cfg file's chirp and frame commands mean")
    e.add_argument("file")
    e.set_defaults(fn=cmd_explain)
    g = sub.add_parser("design", help="propose chirp and frame fields for targets")
    g.add_argument("--range-res", type=float, required=True, help="range resolution to meet or beat, metres")
    g.add_argument("--max-range", type=float, required=True, help="farthest range to cover, metres")
    g.add_argument("--max-speed", type=float, required=True, help="largest unambiguous speed, m/s")
    g.add_argument("--frame-ms", type=float, required=True, help="frame period, milliseconds")
    g.add_argument("--vel-res", type=float, default=None, help="velocity resolution to meet or beat, m/s (default: 32 Doppler samples)")
    g.add_argument("--device", choices=("6432", "1432"), default="6432", help="6432: 57-64 GHz; 1432: 76-81 GHz")
    g.add_argument("--start-freq", type=float, default=None, help="ramp start frequency, GHz")
    g.add_argument("--tx-mask", type=int, default=3)
    g.add_argument("--rx-mask", type=int, default=7)
    g.add_argument("--out", default=None, help="write the proposed lines to this .cfg file")
    g.set_defaults(fn=cmd_design)
    a = ap.parse_args(argv)
    return a.fn(a)
