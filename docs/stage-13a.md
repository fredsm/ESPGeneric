# 13A — ESPGeneric resource audit

2026-12-31 · `main` · firmware baseline `f274088` · ESP-IDF v5.5.2 · offline

The [Phase 13 plan](stage-13.md) separates installed hardware, enabled firmware and runtime grants. This inventory describes the existing implementation. Recommendations below are inputs to 13B. No runtime budgets have been added.

## Findings that affect the design

1. **The owner namespace is full.** [app_main.c](../main/app_main.c) assigns 24 labels from platform through OTA, including a separate background tool owner. Lifecycle, hardware claims, power and connectivity agree on 24. Optional builds use subsets, but adding another global label would exceed the shared limit. Associate a grant with an existing owner and a separate category, member and operation identity. Include a generation to reject stale releases. Check mask widths, record sizes and serialization before any expansion.
2. **A board selection currently describes enabled memory.** The S3 N16R8 defaults to no PSRAM. Guition combines revision selection with PSRAM on/off. Separating these changes fingerprints used for build isolation and OTA. Preserve known configurations and test migration with their old identities.
3. **A heap snapshot alone cannot authorize a grant.** A display needs a contiguous DMA-capable block. SDK buffers, tasks and other users can change availability between inspection and allocation. Track logical commitments separately from successful allocations and roll back failures. Avoid subtracting an existing allocation from free bytes again.
4. **Most limits cannot be made adjustable by changing one macro.** Fixed arrays often sit inside boot-owned contexts. Wire formats, partition addresses and driver constraints also bind several sizes. Smaller runtime limits alone do not shrink static RAM. Prioritize optional workspaces and request sizes with a measurable payoff.
5. **Configured features do not imply active work.** A 64-tool catalog has one foreground slot and at most one distinct background slot. Charge active operations under the category. Count each physical allocation once even when both parent and child display the usage.

## Board inventory and migration boundaries

The [registry](../tools/board_profiles.py) resolves a memory variant before composing modules. The selected board fingerprint feeds [composition](../tools/build_selection.py), the [build path](../tools/build.py) and [OTA identity](../tools/ota_profile.py). The [firmware catalog](../profiles/firmware-configurations.json) has eight entries, four generic minimal/diagnostic and four Guition. It has no category or member budgets.

Flash/PSRAM pairs below are configured MiB. The first pair in each row is the default. Pin counts are board declaration counts, not simultaneous claims.

| Board or template | Flash/PSRAM choices | Routing and migration decision |
| --- | --- | --- |
| [Generic S3](../boards/generic/esp32s3/board.json) | 4/0, 8/0, 4/2 quad, 8/8 octal, 16/8 octal | Schema 1, no assignable pins. Keep as synthetic capacity coverage. |
| [Generic P4](../boards/generic/esp32p4/board.json) | 4/0, 16/0, 16/16 hex, 16/32 hex | Schema 1, no assignable pins. Preserve the no-native-radio assumption. |
| [S3 DevKitC N16R8](../boards/espressif/esp32-s3-devkitc-1-v1-1-n16r8/board.json) | 16/0, 16/8 octal | Schema 2, verified routing, 9 assignable and 36 reserved. Preserve disabled PSRAM as a firmware choice. Verify installed capacity against the exact module before migration. |
| [P4 Function EV v1.5.2](../boards/espressif/esp32-p4-function-ev-board-v1-5-2/board.json) | 16/0 | Schema 2, verified routing, 19 assignable and 36 reserved. Ethernet and companion bindings are distinct. A zero setting alone does not establish physical absence. |
| [Guition JC4880P443C-I-W-Y](../boards/guition/guition-jc4880p443c-i-w-y/board.json) | 16/0 rev0–1, 16/0 rev3, 16/32 hex rev3 | Schema 2, 55 reserved, zero assignable. Observed v3.2 and 16 MiB flash. Retain provisional revision coverage separately. Keep PSRAM detection and peripheral activation pending. |

The S3 registry permits native radio and excludes GPIO numbers 22–25. P4 has no native radio in the registry. Never infer usable pins from the target range. Preserve input-only checks, controller masks, reserved pins and routing approval. Keep the portrait fixture out of the physical registry.

