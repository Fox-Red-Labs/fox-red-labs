"""Compile the reviewed Linux board export to a read-only, two-rail configuration."""
import argparse
import ast
import hashlib
import json
import re
import subprocess
from fractions import Fraction
from pathlib import Path

# First Spin tools/binding-export at 2c0802f5de. An edit plus a new self-hash
# must not authorize a different device, rail, or plan on this shared bus.
REVIEWED = "09bf25f4111fb1eb0f5e1a10f66436be27ab80675fbd1de3606fae8ef90e2993"
PLAN = "db88ce09125c8a638ba48a8300dd1b9299992dfc79bf9296963311e9626c84a4"
CONTRACT = "f0ed2938d871124aa44d82ecab5175b8858708784d1e8630be32b2532508e09b"
# Regenerated with the same First Spin planner after declaring ina228_observe.
# Pin each plan to its contract. No cross-version substitution.
OBSERVER_PLAN = "f98c523b3385f49b216125d1b2139bc264dda19022f1bc79b4637adade78f624"
OBSERVER_API = "a15951e364600f9251ddb69210bc95cb8203b93d877829dd16e2514a33d87fd2"


# Compose 85ee8ab101 regenerated against OBSERVER_API. Its saved plan
# cites the previous contract and must never replace the acquisition plan.
COMPOSE_PLAN = "240558ffeb0a284a8cae6f53da574f03a823d9995cb72e63cd2af56fca8f89c1"
MASKED_PLAN = "1102d9daa85986de5608b4f992f5ab22e83d7b1e19ea0ef5d82c05b4612c7070"
MASKED_CONTRACT = "ddf122727deb2bd1807f8f3a9b9a62327b616dbd330f78358088fac17ce18a9d"
# 23 Dec. Same 30 rows, changed issue date and contract citations only.
DECODE_PLAN = "fb74b94646aa1d5c26aa565eb969d22dcc70e1cfdcbb7090eea16a77fe8a0767"
DECODE_CONTRACT = "33b97b72673734170eecdbde0c3d39e2ba1b7dcb22275a9039c1dbeb8f38d197"
REVIEWED_PAIRS = {(PLAN, CONTRACT), (OBSERVER_PLAN, OBSERVER_API),
                  (COMPOSE_PLAN, OBSERVER_API), (MASKED_PLAN, MASKED_CONTRACT),
                  (DECODE_PLAN, DECODE_CONTRACT)}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def unique(fields):
    d = dict(fields)
    if len(fields) != len(d):
        raise ValueError("duplicate key in binding")
    return d


def header(stack, export, plan, contract):
    doc = json.loads(export, object_pairs_hook=unique)
    binding = doc.pop("binding_sha256")
    digest = sha(json.dumps(doc, sort_keys=True, separators=(",", ":"), allow_nan=False).encode())
    board = sha(stack.replace(b"\r\n", b"\n"))
    if digest != binding or binding != REVIEWED:
        raise ValueError("binding is stale or outside the reviewed pair")
    if board != doc["board_sha256"] or doc["inputs"] != {"stack.json": board}:
        raise ValueError("wrong board stack")
    if (sha(plan), sha(contract)) not in REVIEWED_PAIRS:
        raise ValueError("bench plan or kit contract changed, check their revision pair")
    if json.loads(plan)["binding_sha256"] != binding:
        raise ValueError("bench plan or kit contract changed")
    bus, = doc["buses"]
    controller, = bus["controllers"]
    linux = controller["linux"]
    lines = [f'#define BINDING "{binding}"', f'#define BOARD_HASH "{board}"',
             f'#define BUS_PATH "{linux["dev"]}"', f'#define BUS_NODE "{linux["node"]}"']
    core, aux = bus["targets"]
    for key, target in (("CORE", core), ("AUX", aux)):
        resistance = Fraction(str(target["measurement"]["shunt_ohm"])) * 1000
        if resistance.denominator != 1:
            raise ValueError("nonintegral milliohms")
        lines += [f'#define {key}_ADDR {target["addr7"]}', f'#define {key}_MOHM {resistance}']
    return "\n".join(lines) + "\n"


def check_sources(stack, read):
    """After header() has pinned this stack, check its local citations offline."""
    doc = json.loads(stack)
    sampler = "am62l-evm/tools/pwr.py"
    files = {sampler: read(sampler)}
    # Look at the nominal table without executing the sampler. A stale
    # tuple can still be quoted in a comment after a shunt or address edit.
    tables = [ast.literal_eval(node.value) for node in ast.parse(files[sampler]).body
              if isinstance(node, ast.Assign) and isinstance(node.value, ast.List)
              and any(isinstance(t, ast.Name) and t.id == "RAILS" for t in node.targets)]
    if len(tables) != 1:
        raise ValueError("expected one literal nominal RAILS table in " + sampler)
    for part in doc["host_board"]["fitted_parts"]:
        name = part["id"].removeprefix("PM_")
        address = int(part["address"]["v"], 0)
        ohm = part["measurement"]["shunt_ohm"]["v"]
        matches = [(a, r) for key, a, r in tables[0] if key == name]
        if matches != [(address, ohm)] or sum(a == address for _, a, _ in tables[0]) != 1:
            actual = [(hex(a), r) for a, r in matches]
            raise ValueError(f"{name}: SPRUJG8B table 2-30 in stack {address:#x}, {ohm} ohm, "
                             f"{sampler} {actual} (require unique rail and address)")

    def visit(value):
        if isinstance(value, list):
            for item in value:
                visit(item)
        elif isinstance(value, dict):
            if "file" in value:
                path = value["file"]
                if path not in files:
                    files[path] = read(path)
                if not value.get("quote") or value["quote"] not in files[path]:
                    raise ValueError(f"stale citation in {path}: {value.get('quote')!r}")
            for item in value.values():
                visit(item)
    visit(doc)


def compile_stack(stack, *, source_rev=None, repo=None):
    data = (stack / "stack.json").read_bytes()
    path = "portability/parts/ina228/contract.json"
    if source_rev is not None:
        if not re.fullmatch(r"[0-9a-f]{40}", source_rev):
            raise ValueError("expected a full notebook revision")
        check_sources(data, lambda path: subprocess.check_output(
            ["git", "show", source_rev + ":" + path], cwd=repo, text=True))
        contract = subprocess.check_output(["git", "show", source_rev + ":" + path], cwd=repo)
    else:
        contract = (Path(__file__).resolve().parents[3] / path).read_bytes()
    return header(data, (stack / "out/binding.json").read_bytes(),
                  (stack / "bench/plan.json").read_bytes(), contract)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("stack", type=Path)
    ap.add_argument("--source-rev", help="check cited notebook files at this full commit from the current repo")
    args = ap.parse_args()
    print(compile_stack(args.stack, source_rev=args.source_rev), end="")
