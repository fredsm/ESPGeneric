# Phase 16 offline results

Local work on main from `c41003c`. See the [plan](stage-16.md) and [desktop walkthrough](../simulator/README.md#phase-16-walkthrough). The implementation covers the interactive paths below. Remaining qualification is listed separately.

## Composition and reuse

Select ui-managers together with storage. Add storage-flash for the internal FAT data partition or a board-supported storage-sdspi or storage-sdmmc driver. A registry without a provider shows Unavailable. Manager-only builds retain the previous catalog. Diagnostics is tool 9 in bundle 0. File Manager is independent tool 10. Both are local screens. Existing Uptime, Free Heap, Wait and peripheral IDs remain stable. A console or automation call cannot launch a local view.

The [Callisto notice](../simulator/CALLISTO-LICENSE.txt) accompanies the desktop distribution. Adaptations from revision `38e51cb` use C and the existing UI owner.

| Stages | Source and adaptation | Evidence |
| --- | --- | --- |
| 16A–16C | Callisto screen entry and SD test scenarios. Two synthetic disks implement eg_fs operations in [volumes.inc](../simulator/volumes.inc). | Shared shell, manager controls and isolated FAT-like fixtures. |
| 16D–16I | Callisto diagnostics_manager, diagnostics_screen and memory_details_data region arithmetic in [inspector_views.inc](../components/eg_shell/inspector_views.inc). | Paused and manual samples, baseline deltas, six internal RAM samples, disjoint regions, capacity faults and pressure replay. |
| 16J–16L | task_manager, diagnostic_log and crash_history concepts in the [firmware adapter](../main/inspector_adapter.inc). | UI stack minimum, foreground and background tools, event ring, boot count and four reset codes. Report contents are restricted to reset, two free-byte counts and event drops. |
| 16M–16O | sd_manager volume state and generation checks in [file_jobs.inc](../components/eg_shell/file_jobs.inc). | User directory only. Canonical components, reserve-aware FAT space query and stale selection guards. The optional observer leaves the original 96-byte registry assertion intact. |
| 16P–16R | sd_manager_screen paging and confirmations in [inspector_actions.inc](../components/eg_shell/inspector_actions.inc). | Four entries per page, one under pressure. Page-local sorting, file or directory filtering, text and hex reads, new file, mkdir, rename and confirmed nonrecursive removal. |
| 16S–16U | Single pending job and owner polling adapted from sd_manager. Added staged writes and a second byte comparison pass. | [Contact tests](../simulator/inspector_test.inc) cover cancellation, pressure, write failure, cleanup failure, interrupted staging, removal, full media, collision, verified copy and move, nonempty directory refusal, six layout round trips and invalid layout rejection. |
| 16V–16X | [Replay](../simulator/inspector.txt) and [test runner](../simulator/check.py) extend the existing review package. | Five packet displays and four LVGL comparisons passed. Each includes 10,000 navigation actions and 10,000 manager actions plus a separate inspector replay. |

## Local verification

- All 263 unique host tests passed across an interrupted run and its continuation, checked against unittest discovery. The SDL-free release build passed all five display profiles. The desktop build passed all nine profiles. The verified screenshot archive is `build/ESPGeneric-Phase16-review.zip`.
- ESP-IDF v5.5.2 presentation fixtures built with ui-managers, tool-console and storage-flash. S3 RGB with 8 MiB PSRAM produced 398,832 application bytes. P4 DSI with 16 MiB produced 445,776 bytes. Verified all nine artifact sizes and SHA-256 hashes per target. These local fixture builds are separate from the full native CI matrix.

- Windows archive `build/ESPGeneric-Phase16.zip`. All nine extracted launcher configurations passed SDL dummy display smoke checks. Four complete inspector replays per simulated capacity passed at 240×320 with 0, 8, 16 and 32 MiB. All 126 new captures are under `build/16-results`. Desktop inspector state measures 4,128 bytes, shell state 1,240 bytes and renderer scratch 512 bytes. These are host sizes.
- Each inspector replay moves the 8 KiB binary file 32 times in alternating directions, verifies every byte and checks handles after each move. Synthetic connection events and Wi-Fi control changes overlap the job. Same-volume folder copies run on both volumes. This tests owner-loop interleaving. It does not model SDMMC arbitration timing or C6 radio throughput.
- Simulated storage is volatile. The fixed desktop fixture contains up to 32 entries per disk and 8 KiB per file. Firmware file lengths use 64-bit counters. Previews replace non-ASCII and control bytes with dots. The hex view exposes original bytes.

## Open qualification

- Mount, listing, metadata, previews and small report or layout exports run synchronously on the storage owner. Only multi-chunk copy and verification yield between iterations. A deep scan may delay input. The fixed workspace caps each transfer chunk at 512 bytes. Existing FAT quotas and optional workload targets apply. Full per-tool grant accounting and adaptive workspace allocation remain open.
- Diagnostics reports available tool slots and event counts. Detailed scheduler timing, per-task CPU history, full service health and per-owner breakdowns remain open. Boot history records reset reasons at normal UI startup. Flash persistence and reset recovery still need qualification. Desktop reset history is synthetic.
- A transfer checks observed mounts and filesystem mutations. Unobserved physical hot swaps and external writers require hardware validation. Failed publication can leave a staging file. The browser can explicitly remove a partial copy. Avoid overwriting existing exports. Simulated interrupted staging closes handles before reopening the view and cannot establish crash durability.
- Outstanding offline coverage includes concurrent C6 traffic, sustained transfer throughput and stack measurements, same-volume rename moves, SD driver compositions and the full native CI matrix. No device interaction or firmware installation. Hardware qualification remains deferred through Phase 20.