[Board initialization](../components/eg_board/eg_board.c) checks platform compatibility. Startup checks for a nonempty PSRAM heap when configured. [Memory snapshots](../components/eg_memory/eg_memory.c) report registered, free, minimum-free and largest-free bytes separately for internal and external byte-addressable heaps. [A/B OTA](../components/eg_ota/eg_ota.c) also checks SDK flash size. None of these observations alone proves an exact installed SKU. Preserve separate declared, enabled, detected and usable fields in 13J.

## Resource inventory

The units below are bytes unless marked otherwise. Unless a target or binding is specified, the constraint follows the selected module on either chip. A lifetime describes how long the storage or claim is held, even when idle.

### Ownership, scheduling and service state

| Owner and source | Present allocation or limit | Lifetime and constraint | Candidate adaptation |
| --- | --- | --- | --- |
| [Resources](../components/eg_resources/include/eg_resources.h) and [driver](../components/eg_driver/eg_driver.c) | 32 claims, 24 owners, 13 kinds. GPIO mask 64 bits, controller masks 16 bits each. Common driver batch up to 4 keys. | Boot registry, claims from acquisition through confirmed stop. Atomic batches, same-owner reclaims idempotent. | Keep discrete claims. Preflight peak concurrent keys. Preserve claims on uncertain teardown. |
| [Lifecycle](../components/eg_lifecycle/include/eg_lifecycle.h) and [events](../components/eg_events/include/eg_events.h) | 24 labels, 8 queued events, 4 subscribers. | Boot-owned static tables. Owner dispatches bounded batches. | Measure high-water and drops before adjusting batch size. Maintain callback reentry rules. |
| [Tools](../components/eg_tools/include/eg_tools.h), [add-ons](../components/eg_addons/include/eg_addons.h), [peripherals](../components/eg_peripherals/include/eg_peripherals.h) | 64 tool IDs in catalog capacity, 2 arguments, 48 text bytes, 32 add-ons and 32 peripherals. | Catalog and slots are composition state. Per-run hardware and working resources must retire with the run. | Keep descriptor bounds and token semantics. Assign active usage to the correct member. |
| [Automation](../components/eg_automation/include/eg_automation.h) and [store](../components/eg_automation_store/eg_automation_store.c) | 8 rule slots. Save/load wire workspace up to 932 = 12 + 8 × 115. Default timeout 30 s, maximum 600 s. | Resident rules, per-call stack workspace, background tool shared across runs. | Budget execution time and work per step. Version persisted records before any capacity change. |
| [Management](../components/eg_management/include/eg_management.h) | 32 operations, one outstanding request, shared 64-byte request/result payload. | Boot context, transient handler output. Terminal result retained until replacement. | Preserve response privacy and single-owner serialization. Apply backpressure rather than adding unbounded queues. |
| [Power](../components/eg_power/eg_power.c) and [sleep](../components/eg_power/eg_power_sleep.c) | Two shared SDK locks, performance and no-sleep owner masks. DFS floor S3 80 MHz, P4 40 MHz. Idle threshold and maximum automatic sleep both 5 s. | Boot locks, temporary holds. Explicit sleep compiled out with PSRAM. Peers and deadlines can veto sleep. | Reuse existing dynamic decisions. Do not revoke active holds to satisfy a budget. |
| [Owner loop](../main/app_main.c) and [trial timer](../components/eg_firmware_update/eg_firmware_trial.c) | Cooperative timers, event dispatch, task notifications and one-tick waits on active paths. Firmware trial uses an SDK timer. | Main task drives enabled services. Synchronous downloads can delay peers. | Bound batches and instrument deadline misses before changing concurrency. Preserve watchdog, trial and cancellation behavior. |

### Display, input, buses and shared controllers

