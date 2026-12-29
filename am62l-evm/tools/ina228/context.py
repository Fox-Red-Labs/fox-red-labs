"""Read categorical Linux state after acquisition. No unique IDs, mount paths or device names in the output."""
from collections import Counter
import json
from pathlib import Path
import re


def read(path):
    try:
        return path.read_text().strip()
    except (OSError, UnicodeError):
        return None


def root_bus(root):
    # Use the mounted root's major:minor, not a boot argument or a guessed sdX.
    for line in (read(root / "proc/self/mountinfo") or "").splitlines():
        fields = line.split()
        if len(fields) < 5 or fields[4] != "/" or not re.fullmatch(r"\d+:\d+", fields[2]):
            continue
        try:
            path = (root / "sys/dev/block" / fields[2]).readlink()
        except OSError:
            return "unknown"
        if any(re.fullmatch(r"usb\d+", part) for part in path.parts):
            return "usb"
        if "mmc_host" in path.parts:
            return "mmc"
    return "unknown"


def board_info(root):
    """SPRUJG8B §2.6.11 and U-Boot board/ti/common/board_detect.h, AM6 layout."""
    dev = root / "sys/bus/i2c/devices/0-0051"
    node = root / "sys/firmware/devicetree/base/bus@f0000/i2c@20000000/eeprom@51"
    try:
        if (read(dev / "name") != "24c512" or (dev / "driver").resolve().name != "at24"
                or (dev / "of_node").resolve() != node):
            return None
        # Stop at schematic/BOM revision, before manufacturing and serial fields.
        with (dev / "eeprom").open("rb", buffering=0) as f:
            data = f.read(38)
            f.seek(0)
            if len(data) != 38 or f.read(38) != data:
                return None
    except (OSError, RuntimeError):
        return None
    if (data[:10] != bytes.fromhex("aa5533ee01fc00102e00")
            or data[10:26].rstrip(b"\0") != b"AM62L-EVM"
            or data[28:32] != b"0181" or not re.fullmatch(rb"[A-Za-z0-9 ._-]+", data[26:])):
        return None
    return dict(name="AM62L-EVM", version=data[26:28].decode(), proc_number="0181",
                variant=data[32:34].decode(), pcb_revision=data[34:36].decode(),
                schematic_bom_revision=data[36:38].decode(), prefix_hex=data.hex(),
                source="at24 0-0051", assembly_label=None)


def snapshot(root):
    usb = root / "sys/bus/usb/devices"
    counts = Counter()
    try:
        for device in usb.iterdir():
            # Count devices once. Skip root hubs and per-interface entries.
            if re.fullmatch(r"\d+-\d+(?:\.\d+)*", device.name):
                state = read(device / "power/runtime_status")
                counts[state if state in ("active", "suspended") else "other_or_unknown"] += 1
    except OSError:
        counts = None
    return {"when": "after_reader", "board_eeprom": board_info(root),
            "root_bus": root_bus(root), "usb_device_runtime_counts": counts}


if __name__ == "__main__":
    print("rail_context=" + json.dumps(snapshot(Path("/")), sort_keys=True))
