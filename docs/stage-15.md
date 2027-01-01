# Phase 15 — Layout Manager, Settings, Tools Manager and Add-on Manager

**Plan finalized 2027-01-01. See the [offline implementation and evidence](stage-15-results.md).** Start from ESPGeneric main `0f93bf8`. [Phase 14](stage-14-results.md) passed [full CI](https://github.com/fredsm/ESPGeneric/actions/runs/53113091983) with 260 host tests, five simulator profiles and 272 native cases. Retain the packet renderer for S3 and P4. LVGL remains an optional desktop comparison.

Deliver 15A–15X in one implementation pass with internal checkpoints and one consolidated handoff. Run the [desktop simulator](../simulator/README.md) first and keep every test offline from devices. No flashing, device probes or hardware tests through Phase 20. Preserve the Guition image, C6 and factory backups. Keep the [Phase 16–20 roadmap](stage-14.md#roadmap-through-phase-20).

## What the user will see

- Swipe down for Quick Controls and tap its Settings shortcut. Swipe up for Tools. Keep a pinned **Manage** entry there with all four destinations. It stays reachable with every optional tool hidden or disabled. Use paging on small screens.
- Swipe left or right on Home through enabled screens. Keep visible Home and Back, modal priority and the Phase 14 wake, short press, long press and double press defaults. Never assign a physical key without a supported board input and firmware mapping. No button-based screen cycling.
- **Layout Manager** owns appearance, screen order, shortcuts, controls and gesture bindings. **Settings** owns device preferences and service state. **Tools Manager** owns individual execution choices. **Add-on Manager** owns bundles and package lifecycle. All four use the same UI Manager, input router, service adapters and tool identities.
- A hidden tool can still run through an authorized caller. A disabled tool cannot start through any caller. Disabling a bundle preserves its member choices. Re-enabling it restores eligible members without overriding hardware, permissions or [runtime resource grants](stage-13.md).

## Callisto reuse map

Use the local TWatchUltra Callisto checkout at `38e51cb`. Start with the portable implementations and their tests. Record the original file, revision, license, adaptation and test coverage for each port. Preserve the MIT notice and check SDK, asset and dependency licenses separately. Keep the default build independent of sibling repositories.

| Callisto source | Reuse in ESPGeneric |
|---|---|
| `src/layout_config.{h,cpp}`, `layout_runtime.cpp`, `layout_manager_screen.cpp`, `config/layout_default.txt` | Screen stacks, ordering, grid choices, draft editing, validation, named profiles, fallback and explicit transfers. Translate watch targets to stable generic IDs. |
| `src/settings_screen.cpp`, `quick_controls_screen.cpp` | Grouping, preview, supported ranges, timeouts and live status. Bind to actual services and the packet shell. |
| `src/shortcut_registry.cpp`, `shortcut_registry_entries.inc`, `tools_screen.cpp`, `tool_policy.{h,cpp}` | Registry lookup, pinned management access, protected entries, parent/member choices and conflict-checked batch changes. |
| `sdk/firmware/manager_screen.cpp`, `sdk/manager/{manager,package,repository}.cpp`, `src/addon_sdk/` | Package inventory, compatibility, permission review, authenticated metadata, active/previous versions, interrupted-write recovery and rollback. Isolate storage, trust and runtime adapters. |
| `simulator/tests/layout_config_test.cpp`, `test_layout_inventory.py`, `addon_manager_storage_test.cpp`, `addon_manifest_test.py`, `sdk/tests/addon_manager_test.cpp` | Adapt fixtures and failure cases to the current replay runner and host tests. Retain portable test vectors where compatible. |

## 15A–15F — Shared foundations and persistence

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15A | Inventory Callisto and ESPGeneric flows, catalogs, preference records and resource costs. | Map each source to reuse, adaptation or exclusion. Save baseline captures, native sizes and current boot behavior. |
| 15B | Define stable IDs for destinations, actions, tools, bundles and package members. | Reorder the catalog and load older preferences without changing the selected tool. Reject duplicates and reserved-ID collisions. |
| 15C | Add the four routes, protected Manage entry, shared controls and dialogs to the [shell](../components/eg_shell/include/eg_shell.h). | Reach each view by touch alone. Return to the originating page and focus. A modal, canceled contact or wake cannot trigger a second action. |
| 15D | Define versioned preference records and a bounded simulator store with restart simulation. | Load existing core, presentation and 12-byte tool preferences unchanged. Preserve unknown disabled-bundle bits and adaptive grid defaults. No boot-time rewrite, format or erase. |
| 15E | Implement draft, preview, Apply, Save, Cancel and scoped Restore Defaults. | Reject stale revisions and invalid edits before mutation. Test write refusal, interrupted commit, restart and preview rollback. Keep unsaved edits visible and preserve the last good state. |
| 15F | Connect capability discovery and Phase 13 category/tool limits to each manager. | Measure scratch, cache, queue and storage costs. Exercise minimum, preferred and maximum grants, denial and recovery. Exclude optional editors and package code from minimal and headless builds. |

Keep [eg_config](../components/eg_config/include/eg_config.h) as the sole owner of its NVS partition. Reuse [presentation settings](../components/eg_config/include/eg_presentation_config.h) and [tool preferences](../components/eg_config/include/eg_tool_prefs.h). Assign one authoritative store per field. Use independent saves per scope or a recoverable transaction for changes spanning records. Never report a partial save as complete. Apply is session-only where supported. Save explicitly persists. Cancel restores the pre-preview state. Confirm before discarding edits or resetting a scope.

## 15G–15I — Layout Manager

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15G | Edit enabled screens, default screen, horizontal order and swipe destinations. | Reorder Home, Favorites and System, remove a target and restart. Recover to Home with a working path to Manage. Protect modal and tool-edge gestures. |
| 15H | Edit shortcut order, favorites, visibility, grid/list, paging and Quick Controls placement. | Preview portrait, landscape and mono. Honor adaptive or valid explicit dimensions, paginate oversized layouts and retain unavailable references safely. |
| 15I | Save, duplicate, rename, select and delete named layouts. Import and export through available internal or SD storage. | Round-trip a portable profile across S3 and P4. Test malformed files, unknown targets, collisions, media removal, full storage and fallback. No automatic SD import. |

Layouts contain presentation data only. Import a documented subset of Callisto layout fields with a compatibility report. Show skipped mappings before applying. Never import permissions, credentials, executable commands, hardware declarations or resource ceilings with a layout.

## 15J–15L — Settings

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15J | Add display and power settings, including brightness preview, standby timeout and power saving. | Share values with Quick Controls and existing managers. Test timeout disabled, valid bounds, invalid inputs, dim preview recovery and wake suppression. |
| 15K | Add supported input assignments, timing, accessibility and service settings. | Verify short, long and double presses cannot overlap. Expose rotation, audio, connectivity and other controls only through capable adapters. Label simulated, read-only, pending and failed states. |
| 15L | Show board identity, effective capacity, resource usage and configuration origin. Add scoped preference reset and recovery. | Separate installed hardware, compiled features, live readiness and user preferences. Keep hardware definitions and firmware resource limits authoritative. Verify blocked storage and safe boot preserve recovery access. |

## 15M–15O — Tools Manager

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15M | Browse and filter the immutable [tool catalog](../components/eg_tools/include/eg_tools.h) by category, bundle, availability and activity. | Inspect Uptime, Free Heap and Wait. Show stable ID, requirements, arguments, budget and the actual reason a tool is unavailable. |
| 15N | Port Callisto's per-tool choices, protected entries, draft review and conflict checks. | Show configured and effective state separately. Verify a hidden tool remains callable, a disabled one cannot start, and a parent toggle preserves each child choice. |
| 15O | Integrate Run, return to an active tool, supported cancellation, pinning and history cleanup. | Exercise keyboard completion, cancellation and ownership conflicts. Preserve background work and private-history exclusions. Offer Resume only when a tool supports it. |

Combine individual and bundle admission in the existing tool runtime. Cover touch, serial, automation and management callers with the same tests. Preserve recovery and management access. Never force-stop an active or quarantined member to complete a settings change.

## 15P–15R — Add-on Manager

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15P | Add a **Built-in** inventory over [eg_addons](../components/eg_addons/include/eg_addons.h). Show membership, status and impact before enabling or disabling a compiled bundle. | Toggle Diagnostics and Utilities. Refuse a busy or quarantined member, retain unknown bits and verify restart behavior. Compiled bundles have no uninstall action. |
| 15Q | Add a separate **Packages** inventory and local package inspection using Callisto's manifest, compatibility and trust checks. | Test signed offline fixtures, unsupported formats, invalid signatures, incompatible targets, permissions, conflicts, quota limits and absent runtime support. Show why installation is blocked. |
| 15R | Implement optional local install, update, rollback and removal for supported packages through a bounded store. | Verify before activation, require an idle owner, retain the previous valid version and recover after interruption at every write boundary. Recheck permissions on update. Demonstrate a supported fixture through its registered handler and reject unsupported execution. |

Phase 15 targets local package management with a small declarative fixture rendered through an approved adapter. Keep package IDs separate from compiled IDs. Use established signature verification and test-only trust material for simulator fixtures. A missing trust root, handler or storage grant blocks activation. No new script engine, arbitrary native loading, remote marketplace or implicit auto-start. Keep repository/network integration available for later Panel work. Report unsupported Callisto package types explicitly.

## 15S–15U — Integration and recovery

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15S | Propagate owner revisions to Home, launcher, Quick Controls, Favorites, Recents and open manager drafts. | Toggle a bundle during editing, lose a service and change layouts. Refresh affected views once, preserve a valid route and surface conflicts without overwriting newer preferences. |
| 15T | Integrate pressure, power, lifecycle and recovery handling. | Deny allocations, interrupt storage, close a modal, suspend during editing and restart after failed saves. Check bounded work, released resources and no sensitive data in snapshots or logs. |
| 15U | Expose common read and validated change operations for authorized local and future Panel clients. | Compare supported serial, management and touch operations. Enforce permissions, revision checks and owner serialization. Preserve headless behavior and test console recovery with the shell selected. |

## 15V–15X — Validation and handoff

| Step | Deliverable | Acceptance check |
|---|---|---|
| 15V | Extend deterministic replay and regression coverage across 128 × 64 mono, 240 × 320, 410 × 502, 480 × 800 and 800 × 480. | Capture all four managers, restart persistence and error states. Run at least 10,000 mixed actions per profile with synthetic 0, 8 and 32 MiB PSRAM represented across the matrix. Check duplicate actions, leaks, focus, clipping and privacy. |
| 15W | Validate native S3 and P4 compositions, constrained builds, isolation and regressions. | Run host tests, profile generation, both manager fixtures, minimal/headless and recovery builds. Include synthetic zero-PSRAM S3 and 32 MiB P4 display cases where supported. Verify size, linked symbols, artifact identity and OTA layout. Document unsupported combinations. |
| 15X | Package the updated Windows simulator, walkthrough, captures, source mapping and release review. | Publish local results, resource deltas, supported package formats and open gaps. After authorized push, verify full native CI against the actual commit. Update the handover for Phase 16 Diagnostics, Memory Details and File Manager. |

Keep existing size gates. Phase 14 P4 GPIO has only 16 binary bytes and 14 image bytes free under its regression limits. Measure new opt-in manager compositions independently. Treat hardware qualification as pending after all offline checks.