| Owner and source | Present allocation or limit | Lifetime and constraint | Candidate adaptation |
| --- | --- | --- | --- |
| [Scanout](../components/eg_scanout/eg_scanout.c), S3 RGB and P4 DSI | One RGB565 frame, width × height × 2, board limit and 4 MiB cap. 480 × 800 needs 768,000 bytes. | SDK frame while active. Largest eligible block must fit the full frame, total eligible free must also cover 256 KiB reserve. DMA-capable PSRAM overlaps the external pool. | Treat required frame as indivisible. Keep pixel clock, stride, cache synchronization and DMA checks. Vary redraw work. |
| [SPI LCD](../components/eg_lcd_spi/eg_lcd_spi.c) and [OLED](../components/eg_oled/eg_oled.c) | 1,024 internal DMA tile, SPI queue 1. SSD1306 shadow 128 × 64 / 8 = 1,024 plus 129-byte transfer packet. | Tile or shadow acquired at activation, released on stop. Packet on call stack. | Couple tile length to bus transfer and alignment. Preserve exact shadow geometry. |
| [UI rendering](../components/eg_ui_render/include/eg_ui_render.h), [UI](../components/eg_ui/include/eg_ui.h), [input](../components/eg_input/include/eg_input.h) | 512 scratch, packet limit 16, history and grid limits 6 each, 8 input events. | Owner stack during rendering, resident UI/input state. Keyboard shares renderer. | Adjust packets per step and polling cadence. Preserve keyboard bounds, focus and event ordering. |
| [Console](../components/eg_console/eg_console_transport.c), UART, I²C, SPI, one-wire | Console UART RX 256 or USB RX/TX 256 each. Peripheral UART RX 256, transfer 128. I²C transfer 256, SPI 64, one-wire 16. | Installed driver rings, caller buffers per transaction. Controller, direction and pin constraints. | Tune chunking where device protocols permit. Keep driver limits, timing and console transport separate. |
| [SD and Hosted](../components/eg_resources/include/eg_sdmmc_slots.h) | P4 shared controller, slot 0 memory and slot 1 SDIO. Static recursive mutex in paired build. SDSPI transfer maximum 1,024. | Per-slot claims, transaction serialization, pending transitions and uncertain teardown. | Budget bus time and chunk sizes. Preserve slot identity, supply ownership and synchronized cleanup. |
| ADC, battery, PWM, touch and sensor providers | Discrete controller, pin and power claims. [GNSS](../components/eg_gnss/include/eg_gnss.h) line 96, permitted poll gap 250 ms, age 2 s. | Provider activation or operation, samples have validity windows. | Schedule samples within declared freshness and protocol constraints. Never borrow a live pin. |

### Connectivity, storage and updates

| Owner and source | Present allocation or limit | Lifetime and constraint | Candidate adaptation |
| --- | --- | --- | --- |
| [Connectivity](../components/eg_connectivity/include/eg_connectivity.h) and [network](../components/eg_network/include/eg_network.h) | 4 connection providers, 24 owner labels, 3 network slots. | Static manager state, generation-bound routes and per-owner leases. | Gate new sessions on resources. Preserve link ownership on failure and reject stale work. |
| [Wi-Fi](../sdkconfig.wifi-native.defaults), [BLE](../sdkconfig.ble-native.defaults), [Ethernet](../sdkconfig.ethernet-native.defaults) | S3 defaults include 4 static RX, 12 dynamic RX and 12 dynamic TX Wi-Fi buffers. BLE allows 1 connection, 4 blocks per configured MSYS pool. P4 native Ethernet uses 12 RX + 6 TX buffers of 512 each, 9,216 payload bytes. SPI Ethernet transfer 1,600, queue 4. | SDK-owned while enabled or active. Actual SDK heap cost includes descriptors and worker stacks. P4 Hosted uses a different transport. | Track startup costs per provider. Cap active demand within build-time driver limits. Do not assume configured counts equal live allocations. |
| [BLE worker](../components/eg_ble_native/eg_ble_native.c) and Wi-Fi scans | One pinned NimBLE host task, SDK stack constant and core, priority `configMAX_PRIORITIES - 4`. BLE mailbox 4, advertisement payload 31, scan limits 16 for BLE and Wi-Fi. | Worker from start through confirmed exit. Callback mailbox and bounded caller results. | Limit scan cadence and results. Count drops. Do not resize buffers from callbacks. |
| [HTTP](../components/eg_management_http/eg_http_native.c), [HTTPS](../components/eg_management_https/eg_https_native.c) and [panel](../components/eg_web_panel/eg_panel_console.c) | One open client, backlog 1, send/receive waits 2 s, HTTPS task stack 10,240, binary semaphore, 2 s owner handoff. API request/response 68/73 including headers. Panel identity up to 4,096 each for cert and key plus context. | SDK server task and dynamic TLS buffers during service. Identity may reside before start. One pending exchange. | Admit session and credential costs separately. Preserve zeroization, authentication and handoff guarantees. |
| [Storage](../components/eg_storage/include/eg_storage.h) and [FAT](../components/eg_storage_fat/eg_storage_fat.c) | 2 volumes, 4 handles, 4,096 I/O cap, path/name 255. FAT lock count 4, sector 512, heap long names, no per-file cache. Path workspace 259, two on rename. | Manager state at boot. Mounted FAT object and SD card descriptor. Per-open file or directory objects until successful close. | Throttle requests and open handles within SDK limits. Reserve free space and preserve failed-close state. |
| [Configuration](../components/eg_config/include/eg_config.h) and [persistence](../components/eg_storage/eg_persist.c) | Dedicated NVS, core and presentation records 8 each, tool preferences 12, auth record 40, firmware URL up to 220. File persistence payload up to 4,096. | Serialized records persist across boots. Encoded size excludes NVS overhead. | Keep formats stable. Account for metadata, wear and transactional writes separately. |
| [OTA download](../components/eg_ota_https/eg_ota_https.c) and [stream](../components/eg_ota_stream/eg_ota_stream.c) | 148 manifest, 1,024 stream chunk, 4,096 writer maximum and 16-byte alignment. HTTP client RX/TX 1,024/512, I/O 3 s and total 120 s. | Caller scratch and SDK allocations during synchronous transfer. A staged update can retain its power hold. | Bound chunks and work intervals without altering signed length, digest coverage or cancellation. |
| [Firmware update](../components/eg_firmware_update/eg_firmware_update.c), [activation](../components/eg_ota_activation/eg_ota_activation.c), [recovery](../recovery/main/recovery_policy.h) | SD and HTTPS tool paths allocate 1,024 each on demand. Activation uses 1,024 stack bytes in the tool, 256 in management. Recovery chunk 1,024. | Transfer-specific, activation-specific and recovery-image-specific costs. Firmware update builds select 8,192 main stack. | Keep the two activation paths distinct. Measure latency before shrinking larger chunks. Do not charge the separate recovery executable to the running application. |

