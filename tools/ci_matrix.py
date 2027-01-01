"""Validate the native CI catalog and choose fast, targeted or full matrices.

The budget catalog is an independent identity/coverage fence. No firmware
content or build outputs are reused by the planner.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys

from tools.board_profiles import ROOT, TARGETS, ProfileError, exact_keys, load_registry, read_json, require, slug, validate_board
from tools.build import resolve_request
from tools.build_selection import load_modules, load_presets, MODES

CATALOG = "profiles/ci-build-cases.json"
BUDGETS = "profiles/stage-0-budgets.json"
GROUPS = {"foundation", "storage", "connectivity", "power", "presentation",
          "tools", "peripherals", "management", "automation", "ota"}
IDENTITY = ("target", "board", "variant", "case", "mode", "preset", "drivers", "features", "expect")
FIELDS = set(IDENTITY) | {"group", "fast", "fixture", "publish"}
SHARED = {
    "eg_firmware_common": {"ota-activation", "ota-single"},
    "eg_ethernet_common": {"ethernet-native", "ethernet-spi"},
    "eg_storage_fat": {"storage-flash", "storage-sdspi", "storage-sdmmc"},
    "eg_storage_sd_media": {"storage-sdspi", "storage-sdmmc"},
}
CORE = {"eg_board", "eg_platform", "eg_system", "eg_events", "eg_lifecycle",
        "eg_resources", "eg_driver", "eg_memory", "eg_capabilities", "eg_config"}
# The Stage 10 foundation adds a strictly isolated layout/verification branch.
# Only these exact before/after contents in the feature-introduction commit
# are targeted. Any other shared build/verifier edit retains full CI.
OTA_FOUNDATION_TRANSITIONS = {
    "CMakeLists.txt": (
        "871278cc839cde264940ca182b097f0a9746b5002b9bd5ac48c73cb4d32211ef",
        "38912d23be1b6b3937759a94bf4121d3c588c3766b752e1f969a64aa0a25332c",
    ),
    "tools/build.py": (
        "9f028d100adbf7c009517d01e9dfa919e762d80caf342de5256288001230ede9",
        "c1b17c79f1bd9a2ffac43945cb0b630e19b1fe3f4b6788f7bf3d1d3a254d84c2",
    ),
    "tools/build_selection.py": (
        "739c004b5ff62d01a9f766973a545f0a629f0c484ab96e2f26acf2fa53246094",
        "0759899c679bcad304b8207dbe74dcbddd8bfdbac3bfd17b1b22036812db6d68",
    ),
    "tools/verify_composition.py": (
        "b6a85d1b5f4298675a29af57e56287d770b6975be932f20965214ac1c8ac138f",
        "361f699546f743790ce18c3dfe31ab80ea18f3888b1782c340a1ebf8e7727c35",
    ),
    "tools/verify_stage0.py": (
        "f9f4b0a7e9a75e891e93ffea1fac062e136016028d28261ac0e7aaabc452d319",
        "a3a38b4804fc6575c2c3a1703e2823634c64ee5e9359efbbd765dde8455baeb7",
    ),
}
# Stage 11A-C changes only host-side selection/provenance. Allow this exact
# frontend transition, not arbitrary future edits to the shared build path.
CONFIGURATION_FRONTEND_TRANSITION = (
    "47914e6e722eebf743b2c17ad34eab1be264ca497e2beb49785249820865bb2b",
    "73fdfbe2835949608832c8bdfc7d3d724b80fc65eb54ed6fb707fa1720b231c8",
)
SDK_ALIASES = {
    "ota-storage-flash": {"ota"},
    "ota-single-net": {"firmware-recovery-https"},
    "storage-fat": SHARED["eg_storage_fat"],
    "ble-wifi-coex": {"ble-native", "wifi-native"},
    "wifi-sta-only": {"wifi-native"},
}


def ids(value):
    require(isinstance(value, str), "CI module list must be a string")
    items = value.split(",") if value else []
    require(all(slug(x) for x in items) and len(set(items)) == len(items), "invalid CI module list")
    return items


def key(row):
    return row["target"] + "/" + row["case"]


def load_cases(root=ROOT, *, inspect_case=None):
    catalog = read_json(root / CATALOG)
    exact_keys(catalog, {"schema_version", "cases"}, "CI catalog")
    require(type(catalog["schema_version"]) is int and catalog["schema_version"] == 1 and
            isinstance(catalog["cases"], list) and catalog["cases"], "invalid CI catalog")
    boards, modules = load_registry(root / "boards"), load_modules(root)
    presets = load_presets(modules, root)
    budgets = read_json(root / BUDGETS)["cases"]
    seen, covered = set(), set()
    cases = catalog["cases"]
    for row in cases:
        exact_keys(row, FIELDS, "CI case")
        require(row["target"] in TARGETS and row["mode"] in MODES and
                all(slug(row[k]) for k in ("variant", "case", "preset")) and
                (row["board"] == "" or slug(row["board"])) and row["group"] in GROUPS and
                type(row["fast"]) is bool and type(row["publish"]) is bool, "invalid CI case metadata")
        ident = key(row)
        require(ident not in seen and ident in budgets, f"duplicate or unbudgeted CI case: {ident}")
        seen.add(ident)
        board_id = row["board"] or "generic-" + row["target"]
        fixture = row["fixture"]
        require(isinstance(fixture, str), "invalid CI fixture")
        registry = boards
        if fixture:
            path = PurePosixPath(fixture)
            require(path.parent == PurePosixPath("tests/fixtures") and path.suffix == ".json" and
                    fixture == path.as_posix() and (root / fixture).is_file() and
                    board_id not in boards and not row["publish"], f"invalid or publishable fixture: {ident}")
            raw = validate_board(read_json(root / fixture))
            require(raw["id"] == board_id, f"fixture board identity differs: {ident}")
            registry = {**boards, board_id: raw}
        else:
            require(board_id in boards and row["publish"], f"missing board or artifact policy: {ident}")
        request = {"schema_version": 1, "board": board_id, "variant": row["variant"],
                   "mode": row["mode"], "preset": row["preset"], "features": ids(row["features"]),
                   "drivers": ids(row["drivers"]), "exclude": []}
        board, selection = resolve_request(registry, modules, presets, request, row["target"])
        expected = sorted(ids(row["expect"]))
        entry = budgets[ident]
        require(expected == sorted(selection["selected"]) == entry["selected"] and
                (entry.get("board", "generic-" + row["target"]), entry["variant"], entry["mode"]) ==
                (board["id"], board["memory"]["id"], selection["mode"]), f"CI composition/budget mismatch: {ident}")
        if inspect_case is not None:
            inspect_case(row, board, selection)
        covered.update(expected)
    require(seen == set(budgets), "CI catalog must include every budgeted case")
    require(covered == set(modules), "some declared modules have no native CI coverage")
    require(all(any(r["fast"] and r["target"] == target for r in cases) for target in TARGETS),
            "fast CI must cover both targets")
    require(len(cases) <= 512, "CI catalog exceeds two 256-job shards")
    return cases, modules


def direct_changes(paths, modules, cases):
    """Map optional providers and known shared helpers to resolved module IDs.

    A structural build/SDK change or unclassified production file triggers
    full coverage instead of silently assuming it is harmless.
    """
    by_component = {m["component"]: {k} for k, m in modules.items()}
    affected, explicit, broad = set(), set(), []
    for name in paths:
        p = PurePosixPath(name)
        parts = p.parts
        if not parts:
            continue
        top = parts[0]
        if top in ("components", "optional_components") and len(parts) >= 2:
            component = parts[1]
            if component in by_component or component in SHARED:
                affected.update(by_component.get(component, SHARED.get(component, set())))
            elif component not in CORE:
                broad.append(name)
        elif top in ("features", "drivers") and len(parts) >= 2:
            if parts[1] in modules:
                affected.add(parts[1])
            else:
                broad.append(name)
        elif top == "boards" and len(parts) >= 2:
            try:
                board_id = read_json(ROOT / p)["id"] if p.name == "board.json" else None
            except (OSError, ValueError, KeyError, TypeError):
                board_id = None
            matches = [r for r in cases if (r["board"] or "generic-" + r["target"]) == board_id]
            if matches:
                explicit.update(map(key, matches))
            else:
                broad.append(name)
        elif top == "tests" and len(parts) >= 2 and parts[1] == "fixtures":
            matches = [r for r in cases if r["fixture"] == name]
            if matches:
                explicit.update(map(key, matches))
            else:
                broad.append(name)
        elif top == "recovery" or name in {"partitions.ota-single.csv","partitions.ota-single-net.csv","tools/single_recovery.py"}:
            affected.add("ota-single")
        elif name in {"partitions.ota.csv", "partitions.ota-storage-flash.csv", "tools/ota_profile.py", "tools/ota_manifest.py"}:
            affected.update({"ota", "ota-single"} & set(modules))
        elif name.startswith("sdkconfig.") and name.endswith(".defaults"):
            module = name[len("sdkconfig."):-len(".defaults")]
            if module in modules or module in SDK_ALIASES:
                affected.update({module} if module in modules else SDK_ALIASES[module])
            else:
                broad.append(name)
        elif (top in {"docs", "tests", ".github", ".vscode", "main"} or
              name in {"README.md", ".gitignore", CATALOG, BUDGETS,
                       "tools/ci_matrix.py", "tools/ci_build.sh", "profiles/firmware-configurations.json",
                       "schemas/build-profile-v1.schema.json", "schemas/firmware-configurations-v1.schema.json"} or
              name.startswith("profiles/examples/")):
            # Core/main changes are covered by representative integration
            # cases; stage closure or major core changes use explicit full CI.
            # CI catalog changes additionally select new/changed rows.
            pass
        else:
            broad.append(name)
    return affected, explicit, broad


def choose(cases, modules, mode, groups=(), paths=(), changed_cases=(), missing_base=False):
    require(mode in {"fast", "targeted", "full"}, "invalid CI mode")
    groups = set(groups)
    available = {r["group"] for r in cases}
    require(groups <= available, "unknown or empty targeted group: " + ", ".join(sorted(groups - available)))
    require((mode == "targeted") == bool(groups), "select groups only for targeted CI")
    if mode == "full":
        return cases, "full", "explicit full regression"
    selected = {key(r) for r in cases if r["fast"]}
    if mode == "targeted":
        selected.update(key(r) for r in cases if r["group"] in groups)
        reason = "fast baseline + complete groups: " + ", ".join(sorted(groups))
    else:
        affected, explicit, broad = direct_changes(paths, modules, cases)
        if missing_base or broad:
            return cases, "full", "comparison unavailable" if missing_base else "structural/unclassified change: " + ", ".join(broad[:5])
        selected.update(explicit)
        selected.update(changed_cases)
        # Dispatch UI budgets are a distinct no-growth fence, not a proxy
        # for the more feature-rich management UI composition.
        if affected & {"automation", "automation-dispatch"}:
            selected.update(key(r) for r in cases if r["case"]=="automation-dispatch-ui")
        # OTA layout, authenticated streaming and HTTPS isolation are independent
        # regression gates; retain all OTA cases when the transport is changed.
        if affected & {"ota", "ota-https", "ota-stream", "ota-local", "ota-activation", "ota-management", "ota-console", "firmware-update", "firmware-sd", "firmware-recovery-https"}:
            selected.update(key(r) for r in cases if r["group"]=="ota")
        # Network factory recovery has its own image/DIRAM and native link
        # gates. Retain the SD coexistence gate as well as serial recovery.
        if "ota-single" in affected:
            selected.update(key(r) for r in cases if r["case"] in {"firmware-update-sd", "firmware-recovery-https"})
        require(selected <= {key(r) for r in cases}, "unknown changed CI case")
        # At most two representatives per affected module per applicable
        # target, reusing fast cases and transitive dependencies. Manual
        # targeted mode is exhaustive, not this representative selection.
        for module in sorted(affected):
            for target in TARGETS:
                candidates = [r for r in cases if r["target"] == target and module in ids(r["expect"])]
                if not candidates:
                    continue
                isolated = min(candidates, key=lambda r: (len(ids(r["expect"])), key(r)))
                selected.add(key(isolated))
                if not any(key(r) in selected and len(ids(r["expect"])) > len(ids(isolated["expect"])) for r in candidates):
                    coexist = max(candidates, key=lambda r: (len(ids(r["expect"])), key(r)))
                    selected.add(key(coexist))
        # Keep landscape and portrait keyboard coverage independent of
        # which composition currently has the most enabled modules.
        if "ui-keyboard" in affected:
            selected.update(key(r) for r in cases if r["case"] in {"ui-keyboard-fixture", "portrait-sd-fixture", "ui-shell-fixture", "ui-managers-fixture",
                                                                   "gps-ui-fixture", "gps-offline-fixture", "private-ui-fixture"})
        reason = "fast baseline + representative affected modules: " + (", ".join(sorted(affected)) or "none")
    return [r for r in cases if key(r) in selected], mode, reason


def comparison(base, head, cases):
    """Compare exact push/PR commits, including code removed by a rename."""
    if not re.fullmatch(r"[0-9a-f]{40}", base) or not re.fullmatch(r"[0-9a-f]{40}", head) or base == "0"*40:
        return [], [], True
    try:
        run = subprocess.run(["git", "diff", "--name-only", "-z", "--no-renames", base, head, "--"],
                             cwd=ROOT, check=True, capture_output=True)
        paths = run.stdout.decode("utf-8").rstrip("\0").split("\0") if run.stdout else []
    except (subprocess.CalledProcessError, UnicodeError):
        return [], [], True
    changed = []
    frontend = "tools/build.py"
    if frontend in paths and "profiles/firmware-configurations.json" in paths:
        prior = subprocess.run(["git", "show", base + ":" + frontend], cwd=ROOT, capture_output=True)
        if prior.returncode == 0:
            try:
                before = prior.stdout.decode("utf-8").replace("\r\n", "\n")
                after = (ROOT / frontend).read_text(encoding="utf-8")
                if tuple(hashlib.sha256(s.encode()).hexdigest() for s in (before, after)) == CONFIGURATION_FRONTEND_TRANSITION:
                    paths.remove(frontend)
            except (OSError, UnicodeError):
                pass
    if "features/firmware-recovery-https/manifest.json" in paths:
        # Exact optional network recovery layout and composition changes only.
        transitions = {'CMakeLists.txt': ('fe0644ff7fa433b007f073be476a06e0d4d04abed62534d87f7a6e8b0a9c6f4f', 'd717a62ae33503f3db74a4a60bfa43de76178ce5ecb6bcdd13ebf0a5b114d5de'), 'tools/build_selection.py': ('b17279a4703b8aa3a4ae01b779f06d5e12c3dfaa0185de24981bcc86a45bec6a', '3a99410ff6a3b138c2ace4a9752df5a8eb88ecb86cf3cd321729f4433ebd2c55'), 'tools/verify_composition.py': ('aababb6530cdadbf12716c7baa30aa4a8c64c3d1cac6ffcc622dbfc23dd7057d', 'c9db27a1ed2602338a2e752c868a5df0022264f800da2697346d0425eb82a194'), 'tools/verify_stage0.py': ('f3d36a225ef9c9a38cd77f0570f4e918ceb0b3b2f9da0e65312db3f590826050', 'e587febcc4a54dc9194eb0e5318f09c35e35b43ff4d64e713e536d3381f7ad40')}
        for path,(before,after) in transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git","show",base+":"+path],cwd=ROOT,capture_output=True)
            current = (ROOT/path).read_text(encoding="utf-8").encode()
            if prior.returncode==0 and hashlib.sha256(prior.stdout).hexdigest()==before and hashlib.sha256(current).hexdigest()==after:
                paths.remove(path)
    if "features/firmware-sd/manifest.json" in paths:
        # Exact reviewed optional SD composition and ELF isolation checks.
        transitions = {'tools/build_selection.py': ('1769145e46f93db3a6ef71c0bebc1399745ae065c5c418a575cef8db3f7f9684', 'b17279a4703b8aa3a4ae01b779f06d5e12c3dfaa0185de24981bcc86a45bec6a'), 'tools/verify_composition.py': ('c21e6de013165905654f5f03f1e6e8ffffc4b458f2b0feef0eb7376f58da3905', 'aababb6530cdadbf12716c7baa30aa4a8c64c3d1cac6ffcc622dbfc23dd7057d')}
        for path,(before,after) in transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git","show",base+":"+path],cwd=ROOT,capture_output=True)
            current = (ROOT/path).read_text(encoding="utf-8").encode()
            if prior.returncode==0 and hashlib.sha256(prior.stdout).hexdigest()==before and hashlib.sha256(current).hexdigest()==after:
                paths.remove(path)
    if "sdkconfig.firmware-update.defaults" in paths and "CMakeLists.txt" in paths:
        # Only the reviewed opt-in owner-task stack default.
        prior = subprocess.run(["git","show",base+":CMakeLists.txt"],cwd=ROOT,capture_output=True)
        current = (ROOT/"CMakeLists.txt").read_text(encoding="utf-8").encode()
        if prior.returncode==0 and hashlib.sha256(prior.stdout).hexdigest()=="436ac60af1c6db8dffc2fb30f4e5e4f7ded47f2e35324cee2c97e4fbbae31fe2" and hashlib.sha256(current).hexdigest()=="fe0644ff7fa433b007f073be476a06e0d4d04abed62534d87f7a6e8b0a9c6f4f":
            paths.remove("CMakeLists.txt")
    if "features/firmware-update/manifest.json" in paths:
        # Exact optional Stage 10AD gates; other shared changes remain full.
        transitions = {'CMakeLists.txt': ('19cebd941af4db17670930aa583e0b52565680a62276308d07fd40698cba7ff9', '436ac60af1c6db8dffc2fb30f4e5e4f7ded47f2e35324cee2c97e4fbbae31fe2'), 'tools/build_selection.py': ('1d976ccbeb3573ddc5c74dbf9ae21f5b1e3df11bdb2cd42d7193d3a93624ccb9', '1769145e46f93db3a6ef71c0bebc1399745ae065c5c418a575cef8db3f7f9684'), 'tools/verify_composition.py': ('11a6a4a94573a63f0df4e0935fa6b63c5df7071860b931074ab85a61d9e50c41', 'c21e6de013165905654f5f03f1e6e8ffffc4b458f2b0feef0eb7376f58da3905')}
        for path,(before,after) in transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git","show",base+":"+path],cwd=ROOT,capture_output=True)
            current = (ROOT/path).read_text(encoding="utf-8").encode()
            if prior.returncode==0 and hashlib.sha256(prior.stdout).hexdigest()==before and hashlib.sha256(current).hexdigest()==after:
                paths.remove(path)
    if "features/ota-single/manifest.json" in paths:
        # Reviewed release-only layout/verification branch, not a blanket shared-file exception.
        single_transitions = {'CMakeLists.txt': ('d9763bd673652ff9db8c069e128ded30ebce0962e2012726a1c732f99a321d02', '19cebd941af4db17670930aa583e0b52565680a62276308d07fd40698cba7ff9'), 'tools/build.py': ('c1b17c79f1bd9a2ffac43945cb0b630e19b1fe3f4b6788f7bf3d1d3a254d84c2', '47914e6e722eebf743b2c17ad34eab1be264ca497e2beb49785249820865bb2b'), 'tools/verify_composition.py': ('74758934552e798bc899952a9dc800c6d2d4e5537891f39b8565e81ee9eddaec', '11a6a4a94573a63f0df4e0935fa6b63c5df7071860b931074ab85a61d9e50c41'), 'tools/verify_stage0.py': ('fd810e36b1482f2a8730ab52115514ba355c0ed42b7171d42383175c907875b0', 'f3d36a225ef9c9a38cd77f0570f4e918ceb0b3b2f9da0e65312db3f590826050')}
        for path,(before,after) in single_transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git","show",base+":"+path],cwd=ROOT,capture_output=True)
            current = (ROOT/path).read_text(encoding="utf-8").encode()
            if prior.returncode==0 and hashlib.sha256(prior.stdout).hexdigest()==before and hashlib.sha256(current).hexdigest()==after:
                paths.remove(path)
    if "features/ota-management/manifest.json" in paths:
        # Exact optional management/console composition gates.
        transitions = {'tools/build_selection.py': ('af6de54f9e1023a3240a4b186ecdbade24ee1053c40ad893dd266c726e88e8cd', '1d976ccbeb3573ddc5c74dbf9ae21f5b1e3df11bdb2cd42d7193d3a93624ccb9'), 'tools/verify_composition.py': ('e58febaf091359724936527d4f9321e29bcedef7ec60a9df33bd010da8aff6ac', '74758934552e798bc899952a9dc800c6d2d4e5537891f39b8565e81ee9eddaec')}
        for path,(before,after) in transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git", "show", base + ":" + path], cwd=ROOT, capture_output=True)
            current = (ROOT / path).read_text(encoding="utf-8").encode()
            if (prior.returncode == 0 and hashlib.sha256(prior.stdout).hexdigest() == before and
                    hashlib.sha256(current).hexdigest() == after):
                paths.remove(path)
    if "features/ota-activation/manifest.json" in paths:
        # Exact isolated activation gates only; arbitrary shared edits remain full.
        activation_transitions = {'tools/build_selection.py': ('0759899c679bcad304b8207dbe74dcbddd8bfdbac3bfd17b1b22036812db6d68', 'af6de54f9e1023a3240a4b186ecdbade24ee1053c40ad893dd266c726e88e8cd'), 'tools/verify_composition.py': ('41370a2b2a84fe0f3a3bdda393ea685c05f2dbfe21ef1998b047a9556143e63c', 'e58febaf091359724936527d4f9321e29bcedef7ec60a9df33bd010da8aff6ac')}
        for path,(before,after) in activation_transitions.items():
            if path not in paths:
                continue
            prior = subprocess.run(["git", "show", base + ":" + path], cwd=ROOT, capture_output=True)
            current = (ROOT / path).read_text(encoding="utf-8").encode()
            if (prior.returncode == 0 and hashlib.sha256(prior.stdout).hexdigest() == before and
                    hashlib.sha256(current).hexdigest() == after):
                paths.remove(path)
    if "features/ota-https/manifest.json" in paths and "CMakeLists.txt" in paths:
        previous_cmake = subprocess.run(["git", "show", base + ":CMakeLists.txt"], cwd=ROOT, capture_output=True)
        current_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8").encode()
        if (previous_cmake.returncode == 0 and
                hashlib.sha256(previous_cmake.stdout).hexdigest() == "38912d23be1b6b3937759a94bf4121d3c588c3766b752e1f969a64aa0a25332c" and
                hashlib.sha256(current_cmake).hexdigest() == "d9763bd673652ff9db8c069e128ded30ebce0962e2012726a1c732f99a321d02"):
            paths.remove("CMakeLists.txt")
    if "features/ota/manifest.json" in paths:
        for path, (before, after) in OTA_FOUNDATION_TRANSITIONS.items():
            if path not in paths:
                continue
            old = subprocess.run(["git", "show", base + ":" + path], cwd=ROOT, capture_output=True)
            if old.returncode:
                continue
            try:
                prior = old.stdout.decode("utf-8").replace("\r\n","\n")
                current = (ROOT / path).read_text(encoding="utf-8")
                if (hashlib.sha256(prior.encode()).hexdigest(), hashlib.sha256(current.encode()).hexdigest()) == (before, after):
                    paths.remove(path)
            except (OSError, UnicodeError):
                pass
    # The migration replaces only the legacy hard-coded CLI case choices
    # with the independent budget keys. Treat every other verifier edit
    # as structural/full; the only exception is this exact parser change.
    verifier = "tools/verify_stage0.py"
    if verifier in paths:
        old_verifier = subprocess.run(["git", "show", base + ":" + verifier], cwd=ROOT, capture_output=True)
        if old_verifier.returncode == 0:
            try:
                old_text = old_verifier.stdout.decode("utf-8")
                new_text = (ROOT / verifier).read_text(encoding="utf-8")
                prefix = '    parser.add_argument("--case", required=True, choices='
                replacement = prefix + 'sorted({k.split("/", 1)[1] for k in read_json(ROOT / "profiles/stage-0-budgets.json")["cases"]}))'
                prior = [line for line in old_text.splitlines() if line.startswith(prefix)]
                fence_line = '    for name in ("stage6_final_reference", "stage7_final_reference", "stage8_final_reference"):'
                fence_new = fence_line.replace('"stage8_final_reference")', '"stage8_final_reference", "stage9_final_reference")')
                # Only append the Stage 10 measured fence; preserve historical exact migrations.
                fence10 = fence_new.replace('):', ') + ("stage10_final_reference",):')
                stage10_exact = old_text.splitlines().count(fence_new) == 1 and new_text.splitlines() == [
                    fence10 if line == fence_new else line for line in old_text.splitlines()]
                stage9_with10 = fence_line.replace('):', ') + ("stage10_final_reference",):')
                stage9_exact = old_text.splitlines().count(stage9_with10) == 1 and new_text.splitlines() == [
                    fence10 if line == stage9_with10 else line for line in old_text.splitlines()]
                if stage10_exact or stage9_exact or (len(prior) == 1 and new_text.splitlines() == [replacement if line == prior[0] else line for line in old_text.splitlines()]) or (
                        old_text.splitlines().count(fence_line) == 1 and new_text.splitlines() == [fence_new if line == fence_line else line for line in old_text.splitlines()]):
                    paths.remove(verifier)
            except (OSError, UnicodeError):
                pass
    # Only this exact optional-console symbol correction is non-structural.
    composition = "tools/verify_composition.py"
    if composition in paths:
        old_composition = subprocess.run(["git", "show", base + ":" + composition], cwd=ROOT, capture_output=True)
        if old_composition.returncode == 0:
            try:
                old_text = old_composition.stdout.decode("utf-8").splitlines()
                new_text = (ROOT / composition).read_text(encoding="utf-8").splitlines()
                prior = '                           or (panel_console and symbol == "eg_console_run_cooperative"))'
                corrected = '                           or ((panel_console or {"automation-dispatch", "serial-console"} <= expected) and symbol == "eg_console_run_cooperative"))'
                if old_text.count(prior) == 1 and new_text == [corrected if line == prior else line for line in old_text]:
                    paths.remove(composition)
                    paths.append("features/automation-dispatch/manifest.json")
                    changed += [key(r) for r in cases if r["case"] == "automation-management-serial"]
                else:
                    previous = [
                        '            require(not ({"esp_ota_begin", "esp_ota_write", "esp_ota_end", "esp_ota_set_boot_partition"} & symbols),',
                        '                    "OTA foundation must not link update operations")',
                        '            require({"esp_ota_get_running_partition", "esp_ota_get_boot_partition"} <= symbols,',
                        '                    "missing native OTA discovery")']
                    replacement = [
                        '            require({"esp_ota_begin", "esp_ota_write", "esp_ota_end", "esp_ota_abort",',
                        '                     "esp_ota_get_running_partition", "esp_ota_get_boot_partition",',
                        '                     "esp_ota_get_next_update_partition", "esp_image_get_metadata"} <= symbols,',
                        '                    "missing native OTA staging operations")',
                        '            require(not ({"esp_ota_set_boot_partition", "esp_ota_resume", "esp_ota_write_with_offset",',
                        '                          "esp_ota_mark_app_valid_cancel_rollback", "esp_ota_mark_app_invalid_rollback_and_reboot"} & symbols),',
                        '                    "OTA staging must not link activation, resume or rollback operations")']
                    old = "\n".join(old_text)
                    block = "\n".join(previous)
                    if old.count(block) == 1 and "\n".join(new_text) == old.replace(block, "\n".join(replacement)):
                        paths.remove(composition)
                        paths.append("features/ota/manifest.json")
                    else:
                        auth_anchor = '        panel_console = {"web-panel", "serial-console"} <= expected'
                        auth_gate = [
                            auth_anchor,
                            '        if "ota" in expected:',
                            '            require({"mbedtls_ecdsa_verify", "mbedtls_sha256_update", "esp_ota_get_partition_description"} <= symbols,',
                            '                    "missing native OTA authentication linkage")']
                        if old.count(auth_anchor) == 1 and "\n".join(new_text) == old.replace(auth_anchor, "\n".join(auth_gate)):
                            paths.remove(composition)
                            paths.append("features/ota/manifest.json")
                    if "features/ota-https/manifest.json" in paths and composition in paths:
                        ota_https_gate = """        if "ota-https" in expected:
            require("esp_http_client" in built and
                    {"esp_http_client_init", "esp_http_client_open", "esp_http_client_read",
                     "esp_http_client_cleanup", "esp_http_client_fetch_headers"} <= symbols,
                    "missing native HTTPS OTA download linkage")
        elif "ota" in expected and "wifi-hosted" not in expected:
            require("esp_http_client_init" not in symbols, "OTA-only build must not link HTTP client")
