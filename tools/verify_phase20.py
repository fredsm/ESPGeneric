"""Compare an exported GitHub Actions job list to the exact firmware catalog."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

from tools.ci_matrix import load_cases


def reconcile(jobs, revision, cases):
    """Require the merged, paginated jobs of one workflow attempt."""
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("Provide the full commit SHA")
    if not isinstance(jobs, list) or not cases or len(jobs) != len(cases) + 1:
        raise ValueError("Expected one validation job and the complete build matrix")
    expected = Counter((row["target"], row["variant"], row["case"]) for row in cases)
    for field in ("run_id", "run_attempt"):
        if len({job.get(field) for job in jobs if isinstance(job, dict)}) > 1:
            raise ValueError("Mixed workflow runs or attempts")
    seen = set()
    actual = Counter()
    validations = 0
    for job in jobs:
        if not isinstance(job, dict) or not job.get("id") or job["id"] in seen:
            raise ValueError("Invalid or duplicate job ID")
        seen.add(job["id"])
        if job.get("head_sha") != revision:
            raise ValueError("Results belong to another revision")
        if job.get("status") != "completed" or job.get("conclusion") != "success":
            raise ValueError(f"Unsuccessful job {job.get('name')}")
        if job.get("name") == "Board and composition validation":
            validations += 1
            continue
        match = re.fullmatch(r"firmware(?:-overflow)? / Build \(([^ /]+) / ([^ /]+) / ([^ /]+)\)",
                             job.get("name", ""))
        if not match:
            raise ValueError(f"Unexpected job {job.get('name')}")
        actual[match.groups()] += 1
    if validations != 1 or actual != expected:
        raise ValueError(f"Catalog mismatch, missing {expected-actual}, extra {actual-expected}")
    return {"revision": revision, "jobs": len(jobs),
            "builds": dict(Counter(row["target"] for row in cases))}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("revision")
    cli.add_argument("jobs", type=Path, help="Merged JSON array, all pages of the same run")
    args = cli.parse_args()
    print(json.dumps(reconcile(json.loads(args.jobs.read_text(encoding="utf8")), args.revision,
                               load_cases()[0]), indent=2))