### Direct allocations and indirect costs

A source scan of 143 project C files under `components`, `optional_components`, `main` and `recovery` found ten direct heap acquisition sites in seven files. Counts are source locations, not concurrent objects or complete heap coverage.

| Source | Calls and sizing | Retirement boundary |
| --- | --- | --- |
| [eg_firmware_update.c](../components/eg_firmware_update/eg_firmware_update.c) | Two malloc sites, one chunk per selected transfer path | Free on operation return |
| [eg_lcd_spi.c](../components/eg_lcd_spi/eg_lcd_spi.c) | One capability-constrained tile allocation | Driver cleanup |
| [eg_oled.c](../components/eg_oled/eg_oled.c) | One zeroed shadow | Driver cleanup |
| [eg_storage_fat.c](../components/eg_storage_fat/eg_storage_fat.c) | Three calloc sites for FATFS, file wrapper and directory object | Failed open, successful close or unmount as applicable |
| [eg_storage_sdmmc.c](../components/eg_storage_sdmmc/eg_storage_sdmmc.c) and [eg_storage_sdspi.c](../components/eg_storage_sdspi/eg_storage_sdspi.c) | One card descriptor per driver path | Media teardown |
| [eg_panel_console.c](../components/eg_web_panel/eg_panel_console.c) | One context plus two variable-length identity fields | Identity cleanup after listener use |

The scan covered malloc, calloc, realloc, heap_caps allocation calls, pvPortMalloc, aligned_alloc and strdup. Also found one explicit task creation, one SDK timer creation, one binary semaphore creation and one static recursive mutex creation. No direct FreeRTOS queue creation appeared in these C files. SDK and component-internal work remains outside these counts. Examples include UART rings, network driver tasks, FAT long filenames, HTTP/TLS, LCD drivers and SDK locks. A general heap wrapper alone would miss these costs. The Guition services build enables ordinary malloc use of PSRAM with a 16,384 internal preference threshold and 32,768 internal reserve setting. Verify placement instead of inferring the pool from malloc.

### Flash layouts

The six current root CSVs all use 24 KiB NVS, 4 KiB PHY and 12 KiB application config. OTA layouts also use 8 KiB OTA data. Addresses below are hexadecimal byte offsets. End is the first byte after the final partition. An address gap or trailing flash is not automatically writable storage.

