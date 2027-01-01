# Phase 15 | Offline implementation review

Phase 15 on main based on 0f93bf8, 2027-01-01. See [the plan](stage-15.md) and [interactive walkthrough](../simulator/README.md#phase-15-walkthrough). The [Phase 14 CI result](https://github.com/fredsm/ESPGeneric/actions/runs/53113091983) covers the starting point. Track the Phase 15 run against its own commit. No devices, ports, backups or installed firmware were touched.

## 15A–15F | Ownership and persistence

The opt-in `ui-managers` feature selects the packet shell and adds the [manager state and operations](../components/eg_managers/include/eg_managers.h). The four destinations share the existing input router, keyboard, renderer, cooperative tool slots and immutable catalog. The existing shell remains selectable independently. No extra display buffers, background thread or permanent manager queue were added.

Callisto 38e51cb is the source reference. The [MIT notice](../simulator/CALLISTO-LICENSE.txt) ships with the preview. Reuse was primarily a port of behavior and data conventions from the C++ watch implementation into the existing C APIs. The optional comparison build uses Callisto's LVGL 9.5.0 cache. A sibling checkout is unnecessary for the packet simulator or native builds.

| Source | Adaptation |
|---|---|
| layout_config.h, layout_manager_screen.cpp, config/layout_default.txt | [Editor and pager](../components/eg_shell/manager_views.inc), saved slots, stack and grid choices, [subset importer](../simulator/import_layout.py) |
| settings_screen.cpp, quick_controls_screen.cpp | Shared live service values, preview, bounded controls and explicit persistence |
| tools_screen.cpp, shortcut_registry.cpp, tool_policy.cpp | Protected access, configured versus effective choice, duplicate checks, revision conflict and write-before-publish in [the owner](../components/eg_managers/eg_managers.c) |
| sdk/manager/manager.cpp, package.cpp, manager storage tests | Active and previous records, quiescent transitions, signed fixture validation and failure injection using a single bounded display-card handler |

Storage is split by scope. Existing core, presentation and 12-byte tool preferences retain their codecs. The [firmware adapter](../main/manager_adapter.inc) keeps NVS inside eg_config. The legacy grid supplies defaults until an explicit layout is saved. New records have a four-byte type/version header and four-byte corruption checksum. V1 targets little-endian builds and checks fixed payload sizes at compile time. Invalid records block overwrites. A damaged tool policy denies invocation while leaving the protected UI reachable. No implicit migration or boot-time erase occurs.

Only the owner task may mutate drafts. Begin captures a revision, Save checks validity and busy members then persists one scope before publishing. Apply changes the session. Cancel reverses the display preview. Runtime service changes are attempted before a display or power write and reverted on failure. The simulator uses temporary files and replacement on successful writes. Its tests interrupt a write before replacement. This cannot establish device power-loss durability.

## 15G–15L | Layout and Settings

Manage remains in the Tools header. Quick Controls links to Settings. The editor cycles the three existing screens through predefined stacks, selects a starting screen, swaps vertical destinations, reverses horizontal navigation and adjusts grid/list mode. Pin, hide and move-to-front use stable tool IDs. The first 16 explicit placements are stored. Other catalog entries retain their order. Quick Controls can rotate an available control into the first position. The physical viewport caps effective rows and columns.

Three named slots support copy, rename, load into draft and delete. The desktop SD switch gates exchange through eg-preview-8.bin. The Callisto importer accepts only known presentation data and reports unmapped entries. Running it against the original default layout produced a 94-byte draft with 43 skipped mappings. Full watch layouts and imported tool policies are outside this subset. Native removable transfer needs a bound media adapter. The simulator uses a local file.

Settings include brightness preview, timeout, power saving, large rows, supported short actions and double-press timing. Device details show heap capacity, tool and bundle counts, manager state size and store status. Physical assignments stay unbound. Service-specific controls in the simulator remain synthetic. Reset is scoped to the active draft. There is no factory erase action.

## 15M–15U | Tools, bundles, packages and recovery

Hiding a shortcut does not revoke launch permission. Individual choices and bundle membership are combined at the tool runtime's common admission hook. The tool browser cycles tools and filters by category, readiness, activity and bundle membership. Active or quarantined members prevent disabling a parent. A protected manager route stays reachable with all shortcuts hidden. The native tool console adds `manager status` and `manager tool <id> <0|1>` under the selected feature. Touch and console use the same draft validation. No new remote write endpoint was added.

Built-in Diagnostics and Utilities use the existing add-on catalog. The optional Packages adapter accepts a single display-only EGC1 family. A 32-byte payload contains the identifier, version, target mask, handler, permissions and 24-byte bounded text. Its 64-byte Ed25519 signature is verified with OpenSSL in the simulator. The two pre-signed [sample cards](../simulator/cards.h) contain a test public key and no private key. Unsupported handlers, requested permissions, incompatible target masks and bad signatures are rejected. Update retains a previous version. Rollback exchanges the two versions. Removal clears them. The firmware has no test key and reports a missing trust source until an actual provider is integrated. Callisto SDK archives, scripts, native executables and network installation are unsupported.

Manager state and transfer frames have fixed bounds. Existing tool admission, render limits and pressure monitoring remain authoritative. The adapter can reject a write based on scope and bytes. The simulator exercises quota refusal and recovery. This does not provide a new dynamically allocated Phase 13 manager pool or a per-tool grant inspector. Future Panel changes must be serialized through the owner and enforce caller authorization.

## 15V–15X | Validation


| ESP-IDF 5.5.2 build | PSRAM MiB | Binary bytes | Image bytes | Linked DIRAM bytes |
|---|---:|---:|---:|---:|
| S3 SPI synthetic | 0 | 306944 | 306827 | 59835 |
| S3 RGB manager + console | 8 | 326320 | 326199 | 66567 |
| P4 DSI manager + console | 16 | 364432 | 364078 | 93214 |
| P4 DSI synthetic | 32 | 364432 | 364078 | 93214 |

The two new [CI cases](../profiles/ci-build-cases.json) select ui-managers and tool-console together. Relative to the Phase 14 shell alone, these combinations add 32,016 binary and 5,640 DIRAM bytes on S3 and 37,776 binary and 6,828 DIRAM bytes on P4. These deltas include the serial console. The new fixture limits allow 8,192 additional binary/image bytes and 2,048 DIRAM bytes. The other 272 budget entries were checked against the base commit and remain unchanged.

The two standard fixtures passed Stage 0 flash-map, identity and budget checks. All four manager builds passed composition and nine artifact hash checks each. The zero-PSRAM test combines the synthetic SPI display with the capacitive fixture using a separate test-only I2C pin pair. RGB requires PSRAM. The P4 capacity test selects f16r32-hex on the synthetic presentation fixture. The review archive includes those inputs. Never flash a fixture build.

S3 and P4 minimal and complete headless binaries remained byte-count identical to Phase 14 at 169328 / 177280 and 212432 / 229504 bytes respectively. Maps exclude the manager initializer, manager store, shell and LVGL entry points. Profile generation resolved 136 S3 and 138 P4 cases, 15 capacity profiles and 17 named configurations. These are resolved configurations, not a hosted CI run.

The original 260 host tests and three new [manager tests](../tests/test_managers.py) passed. The [replay check](../simulator/check.py) passed five packet profiles and four optional LVGL comparisons. Each exercises 10,000 original actions and 500 additional manager cycles including pressure changes, for 10,000 additional inputs per run. All nine ended without rejected events or retained tool owners. The harness checks hidden shortcuts, busy background owners, policy refusal, stale drafts, missing quota, canceled brightness changes, profile renaming, standby/wake, interrupted writes and signed card transitions across restarts. All nine extracted Windows launchers passed SDL dummy startup with the toolchain omitted from PATH. The packaged walkthrough and a separate SDL-free build also passed.

The local review contains 190 captures, event traces and native reports. Run the [simulator commands](../simulator/README.md) to reproduce. The simulator tests use synthetic resources. No live serial recovery session, radio behavior, native package trust provider, physical SD transfer, OTA update, physical latency, endurance or power-loss test was performed. Preserve the remaining hardware hold through Phase 20. Phase 16 can use the protected routes, stable IDs and owner callbacks for Diagnostics, Memory Details and File Manager.
