# Phase 20 | Final integration and hardware test readiness

**Finalized plan, 2027-01-01.** See the [offline results](stage-20-results.md) and [physical qualification worksheet](stage-20-hardware.md). Start from main `346c0c9` and [Phase 19 CI](https://github.com/fredsm/ESPGeneric/actions/runs/53230139368). The baseline passed 275 host tests and 284 native builds (141 S3 and 143 P4), plus validation for 285 jobs total. Recompute counts from the candidate catalog and explain every change.

Deliver one desktop-first integration pass with internal checkpoints after 20F, 20L and 20R and one consolidated review. Fix regressions at their source and repeat affected checks. Record missing capabilities and external dependencies explicitly. The deliverable is a tested offline candidate and separate readiness decisions for each physical board.

**Hardware hold.** Use synthetic data, disposable directories, virtual media and loopback services. No device discovery, serial access, resets, flashing, physical media, live radio, OTA delivery, factory backup access or C6 changes. Keep the installed Guition USB-primary image intact. No release publication. Completing this plan does not authorize physical work.

## Start with the desktop experience

Open the [simulator](../simulator/README.md) in a clean workspace. Show a compact device and a large portrait device side by side with independent settings. Demonstrate the journey below on the large device, then repeat on the compact device and explain each reduced capability.

1. Start at Home. Swipe down for Quick Controls, sideways between screens and up for Tools. Exercise Recents, Home and screen power. Change a layout, undo, save and restart.
2. Record a synthetic GPS trip, export it, copy it to virtual SD and inspect resource use. Remove the simulated card mid-copy and recover without losing the source.
3. Pair the loopback Panel, approve view and control separately, reclaim control locally and open a private tool. Verify that the browser clears. Lock, wake and reauthenticate.
4. Inject low memory and network loss during background work. Show the denial or reduced service, recovery, and the diagnostic record. Close and relaunch from the packaged copy.

| Coverage | Required evidence |
|---|---|
| Desktop | Five packet profiles from [check.py](../simulator/check.py) at 128x64/0, 240x320/0, 410x502/8, 480x800/32 and 800x480/8 MiB PSRAM. Compare LVGL on all four color profiles. Run the same five packet profiles without SDL. |
| Capacity | Hold geometry and workload fixed for additional 0/8/16/32 MiB sweeps. Vary flash independently using supported layouts. Flag synthetic combinations. Unsupported features need an explicit refusal or fallback. |
| Browser | Loopback companion and embedded page against the host-compiled native owner. Test viewer and manager at 360x800, 768x1024 and 1440x900. Exercise restricted mode without a display. |
| Native | Both chips, minimal and headless isolation, display and manager compositions, storage, GPS, private tools, Panel, networking and update cases. Compare exact selections against the full catalog. Native links alone provide no runtime proof. |

## 20A through 20F | Desktop integration

| Step | Work and acceptance |
|---|---|
| 20A | Freeze the starting commit, dependency versions, feature selections, case IDs and earlier results. Map each known gap from Phases 12-19 to a test, target, evidence type and owner. Distinguish absent hardware, disabled features and missing providers. |
| 20B | Build a repeatable desktop suite with a single entry point, isolated per-profile state, deterministic clocks, seeds and fault injection. Fail on missing replays, hung processes or unexpected device or external network access. Preserve a minimal failing replay. |
| 20C | Exercise swipe navigation, quick actions, short press for Recents, long press for Home and configured screen power. Check modal priority, touch lock, wake, canceled gestures and return paths. No button-only screen carousel or unreachable exit. |
| 20D | Compare packet and LVGL captures, input targets, orientation, clipping, contrast, long labels, keyboard and focus. Review small mono and both large orientations manually. Keep packet as firmware default. Record differences with before/after captures. |
| 20E | Inventory every visible tool, stable ID, dependency, unavailable reason and action by profile. Exercise Settings, Layout, Tools and Add-on Managers together, including conflicting edits, invalid imports, disabled tools, signature failure, restart persistence and rollback. Check Quick Controls and Recents after each change. |
| 20F | Run the desktop journey from a fresh extraction. Produce a contact sheet, interactive walkthrough and per-profile capability table. Block progression on crashes, inaccessible required actions, data loss or private screen exposure. |

## 20G through 20L | Shared services and boundaries

| Step | Work and acceptance |
|---|---|
| 20G | Compare Diagnostics and Memory Details to owner counters, including heap pools, reserves, largest block, grants, queues, denial reasons and stale measurements. Mark unavailable data clearly. Redact support exports and verify cleanup after leaving a tool. |
| 20H | Integrate File Manager, layout exchange and Panel transfers with storage owners. Test internal and virtual SD quotas, full/read-only media, collisions, stale handles, interrupted scans, digest mismatch, removal, retry and restart. Publish only verified data and preserve the original on failure. |
| 20I | Exercise GPS acquisition, invalid and stale input, offline maps, places, recording, track recovery and GPX round trips while copying files. Verify gaps, lease release and map hint expiry. Keep external receiver transport and assistance simulated. |
| 20J | Exercise lock, PIN changes, asynchronous cancellation, Vault grants, IDWallet symbols and backup restore using synthetic records. Test tamper denial, stale grants and restart. Scan browser responses, Recents, captures, logs and exports for seeded private markers. Require zero leaks. |
| 20K | Run [Panel Studio](stage-19-results.md) through both browser paths. Test provisioning boundaries, local consent, replay, idle expiry, takeover, pressure, disconnect, layout revision races and verified file cancellation. Check native role masks and request sizes through the management dispatcher. Keep simulation-only capabilities labeled. |
| 20L | Integrate automation, trusted add-on inspection and signed local update staging with mock providers and disposable partitions. Test missing trust, wrong profile, corrupt payload, interrupted stage, trial acceptance and rollback. Require local authorization where applicable and no remote activation. Record unlinked provider paths as blocked. |

## 20M through 20R | Capacity, load and recovery

| Step | Work and acceptance |
|---|---|
| 20M | Audit exact physical profiles separately from firmware enablement. Check flash, memory type, display, touch, buses, power, pins and console. Reject invalid pairings. Keep unknown or provisional resources disabled in baseline configurations. No board-specific branches in common managers. |
| 20N | Sweep category and tool minimum, preferred percentage and maximum at runtime. Compare requests with grants after reserves and parent limits. Reject below-minimum work safely. Check overflow, starvation, duplicate release and recovery across internal, DMA and external pools. No new build-time policy layer. |
| 20O | Validate flash layouts, storage quotas, transfer windows, caching, queue limits, concurrency, CPU slices and dynamic power holds. Compare enabled and disabled costs. Test incompatible partition maps and OTA identities without migration. Explain every size or resource regression. |
| 20P | Mix render/input, GPS recording, file copy, management polling and automation. Repeat SD remounts during simulated C6 traffic at least 32 times. Check arbitration, shutdown order, cancellation, bounded progress and owner accounting. Verify paired SDK linkage if dependencies are available and report stand-ins separately. |
| 20Q | Run at least 10,000 seeded input events per desktop profile, 100 pressure/recovery cycles per target and a 24-hour virtual-clock workload per target. Inject sleep, endpoint loss, storage failure and interrupted restart. Require no stuck jobs, unauthorized writes, lost committed data or outstanding grants after shutdown. |
| 20R | Compare candidate and baseline on the same host, build mode and seeds. Report sample counts, median and p95 input/render latency, queue peaks, drops, throughput, memory peaks and retained allocations. Investigate repeatable regressions before acceptance. Separate host time, virtual time, linked sizes and unavailable device measurements. |

## 20S through 20X | Regression and readiness decisions

| Step | Work and acceptance |
|---|---|
| 20S | Run complete host discovery, registry and schema checks, Phase 13 coverage, desktop and no-window replay, browser tests and negative cases. Rebuild representative S3 and P4 compositions with ESP-IDF 5.5.2. Check minimal, compact and feature-disabled maps for leaked dependencies. |
| 20T | Verify image headers, hashes, chip revision, flash mode, partition boundaries, OTA compatibility, bootloader space, symbols and existing size gates. Recheck tight P4 GPIO margins. Label every fixture nondeployable in the review. Never relax a budget to clear a failure. |
| 20U | Prepare the S3 checklist for the exact DevKitC-1 v1.1 N16R8 reference or the subsequently confirmed physical profile. Separate the minimal boot candidate from display, storage and workload fixtures. Document console, pin ownership, recovery prerequisites and unknown peripherals. |
| 20V | Prepare the Guition P4 rev3 checklist using [Phase 12](stage-12.md). Compare recorded UART and USB-primary artifacts and partition maps offline. Keep rev0-1 separate. Track normal boot visibility, PSRAM, DSI timing, touch, SD routing and C6 integration as independent gates. |
| 20W | Package the nine desktop launchers, Panel companion, dependencies and notices. Verify clean extraction, startup, shutdown, private-data exclusion and SHA-256 manifest. Include redacted screenshots, replay evidence, capability matrix, performance deltas and per-board checklists in a separate review archive. |
| 20X | Reconcile full native CI on the authorized candidate commit with every catalog tuple and validation job, including overflow jobs. Fix failures and repeat on the final revision. Record run links, exclusions, remaining blockers and per-board decisions in `docs/stage-20-results.md` and the handover. Local selection alone cannot close CI. |

## Future physical qualification checklist

Prepare this checklist offline. **Do not execute it in Phase 20.** Each row needs a named board, exact revision and configuration, artifact hash, expected observation, stop condition and recovery owner. Hardware testing and any firmware write require explicit authorization covering those actions.

| Board | First evidence needed after authorization | Stop conditions |
|---|---|---|
| S3 | Confirm actual board and memory markings, console path, power and recovery access. Establish current firmware preservation before considering a minimal image. Later verify cold starts, interactive diagnostics, memory and only confirmed peripherals in stages. | Unknown SKU, unavailable recovery, incompatible layout, unexpected security state, repeated reset, memory mismatch or missing diagnostics. |
| Guition P4 | Resolve Phase 12C first. COM8 was last visible only in download mode. Plan passive UART0 ROM observation only after connector and electrical details are confirmed. USB-primary may stop UART output after ROM. Seek normal boot evidence, interactive diagnostics and three stable cold starts before enabling more services. | No normal boot evidence, unconfirmed pins, backup or identity mismatch, reset loop or incompatible map. No automatic rollback. The UART build lacks a cold-start baseline. Keep C6 untouched. |

The Guition bring-up profile has 16 MiB flash, PSRAM disabled and reserved GPIOs. The 32 MiB HEX option remains provisional. Synthetic portrait, touch and Studio fixtures cannot establish real panel routing. The services A/B partition map differs from bring-up. Keep factory images and hashes private.

## Final review rule

Record **pass**, **fail**, **blocked** or **not applicable** with a reason and evidence for every step and target. Report desktop behavior, host owner integration, native linkage and physical evidence separately. A missing dependency cannot count as a pass. A required failure or blocked gate keeps that scope open.

Deliver a separate verdict for offline integration, S3 test preparation and P4 test preparation. A completed checklist can still recommend holding a board. Physical qualification and deployment remain pending regardless of offline success.
