"""Run offline desktop acceptance with a fresh state directory per replay."""
import argparse
import hashlib
import html
import json
import os
from pathlib import Path
import subprocess
import sys

from check import PROFILES, ROOT


def run(out, label, args, timeout=900, **env):
    log = out / (label + ".log")
    print(label, flush=True)
    with log.open("w", encoding="utf8") as stream:
        result = subprocess.run(args, cwd=out, stdout=stream, stderr=subprocess.STDOUT,
                                env=dict(os.environ, **env), timeout=timeout)
    if result.returncode:
        raise RuntimeError(f"{label} failed, see {log}")
    return log.read_text(encoding="utf8", errors="replace")


def sweep(exe, out):
    summary = {}
    for ram in (0, 8, 16, 32):
        work = out / f"ram-{ram}"
        work.mkdir()
        cmd = [exe, "--size", "240x320", "--psram", str(ram)]
        raw = run(work, "mixed", cmd + ["--replay", ROOT / "private-workload.txt"], 90)
        for marker in (f"psram_mib={ram} ", "lost=0 input_drops=0", "gaps=0", "Private cycles="):
            if marker not in raw:
                raise ValueError(f"Missing {marker} for {ram} MiB")
        summary[str(ram)] = raw.splitlines()[:4]
    (out / "capacity.json").write_text(json.dumps(summary, indent=2))


def gallery(out, browser, destination=None):
    # Only public walkthrough scenes. Do not copy the writable simulator state.
    review = destination or out / "review"
    review.mkdir()
    data = json.loads((out / "desktop/report.json").read_text())
    if len(data) != 9:
        raise ValueError("Incomplete desktop suite")
    index = ['<!doctype html><html lang="en"><meta charset="utf-8">',
             '<meta name="viewport" content="width=device-width,initial-scale=1">',
             '<title>ESPGeneric | Desktop review</title><style>',
             'body{margin:4vw;background:#101c25;color:#edf7ff;font:16px system-ui}',
             'nav a{padding:8px 12px;background:#1e3240;border-radius:8px}nav{display:flex;flex-wrap:wrap;gap:1em}a{color:#8be3d1}h2{margin-top:2em}',
             'section{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(230px,100%),1fr));gap:16px}',
             'figure{background:#1e3240;padding:16px;margin:0;border-radius:12px}',
             'img{display:block;object-fit:contain;width:100%;height:320px;image-rendering:auto}',
             'figcaption{margin-top:12px;text-align:center}small{color:#a8c8da}</style>',
             '<h1>ESPGeneric / Desktop review</h1><p>Synthetic profiles · Select an image for full size.</p>']
    groups = {}
    public = ("home", "quick", "tools", "recent", "layout", "settings", "catalog", "health",
              "memory", "pressure-ram", "files", "cancelled", "gps", "sky", "map", "recording")
    for profile, row in data.items():
        groups[profile] = [out / "desktop" / profile / (scene + ".png")
                           for scene in public if scene in row["images"]]
        if not {"home", "memory", "files", "map"} <= {p.stem for p in groups[profile]}:
            raise ValueError(profile)
    if browser:
        groups["Panel"] = sorted((out / "browser").glob("*.png"))
        if len(groups["Panel"]) < 23:
            raise ValueError("Missing Panel captures")
    index.append('<nav>' + ' '.join(f'<a href="#{g}">{g}</a>' for g in groups) + '</nav>')
    hashes = {}
    for group, pictures in groups.items():
        ram = dict(PROFILES).get(group.split("-")[-1])
        info = "Loopback and native owner fixtures" if ram is None else f"{ram} MiB simulated PSRAM"
        index.append(f'<h2 id="{group}">{group}</h2><p>{info}</p><section>')
        for image in pictures:
            name = group + "-" + image.name
            blob = image.read_bytes()
            hashes[name] = hashlib.sha256(blob).hexdigest()
            (review / name).write_bytes(blob)
            index.append(f'<figure><a href="{name}"><img loading="lazy" src="{name}" '
                         f'alt="{html.escape(image.stem)}"></a><figcaption>{html.escape(image.stem.replace("-", " ").title())}</figcaption></figure>')
        index.append('</section><p><a href="#">Back to profiles</a></p>')
    (review / "index.html").write_text("\n".join(index) + "</html>", encoding="utf8")
    (review / "captures.json").write_text(json.dumps(hashes, indent=2))
    print(f"{len(hashes)} review images", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--headless", type=Path, required=True)
    parser.add_argument("--chrome", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    desktop, headless, chrome = (p.resolve(strict=True) for p in (args.exe, args.headless, args.chrome))
    if desktop.samefile(headless):
        parser.error("Use a separate SDL-free build")
    out.mkdir(parents=True)
    python = sys.executable
    sweep(desktop, out)
    for slot, size, ram in (("left", "240x320", "0"), ("right", "480x800", "32")):
        work = out / slot
        work.mkdir()
        run(work, "split", [desktop, "--size", size, "--psram", ram, "--smoke"],
            30, SDL_VIDEODRIVER="dummy", EG_PREVIEW_SLOT=slot)
    for name, exe, flags in (("desktop", desktop, ["--desktop", "--compare"]), ("headless", headless, [])):
        run(out, name, [python, ROOT / "check.py", exe, out / name, *flags])
        report = json.loads((out / name / "report.json").read_text())
        expected = {f"packet-{size}" for size, _ in PROFILES}
        if flags:
            expected |= {f"lvgl-{size}" for size, _ in PROFILES[1:]}
        if set(report) != expected:
            raise ValueError(f"Missing profiles in {name}")
        for profile in report:
            root = out / name / profile
            for log in root.glob("*.log"):
                if any(marker in log.read_bytes() for marker in (b"demosecret", b"syntheticphrase")):
                    raise ValueError(f"Private marker in {log}")
    run(out, "restricted", [python, ROOT / "verify_panel.py", headless, out / "restricted"])
    run(out, "browser", [python, ROOT / "verify_panel.py", desktop, out / "browser",
                         "--compare", "--chrome", chrome])
    gallery(out, True)


if __name__ == "__main__":
    main()
