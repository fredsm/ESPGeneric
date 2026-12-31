# ESPGeneric CI strategy

## CI-A–CI-D: one catalog, three validation modes

All firmware builds use the same pinned ESP-IDF v5.5.2 image and native
frontend. Every mode also runs the entire host suite. The 203 historical
native configurations (103 S3, 100 P4) and every independent memory budget
are retained in `profiles/ci-build-cases.json`; no firmware code, selection
default or budget was changed by this migration. Synthetic board fixtures
(67 cases) remain unpublishable.

| Mode | Trigger | Native coverage |
| --- | --- | --- |
| Fast | Push, pull request, or manual fast | 10 representative cases; automatic changes may add affected cases |
| Targeted | Manual targeted with comma-separated groups | Fast baseline plus every case in the requested groups |
| Full | Manual full, or automatic structural/unknown change fallback | All 270 current cases, clean uncached compilation |

In GitHub Actions, select **Native ESP-IDF CI → Run workflow** and choose
`fast`, `targeted` or `full`. For targeted, enter groups such as
`management,tools`. Leave groups blank for fast or full. The available
groups are foundation, storage, connectivity, power, presentation,
tools, peripherals and management. Automation and OTA can be added as
their native cases are introduced. An unknown/empty targeted group
fails rather than silently selecting a weaker matrix.

The 10 fixed fast cases cover both processors:
minimal f4r0, PSRAM-enabled power reference, complete headless reference,
complete UI/display reference (synthetic fixture), and native-network
HTTPS management reference (S3 Wi-Fi and P4 Ethernet). Tests confirm
both targets, current budgets, all fixture policies and every original
build request.

Automatic fast runs compare the exact push previous SHA or PR base SHA
against the actual checked-out commit, recognizing both sides of a rename.
Changed optional providers select their smallest and, when not already
covered, a coexistence case per applicable target. The `expect` list is
the resolved dependency set, so shared/transitive components count.
Keyboard changes also exercise both landscape fixtures and the P4
portrait fixture, even if the largest composition changes.
Changed board/fixture files select matching configurations; added or
edited catalog rows and changed size limits or measured fences are also selected on automatic runs. Shared storage
and Ethernet implementation helpers map to all relevant providers.
Changes to the shared main/core are exercised by the representative
baseline and relevant provider changes; major core changes require an
explicit full run. Root build logic, SDK-wide configuration, unknown
production files or an unavailable commit comparison fall back to full
rather than guessing. Large multi-module changes can consequently
produce more than 10 native jobs. Documentation-only changes still
run the fast baseline.

Compiler cache is optional and restricted to the representative cases
on non-full runs. Cache identity is scoped to SDK, target, variant and
case, with a 96 MiB maximum per case; GitHub may evict old entries.
No build directory, generated config, ELF, binary, or budget report is
cached. Full runs compile without ccache. PRs may restore but do not
save cache entries; cache service errors do not waive the native gates.
Superseded automatic runs on the same ref/event may cancel. Manual
targeted/full runs remain independent and are not cancelled by pushes.
No scheduled full build is enabled.

## Extend the native coverage

Append new entries to `profiles/ci-build-cases.json` and add matching
entries to the separate `profiles/stage-0-budgets.json`. The native size verifier derives its accepted case names from those independent budget keys, so no extra CLI list needs updating. Keep the
historical 203-row order/identity unless an intentional reviewed
correction is required. The host planner re-resolves every case,
verifies board, memory, expected modules and budget identity, rejects
duplicate or missing cases, and requires all declared optional modules
to have native coverage. Synthetic fixtures must identify a real
fixture JSON and never publish firmware. New cases use the existing
shared native gate script (`tools/ci_build.sh`), including the actual
SDK checks, ELF isolation, artifact hashes, partition/flash verification
and measured memory limits. Select a suitable group; add a fast case
only when consciously changing the baseline budget of CI time.
The planner now splits the selected catalog into two consecutive shards of
at most 256 rows, with a shared reusable native-build workflow. Fast and
targeted selections below the limit use only the first shard; a complete
270-case run uses 256 + 14 builds. The host validation job runs once.
The planner rejects catalogs above 512 rather than dropping coverage.

Each Guition CI job also runs `python -m tools.verify_guition --case "$CASE"`.
The [Stage 12 offline procedure](stage-12.md#offline-release-checks) runs
the same checks across the four named builds from a local IDF environment.

Local inspection (does not compile firmware):

```sh
python -m tools.ci_matrix --mode fast
python -m tools.ci_matrix --mode targeted --groups management,tools
python -m tools.ci_matrix --mode full
python -m unittest discover -s tests -p test_ci_matrix.py -v
```

The workflow summary records the effective mode and exact selected
cases. A passing fast run verifies only that subset, not full native
regression. Run full mode at stage closure, for major shared changes
and before releases; record the full run's commit and measured results.
Physical hardware qualification remains separate.
