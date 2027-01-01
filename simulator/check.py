"""Replay and capture both renderers. Only generated, synthetic data enters the report."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import struct
import subprocess
import zlib

ROOT = Path(__file__).resolve().parent
PROFILES = (("128x64", 0), ("240x320", 0), ("410x502", 8), ("480x800", 32), ("800x480", 8))


def png(path):
    header, geometry, level, data = path.read_bytes().split(b"\n", 3)
    w, h = map(int, geometry.split())
    if header != b"P6" or level != b"255" or len(data) != 3*w*h or len(set(data)) < 2:
        raise ValueError(path)

    def chunk(name, body):
        return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name+body))

    rows = b"".join(b"\0"+data[i:i+3*w] for i in range(0, len(data), 3*w))
    path.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" +
        chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
        chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    return hashlib.sha256(data).hexdigest()


def check(exe, dest, compare, desktop):
    report = {}
    for size, ram in PROFILES:
        for backend in (["packet", "lvgl"] if compare and size != "128x64" else ["packet"]):
            name = f"{backend}-{size}"
            out = dest / name
            out.mkdir(exist_ok=True, parents=True)
            cmd = [str(exe), "--size", size, "--psram", str(ram)]
            if backend == "lvgl":
                cmd.append("--lvgl")

            def run(*args):
                test = subprocess.run(cmd+list(args), cwd=out, capture_output=True, text=True,
                                      env=dict(os.environ, SDL_VIDEODRIVER="dummy"), timeout=180)
                if test.returncode:
                    raise RuntimeError((test.args, test.returncode, test.stdout[-200:], test.stderr[-500:]))
                return test.stdout

            if desktop:
                run("--smoke")
            stress = run("--stress", "1000")
            if "stress=10000 launches=1000 drops=0 owners=0" not in stress:
                raise ValueError(stress)
            replay = ROOT / ("mono.txt" if size == "128x64" else "walkthrough.txt")
            raw = run("--replay", str(replay))
            (out / "trace.txt").write_text(raw)
            images = {p.stem: png(p) for p in sorted(out.glob("*.ppm"))}
            if "masked" in images or "faults=1" not in raw:
                raise ValueError(f"Privacy or display recovery failure on {name}")
            if "home" not in images or len(set(images.values())) != len(images):
                raise ValueError((name, images))
            if backend == "lvgl":
                packet = f"packet-{size}"
                def routes(trace):
                    return [row.split(",")[:3] for row in trace.splitlines() if "," in row]
                if routes(raw) != routes((dest / packet / "trace.txt").read_text()):
                    raise ValueError(f"Route divergence on {size}")
                for scene in ("keyboard", "digits"):
                    if images[scene] != report[packet]["images"][scene]:
                        raise ValueError(f"Shared keyboard divergence on {size}")
            if size == "480x800":
                run("--replay", str(replay))
                if images != {p.stem: png(p) for p in sorted(out.glob("*.ppm"))}:
                    raise ValueError("nondeterministic frames")
            benchmark = out / "benchmark.txt"
            benchmark.write_text("swipe down\ntap 33\nswipe up\nswipe up\nswipe down\n"*22)
            trace = run("--replay", str(benchmark))
            (out / "performance.txt").write_text(trace)
            rows = [line.split(",") for line in trace.splitlines() if "," in line][10:]
            times = sorted(float(row[4]) for row in rows)
            stats = dict(median_us=statistics.median(times), p95_us=times[math.ceil(.95*len(times))-1],
                         count=len(times), mean_bytes=statistics.mean(int(r[3]) for r in rows))
            report[name] = dict(stats=stats, images=images, stress=stress.splitlines())
            print(name, stats, flush=True)
            (dest / "report.json").write_text(json.dumps(report, indent=2)+"\n")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("exe", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("--compare", action="store_true")
    cli.add_argument("--desktop", action="store_true")
    opts = cli.parse_args()
    check(opts.exe.resolve(), opts.output.resolve(), opts.compare, opts.desktop)