| CSV | Executable regions | Data and end |
| --- | --- | --- |
| [Factory](../partitions.csv) | 1 MiB at 0x10000 | Config at 0x110000, end 0x113000 |
| [Factory + FAT](../partitions.storage-flash.csv) | Same factory | 1 MiB FAT at 0x113000, end 0x213000 |
| [A/B](../partitions.ota.csv) | 1 MiB each at 0x10000 and 0x220000 | OTA data at 0x213000, end 0x320000 |
| [A/B + FAT](../partitions.ota-storage-flash.csv) | Same A/B slots | 1 MiB FAT at 0x113000, same OTA data and end |
| [Single + recovery](../partitions.ota-single.csv) | 512 KiB recovery at 0x10000, 3 MiB application at 0x90000 | Config 0x390000, OTA data 0x393000, end 0x395000 |
| [Single + network recovery](../partitions.ota-single-net.csv) | 2 MiB recovery at 0x10000, 3 MiB application at 0x210000 | Config 0x510000, OTA data 0x513000, end 0x515000. Requires at least 8 MiB. |

The current factory and A/B images still have 1 MiB slots on a 16 MiB board. For 13M, change the layout planner, boot and recovery assumptions, [host constants](../tools/ota_profile.py), [partition checks](../tools/verify_composition.py), flash argument checks and firmware compatibility metadata together. Preserve OTA identity across equivalent selections only when explicitly justified. An incompatible partition migration requires a separate deployment plan.

## Measurements and repeatability

### Controlled native comparison

Both targets use their generic board, 4 MiB flash, PSRAM disabled, factory layout and the size-optimized compiler setting. Minimal uses the named board-specific profile with no optional modules. The integrated case is the existing generic-configurable `stage6-headless-complete` with add-on manager, connectivity, power, reference tools, serial console, storage, tool console and tool runtime. No physical storage or radio provider is selected. Differences include the SDK configuration each composition brings in. This is a comparison of whole builds.

| Target | Case | Binary | Image | DIRAM | DIRAM .data | DIRAM .bss | DIRAM margin to CI limit |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| S3 | minimal | 169264 | 169155 | 48935 | 10280 | 2632 | 1992 |
| S3 | stage6-headless-complete | 212400 | 212279 | 55095 | 10520 | 3264 | 8360 |
| P4 | minimal | 177280 | 176970 | 66624 | 7300 | 6316 | 1992 |
| P4 | stage6-headless-complete | 229536 | 229198 | 74414 | 7724 | 7016 | 10260 |

All four passed artifact digests, flash map, size budgets and linked composition checks. S3 bootloaders were 21,056 bytes, P4 bootloaders 23,088. S3 reports an additional 16,384 bytes of IRAM separately. Keep the target's own memory classification when comparing future builds.

The integrated case adds **6,160 DIRAM bytes on S3** and **7,790 on P4**. Within that growth, .data plus .bss account for 872 and 1,124 bytes respectively. Both minimal profiles have only **1,992 bytes** of remaining DIRAM growth under [existing CI limits](../profiles/stage-0-budgets.json). This is a regression margin, not an allocation pool. Prefer compiling optional accounting out of minimal firmware.

