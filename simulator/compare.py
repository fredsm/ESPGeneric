"""Compare two offline simulator packages with the same Phase 20 inputs."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics
import subprocess
import tempfile

from check import PROFILES


def compare(baseline, candidate, profiles, rounds=6):
    if rounds < 2 or rounds % 2:
        raise ValueError("Use an even number of rounds for balanced execution order")
    if baseline.samefile(candidate):
        raise ValueError("Supply distinct baseline and candidate executables")
    reports = {}
    for size, ram in PROFILES:
        for renderer in (["packet"] if size == "128x64" else ["packet", "lvgl"]):
            name = renderer + "-" + size
            benchmark = profiles / name / "benchmark.txt"
            flags = ["--size", size, "--psram", str(ram)]
            if renderer == "lvgl":
                flags.append("--lvgl")
            expected = None
            samples = {"baseline": [], "candidate": []}
            pair = [("baseline", baseline), ("candidate", candidate)]
            with tempfile.TemporaryDirectory() as work:
                for i in range(rounds):
                    for label, exe in (pair if i % 2 == 0 else reversed(pair)):
                        output = subprocess.check_output([exe, *flags, "--replay", benchmark],
                                                         cwd=work, text=True, timeout=60)
                        rows = [line.split(",") for line in output.splitlines() if "," in line]
                        if len(rows) != 110 or any(len(row) != 5 for row in rows):
                            raise ValueError(f"{name} missing benchmark observations")
                        route = [row[:4] for row in rows]
                        if expected is not None and route != expected:
                            raise ValueError(f"{name} route or transferred bytes changed")
                        expected = route
                        samples[label].extend(float(row[4]) for row in rows[10:])
            reports[name] = {}
            for label, values in samples.items():
                if any(not math.isfinite(v) or v < 0 for v in values):
                    raise ValueError(f"Invalid timing for {name}")
                reports[name][label] = dict(n=len(values), median_us=round(statistics.median(values), 1),
                                            p95_us=sorted(values)[math.ceil(len(values) * .95) - 1])
            print(name, reports[name], flush=True)
    return {"sha256": {label: hashlib.sha256(path.read_bytes()).hexdigest() for label, path in pair},
            "profiles": reports}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("baseline", type=Path)
    cli.add_argument("candidate", type=Path)
    cli.add_argument("profiles", type=Path, help="Desktop report directory created by qualify.py")
    cli.add_argument("output", type=Path)
    cli.add_argument("--rounds", type=int, default=6)
    args = cli.parse_args()
    result = compare(args.baseline.resolve(), args.candidate.resolve(), args.profiles.resolve(), args.rounds)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