"""
                        if "\n".join(new_text).count(ota_https_gate) == 1 and "\n".join(new_text).replace(ota_https_gate, "") == old:
                            paths.remove(composition)
            except (OSError, UnicodeError):
                pass
    selector = "tools/build_selection.py"
    if selector in paths:
        old_selector = subprocess.run(["git", "show", base + ":" + selector], cwd=ROOT, capture_output=True)
        if old_selector.returncode == 0:
            try:
                old_text = old_selector.stdout.decode("utf-8").splitlines()
                new_text = (ROOT / selector).read_text(encoding="utf-8").splitlines()
                anchor = '    return "power" in selected and set(selected) <= allowed'
                insertion = ['    if "automation-dispatch" in selected:',
                             '        allowed |= {"automation", "automation-persistence", "automation-dispatch"}']
                if old_text.count(anchor) == 1 and new_text == old_text[:old_text.index(anchor)] + insertion + old_text[old_text.index(anchor):]:
                    paths.remove(selector)
                    paths.append("features/automation-dispatch/manifest.json")
            except (OSError, UnicodeError):
                pass
    if CATALOG in paths:
        old = subprocess.run(["git", "show", base + ":" + CATALOG], cwd=ROOT, capture_output=True)
        if old.returncode == 0:
            try:
                prior = {key(r): r for r in json.loads(old.stdout)["cases"]}
                changed += [key(r) for r in cases if prior.get(key(r)) != r]
            except (ValueError, KeyError, TypeError):
                return paths, [], True
        # First migration has no old catalog. Its exact historical
        # identities are independently checked by the migration test.
    if BUDGETS in paths:
        old = subprocess.run(["git", "show", base + ":" + BUDGETS], cwd=ROOT, capture_output=True)
        if old.returncode:
            return paths, [], True
        try:
            previous = json.loads(old.stdout)
            current = read_json(ROOT / BUDGETS)
            if any(previous.get(k) != current.get(k) for k in ("schema_version", "sdk")):
                return paths, [], True
            # Independent per-case limits and measured fences can change
            # without a catalog row changing. Include every affected build.
            refs = {k for k in previous.keys() | current.keys() if k.endswith("_final_reference")}
            def fence(doc, ref, ident):
                r = doc.get(ref, {})
                measured = r.get("measurements", {}).get(ident)
                return (measured, r.get("growth")) if measured is not None else None
            changed += [key(r) for r in cases if previous["cases"].get(key(r)) != current["cases"][key(r)] or
                        any(fence(previous, ref, key(r)) != fence(current, ref, key(r)) for ref in refs)]
        except (OSError, ValueError, KeyError, TypeError):
            return paths, [], True
    return paths, sorted(set(changed)), False


def matrix_shards(selected):
    require(0 < len(selected) <= 512, "invalid native matrix size")
    return selected[:256], selected[256:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("fast", "targeted", "full"), default="fast")
    parser.add_argument("--groups", default="")
    parser.add_argument("--base", default="")
    parser.add_argument("--head", default="")
    parser.add_argument("--automatic", action="store_true")
    parser.add_argument("--github-output", type=Path)
    args = parser.parse_args()
    try:
        cases, modules = load_cases()
        paths, changed, missing = comparison(args.base, args.head, cases) if args.automatic else ([], [], False)
        groups = [g.strip() for g in args.groups.split(",")] if args.groups else []
        selected, effective, reason = choose(cases, modules, args.mode, groups, paths, changed, missing)
        matrix = json.dumps({"include": selected}, separators=(",", ":"))
        print(f"CI {effective}: {len(selected)}/{len(cases)} native cases ({reason})", file=sys.stderr)
        if args.github_output:
            with args.github_output.open("a", encoding="utf-8") as out:
                first, second = matrix_shards(selected)
                compact = lambda rows: json.dumps({"include": rows}, separators=(",", ":"))
                out.write(f"matrix={compact(first)}\noverflow={compact(second)}\noverflow_count={len(second)}\nmode={effective}\ncount={len(selected)}\n")
            summary = os.environ.get("GITHUB_STEP_SUMMARY")
            if summary:
                with Path(summary).open("a", encoding="utf-8") as out:
                    out.write(f"## CI selection: {effective}\n\n{len(selected)} of {len(cases)} native cases.\n\n{reason}\n\n")
                    out.write("\n".join("- " + key(r) + " (" + r["variant"] + ")" for r in selected) + "\n")
        else:
            print(matrix)
        return 0
    except (ProfileError, OSError, ValueError, KeyError, TypeError) as error:
        print(f"CI selection failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