For comparison with PSRAM and real service code, the [Phase 12 Guition results](stage-12.md#offline-release-checks) include rev3 console with PSRAM off and on (71,198 and 80,204 DIRAM) and services with PSRAM on (93,742 DIRAM). These were prior measurements on the same firmware revision. No inference about physical free PSRAM or provider load follows from the generic headless builds.

### What counts against a budget

- **Linked DIRAM** comes from the IDF size report. It includes linked code and data assigned to that memory class. It is not a heap watermark. Image is the IDF image size. Binary is the padded application file. All three sizes are in bytes.
- **Resident objects** below are ELF symbol sizes. They already contribute to linked totals. A module being inactive does not return its static context to the heap.
- **Stack frames** below are individual compiler estimates. They overlap the task's reserved stack. Do not sum unrelated functions or use these numbers as a safe task stack size.
- **Dynamic costs** depend on the actual workload, SDK and memory capabilities. No heap high-water measurements or timing results are inferred from a link map.

### Fixed constraints that differ across targets

- The [platform](../components/eg_platform/eg_platform.c) selects Xtensa for S3 and RISC-V for P4. It derives capabilities from SoC flags. The generic comparison builds select 160 MHz on S3 and 360 MHz on P4, both with two cores, 100 Hz ticks and 3,584-byte main stacks. The Guition services rev3 build selects 400 MHz. Use the resolved SDK settings for each target and silicon family.
- The minimal SDK configurations set main affinity to core 0, ESP timer task stack 3,584, idle task stack 1,536, FreeRTOS timer task depth 2,048, system event task stack 2,304 and SDK event queue depth 32. These configuration values do not prove that every task or queue starts. Keep the application event ring of eight distinct from the SDK queue.
- [RGB](../components/eg_lcd_rgb/eg_lcd_rgb.c) needs one LCD key, 16 data pins and up to five signal pins. A 22-key claim leaves only ten of the 32 registry entries for all other owners. [DSI](../components/eg_lcd_dsi/eg_lcd_dsi.c) uses two keys plus an optional PHY LDO. Equal frame sizes do not imply equal claim pressure.

### Selected resident and stack costs

Both generic minimal ELFs contain the same five named objects. Config 12, capabilities 16, events 120, resources 136 and lifecycle 160 total **444 bytes**. Minimal `app_main` frames are 80 bytes on S3 and 96 on P4.

Both headless ELFs also contain tools 72, power 88, storage 96 and connectivity 136. The sampled `app_main` and `console_command` frames are 128 and 176 bytes respectively on both targets. These named objects and frames are samples, not exhaustive allocation totals.

The existing Guition services rev3 ELF adds examples outside the generic comparison. Its automation object is 1,360 bytes, OTA 212, network 156, connectivity 136, management 108, power 88, tools 72 and management server 60. The largest sampled frames are 1,296 for automation load and 1,248 for save. The two paths each have a 932-byte wire buffer. Other samples include 320 for `app_main` and 304 each for the OTA command and HTTPS download. Prioritize measuring nested automation persistence paths with SDK calls before changing stack allocations. The Guition result is a separate configuration, not an S3 cost estimate.

### How to reproduce

Use ESP-IDF v5.5.2 with local dependencies and the component manager disabled. Run the following for both `s3` and `p4` in an activated PowerShell session. These commands only compile and verify local products.

```powershell
$env:IDF_COMPONENT_MANAGER = '0'
$env:PYTHONIOENCODING = 'utf-8'
foreach ($chip in 's3', 'p4') {
    foreach ($case in 'minimal', 'stage6-headless-complete') {
        $row = (Get-Content profiles/ci-build-cases.json -Raw | ConvertFrom-Json).cases |
            Where-Object { $_.target -eq "esp32$chip" -and $_.case -eq $case }
        $selection = @('--configuration', "$chip-minimal")
        if ($case -ne 'minimal') {
            $selection = @('--board', "generic-esp32$chip", '--memory', $row.variant,
                           '--mode', $row.mode, '--preset', $row.preset, '--feature', $row.features)
        }
        $out = python tools/build.py @selection --print-build-dir
        if ($LASTEXITCODE) { throw 'Profile resolution failed' }
        python tools/build.py @selection
        if ($LASTEXITCODE) { throw 'Build failed' }
        python -m esp_idf_size --ng --no-color "$out/espgeneric.map" 2>&1 |
            Set-Content -Encoding utf8 "$out/size.txt"
        if ($LASTEXITCODE) { throw 'Size report failed' }
        python -m tools.verify_stage0 $out "--case=$case"
        if ($LASTEXITCODE) { throw 'Artifact or budget check failed' }
        python -m tools.verify_composition $out "--expect=$($row.expect)" "--mode=$($row.mode)"
        if ($LASTEXITCODE) { throw 'Composition check failed' }
    }
}
```

Use the target compiler's matching `nm -S --size-sort --radix=d` on each ELF for named objects. For stack samples, replay the source entry from `compile_commands.json` with the same compiler flags, `-fstack-usage` and a separate temporary object path. Read the function name, size and classification from the resulting `.su` files. Keep the originals intact.

## Handoff to 13B

1. Define identity and lifetime for a grant independently of the fixed hardware owner labels. Include stale tokens, retries and uncertain teardown in the tests.
2. Separate capacity in bytes, counts, deadlines and exclusive claims. Distinguish protected minima, target, hard maximum, currently committed resources and actual use. Reject requests that cannot meet technical minima.
3. Start with a reversible case such as transfer workspace. Test competition, second-grant failure and cleanup. Treat live DMA buffers, existing wire formats, sleep guards and partition boundaries as constraints.
4. Retain the four build rows as regression inputs. Later device qualification must measure heap minima, largest blocks, stack high-water marks, actual SDK allocation peaks, latency and power. The deferred USB, display and C6 work remains open.
