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
import time
import gps_bridge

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


def persistence(exe, dest):
    """Independent process restarts, torn write, missing media, invalid policy."""
    import tempfile
    with tempfile.TemporaryDirectory(dir=dest) as directory:
        out = Path(directory)
        script = out / "session.txt"

        def run(lines):
            script.write_text(lines)
            result = subprocess.run([str(exe), "--state", "--replay", str(script)], cwd=out,
                                    capture_output=True, text=True, timeout=120)
            if result.returncode:
                raise RuntimeError((lines, result.stderr[-300:]))
            return result.stdout

        gps = "swipe up\npick 69\n"
        record = out / "eg-preview-9.bin"
        run(gps + "pick 80\ntick 4100\npick 80\nbalanced\n")
        if record.exists():
            raise ValueError("Private acquisition persisted GPS data")
        run(gps + "pick 80\ntick 4100\npick 86\npick 93\n")
        saved = record.read_bytes()
        run(gps + "pick 86\nbalanced\npick 95\ntap 1\ntick 500\nbalanced\n")
        run(gps + "pick 86\ninject 12\npick 94\npick 94\n")
        if record.read_bytes() != saved:
            raise ValueError("Interrupted GPS save changed parking")
        run(gps + "pick 86\npick 95\ntap 1\ntick 500\nbalanced\n")
        run(gps + "pick 86\npick 94\npick 94\n")
        if record.read_bytes() == saved:
            raise ValueError("Confirmed parking clear failed")

        points = gps + "pick 84\n"
        run(gps + "pick 80\ntick 4100\npick 84\npick 93\n")
        rename = "pick 118\nexpect keyboard\nkey a\nkey !\ntick 100\n"
        run(points + rename + "place a\npick 126\ngroup 1\nbalanced\n")
        run(points + "pick 96\npick 125\nkey a\nkey !\ntick 100\nplace a\ngroup 1\nbalanced\n")
        good = record.read_bytes()
        run(points + "inject 12\npick 126\ngroup 1\nplace a\nbalanced\n")
        if record.read_bytes() != good:
            raise ValueError("Failed group change modified storage")
        record.write_bytes(good[:-1] + bytes([good[-1] ^ 1]))
        run(points + "noentry\nbalanced\n")
        # v1 ends at the four-byte aligned history field, before v2 metadata.
        legacy = (1).to_bytes(4, "little") + good[4:-12]
        record.write_bytes(legacy)
        run(points + "place a\ngroup 0\nbalanced\n")
        if record.read_bytes() != legacy:
            raise ValueError("Passive GPS restore changed a legacy record")
        run(points + "pick 126\ngroup 1\n")
        run(points + "place a\ngroup 1\n")
        empty = points + "pick 96\n"
        run(empty + "pick 124\nkey a\nkey !\ntick 100\nnoentry\nbalanced\n")
        run(empty + "pick 124\ndigits\nkey 1\nsymbols\nkey ,\nkey -\ndigits\nkey 2\nkey !\ntick 100\nmanual\nbalanced\n")
        run(empty + "manual\npick 126\ngroup 1\n" + rename + "manual\npick 127\nplace a\nbalanced\n")
        start = "swipe up\ntap 15\n"
        run(start + "pick 130\npick 181\npick 140\nblocked 1\n")
        run("blocked 1\nallowed 2\n")
        run(start + "pick 130\npick 181\ninject 12\npick 140\nblocked 1\n")
        run("blocked 1\n")
        run(start + "pick 128\npick 155\npick 140\n")
        run("list 1\n")
        run(start + "pick 128\npick 155\npick 141\nlist 0\n")
        run("list 1\n")
        run(start + "pick 132\npick 166\npick 168\nexpect keyboard\nkey a\nkey !\npick 140\n")
        run("profile a\n")
        run(start + "pick 129\npick 133\npick 170\ntap 1\ntap 1\nlight 80\n")
        run(start + "pick 129\npick 133\npick 170\npick 140\n")
        run("light 90\ntick 32000\nsleep 1\nclick 20\nsleep 0\nexpect home\n")
        package = start + "pick 131\npick 136\npick 190\n"
        run(package + "pick 191\npick 191\nversion 1\n")
        run(package + "inject 12\npick 191\npick 191\nversion 1\n")
        run("version 1\n")
        run(package + "pick 191\npick 191\nversion 2\n")
        run("version 2\n")
        run(package + "pick 192\npick 192\nversion 1\n")
        run("version 1\n")
        run(package + "pick 193\npick 193\nversion 0\n")
        run("version 0\n")
        blob = out / "eg-preview-1.bin"
        blob.write_bytes(b"bad")
        run("blocked 1\nblocked 2\n")
        if blob.read_bytes() != b"bad":
            raise ValueError("Corrupt policy overwritten during boot")
        print("Persistence, rollback and fail-closed checks passed", flush=True)


