#!/usr/bin/env python3
"""Write a C header from a part contract (parts/<part>.json) so a host test checks the driver against the contract's numbers.
    python3 gen_contract.py ../parts/opt3001.json out_dir     -> out_dir/opt3001_contract.h"""
import json, pathlib, sys
src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
c = json.loads(src.read_text())
if c.get("schema") != "frl.part-contract/1":
    sys.exit(f"{src}: not a frl.part-contract/1 file")
P = c["part"].upper()
r, rec = c["registers"], next(iter(c["recipes"].values()))
L = [f"/* Generated from {src.name} by gen_contract.py. Do not edit. */",
     f"#define {P}_ADDR7_OPTIONS {{ {', '.join(o['addr7'] for o in c['bus']['addr7_options'])} }}",
     f"#define {P}_REG_RESULT {r['result']['reg']}", f"#define {P}_REG_CONFIG {r['config']['reg']}",
     f"#define {P}_READY_MASK {r['config']['ready_mask']}",
     f"#define {P}_REG_MFR {r['manufacturer_id']['reg']}", f"#define {P}_MFR_ID {r['manufacturer_id']['expect']}",
     f"#define {P}_REG_DEV {r['device_id']['reg']}", f"#define {P}_DEV_ID {r['device_id']['expect']}",
     f"#define {P}_CONFIG_WORD {rec['write_config']}", f"#define {P}_READY_AFTER_MS {rec['ready_after_ms']}",
     f"#define {P}_EXPONENT_MAX {c['decode']['exponent_max']}",
     f"#define {P}_POLL_MS {c['driver']['poll_ms']}", f"#define {P}_MAX_POLLS {c['driver']['max_polls']}",
     f"#define {P}_VECTORS {{ {', '.join('{%s, %du}' % (v['word'], v['centilux']) for v in c['vectors'])} }}"]
out.mkdir(parents=True, exist_ok=True)
(out / f"{c['part'].lower()}_contract.h").write_text("\n".join(L) + "\n")
