"""Translate Callisto layout text into an ESPGeneric removable layout draft."""
import argparse
from pathlib import Path
import re
import struct

TOOLS = {"uptime seconds": 1, "free heap bytes": 2, "wait milliseconds": 3}
SCREENS = {"time": 0, "shortcuts": 1, "system": 2}
CONTROLS = {"brightness": 0, "wifi": 1, "bluetooth": 2, "gps": 3, "sd": 4,
            "volume": 5, "rotation": 6, "timeout": 7, "panel": 8, "nfc": 9,
            "lora": 10, "power_saving": 11}


def convert(data):
    if len(data) > 8192 or b"\0" in data:
        raise ValueError("Invalid layout size or embedded NUL")
    entries, skipped, screens, controls = {}, [], [0], []
    rows = cols = 0
    seen = set()
    vertical = {}
    for number, line in enumerate(data.decode("utf-8-sig").splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        key, sep, value = map(str.strip, line.partition("="))
        if not key or not sep or key in seen:
            raise ValueError(f"Malformed or repeated key at line {number}")
        seen.add(key)
        values = [s.strip().lower() for s in value.split(",") if s.strip()]
        if key == "shortcuts.grid":
            if not re.fullmatch("[1-6]x[1-6]", value):
                raise ValueError("Expected columns x rows from 1 to 6")
            cols, rows = map(int, value.split("x"))
        elif key in ("tools.order", "tools.hide", "shortcuts.tools"):
            for name in values:
                if name not in TOOLS:
                    skipped.append((number, name))
                    continue
                tool = TOOLS[name]
                entries[tool] = entries.get(tool, 0) | {"tools.order": 0, "tools.hide": 1,
                                                       "shortcuts.tools": 2}[key]
        elif key == "quick.actions" and value == "settings, lock":
            continue
        elif key in ("home.swipe_up", "home.swipe_down"):
            vertical[key] = value
        elif key in ("home.swipe_left.stack", "home.swipe_right.stack", "quick.controls"):
            ids, order = (CONTROLS, controls) if key == "quick.controls" else (SCREENS, screens)
            for name in values:
                if name not in ids:
                    skipped.append((number, name))
                elif ids[name] not in order:
                    order.append(ids[name])
        else:
            skipped.append((number, key))
    if not seen:
        raise ValueError("Empty layout")
    pair = vertical.get("home.swipe_up", "tools"), vertical.get("home.swipe_down", "quick_controls")
    if pair not in (("tools", "quick_controls"), ("quick_controls", "tools")):
        skipped.append((0, "unsupported vertical mapping"))
    controls += [v for v in range(12) if v not in controls]
    payload = b"".join(struct.pack("<HBB", ident, flags, 0)
                       for ident, flags in entries.items()).ljust(64, b"\0")
    payload += bytes(screens).ljust(3, b"\0") + bytes([len(screens), 0, cols, rows, 0,
                     pair == ("quick_controls", "tools"), 0] + controls)
    checksum = 1
    for byte in payload:
        checksum = (33*checksum+byte) & 0xffffffff
    return b"EM\x01\x00" + struct.pack("<I", checksum) + payload, skipped


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--output", type=Path, help="Write a new eg-preview-8.bin for explicit import")
    opts = parser.parse_args()
    with opts.source.open("rb") as stream:
        blob, ignored = convert(stream.read(8193))
    for line_number, item in ignored:
        print(f"Skipped line {line_number} / {item}")
    print(f"Draft {len(blob)} bytes, {len(ignored)} skipped mappings")
    if opts.output:
        with opts.output.open("xb") as stream:
            stream.write(blob)