def check(exe, dest, compare, desktop):
    dest.mkdir(exist_ok=True, parents=True)
    persistence(exe, dest)
    import tempfile
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        root = Path(tmp)
        def private_run(text):
            (root / "test.txt").write_text(text)
            run = subprocess.run([exe, "--state", "--size", "240x320", "--replay", "test.txt"],
                                 cwd=root, capture_output=True, timeout=60)
            if run.returncode:
                raise RuntimeError("Private restart regression", run.stderr[-200:])
            if b"demosecret" in run.stdout + run.stderr or (root / "forbidden.ppm").exists():
                raise ValueError("Private data leaked")
        private_run((ROOT / "private.txt").read_text())
        for file in root.glob("eg-private-*.bin"):
            if any(marker in file.read_bytes() for marker in (b"syntheticphrase", b"demosecret", b"248613", b"Library")):
                raise ValueError("Cleartext record")
        unlock = "locked 1\npick 18\nsecret 248613\nlocked 0\n"
        private_run(unlock + "swipe up\npick 70\npick 40\nsecret syntheticphrase\nentries 101\ntap 1\n"
                    "pick 71\npick 40\nsecret 248613\nentries 3\ninject 3\nlocked 1\n")
        private_run("locked 1\npick 18\nsecret 999999\nlocked 1\n")
        book = root / "eg-private-0.bin"
        blob = book.read_bytes()
        book.write_bytes(blob[:-1])
        private_run("locked 1\npick 18\nsecret 248613\nlocked 1\n")
    print("Protected restart, capture denial and tamper checks passed", flush=True)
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
            if size == "240x320" and backend == "packet":
                key = os.urandom(32)
                feed = out / "synthetic.bin"
                script = out / "external.txt"
                for valid in (False, True):
                    script.write_text("swipe up\npick 69\npick 80\ntick 100\n" +
                                      ("remote 1\ntick 3200\nexpired" if valid else "rejectfix") +
                                      "\npick 80\nbalanced\n")
                    stamp = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
                    payload = json.dumps(dict(version=1, valid=True, latitude=37.75,
                                         longitude=-122.4167, accuracy_m=5, timestamp=stamp)).encode()
                    gps_bridge.publish(feed, key if valid else os.urandom(32), payload)
                    subprocess.run(cmd + ["--gps-snapshot", feed.name, "--replay", script.name],
                                   cwd=out, check=True, timeout=20, stdout=subprocess.DEVNULL,
                                   env=dict(os.environ, SDL_VIDEODRIVER="dummy", EG_GPS_KEY=key.hex()))
                feed.unlink()
                print("Signed external provider, authentication failure and expiry passed")
            if size == "240x320" and backend == "packet":
                audit = run("--replay", str(ROOT / "security.txt"))
                if "grants=10000" not in audit:
                    raise ValueError("Grant regression")
                (out / "security.log").write_text(audit)
                run("--replay", str(ROOT / "private-files.txt"))
            mixed = run("--replay", str(ROOT / "private-workload.txt"))
            if "Private cycles=7 " not in mixed or "lost=0 input_drops=0" not in mixed or "gaps=0" not in mixed:
                raise ValueError(mixed)
            (out / "private-workload.log").write_text(mixed)
            stress = run("--stress", "1000")
            if "manager_actions=10000 drops=0 owners=0" not in stress:
                raise ValueError(stress)
            if "stress=10000 launches=1000 drops=0 owners=0" not in stress:
                raise ValueError(stress)
            replay = ROOT / ("mono.txt" if size == "128x64" else "walkthrough.txt")
            raw = run("--replay", str(replay))
            (out / "trace.txt").write_text(raw)
            scenes = [out / line.split()[1] for line in replay.read_text().splitlines()
                      if line.startswith("save ") and "masked" not in line]
            images = {p.stem: png(p) for p in scenes}
            if (out / "masked.ppm").exists():
                raise ValueError("Masked capture leaked")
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
                if images != {p.stem: png(p) for p in scenes}:
                    raise ValueError("nondeterministic frames")
            manager_trace = run("--replay", str(ROOT / "managers.txt"))
            (out / "managers.log").write_text(manager_trace)
            for scene in ("manage", "layout", "settings", "display", "catalog", "bundles", "inspect", "card", "device"):
                images[scene] = png(out / (scene+".ppm"))
            if backend == "lvgl" and routes(manager_trace) != routes((dest / packet / "managers.log").read_text()):
                raise ValueError(f"Manager route divergence on {size}")
            inspection = run("--replay", str(ROOT / "inspector.txt"))
            (out / "inspector.log").write_text(inspection)
            if "transfer and failure checks passed" not in inspection:
                raise ValueError(inspection)
            for scene in ("health", "memory", "pressure-ram", "tasks", "events", "crashes", "report",
                          "volumes", "files", "text", "hex", "copied", "progress", "cancelled"):
                images[scene] = png(out / (scene+".ppm"))
            secure = run("--replay", str(ROOT / "private.txt"))
            (out / "private.log").write_text(secure)
            if (out / "forbidden.ppm").exists() or ",expect,home" not in secure:
                raise ValueError("Private screen leak or unlock failure")
            for name18 in ("vault", "wallet"):
                images[name18] = png(out / (name18 + ".ppm"))
            workload = run("--replay", str(ROOT / "gps-workload.txt"))
            (out / "gps-workload.log").write_text(workload)
            if "GPS concurrent bytes=8192" not in workload or "lost=0 input_drops=0" not in workload:
                raise ValueError(workload)
            endurance = run("--replay", str(ROOT / "endurance.txt"))
            (out / "endurance.log").write_text(endurance)
            if "Shutdown retry and release passed" not in endurance:
                raise ValueError(endurance)
            geo = run("--replay", str(ROOT / "geo.txt"))
            (out / "geo.log").write_text(geo)
            if "Map rollback, cache release and assistance validation passed" not in geo:
                raise ValueError(geo)
            for scene in ("archive", "folder", "vector", "places", "assistance", "timeout"):
                images[scene] = png(out / (scene + ".ppm"))
            if images["archive"] != images["folder"] or images["archive"] == images["vector"]:
                raise ValueError(f"Tile provider output mismatch at {size}")
            gps_trace = run("--replay", str(ROOT / "gps.txt"))
            (out / "gps.log").write_text(gps_trace)
            if "GPS verified" not in gps_trace:
                raise ValueError(gps_trace)
            for scene in ("gps", "fix", "satellites", "sky", "history", "parked", "find",
                          "point", "map", "recording", "playback", "recovered", "route", "stale",
                          "package-failure", "interrupted", "forward", "reverse"):
                images[scene] = png(out / (scene+".ppm"))
            if backend == "lvgl":
                for canvas in ("map", "sky"):
                    if images[canvas] != report["packet-" + size]["images"][canvas]:
                        raise ValueError(f"GPS canvas mismatch on {size} {canvas}")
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
