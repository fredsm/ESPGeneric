# ESPGeneric | Project handover

2027-01-01 | main at 0f93bf8 | Phase 15 manager implementation and offline review ready for full native CI. See docs/stage-15-results.md. Phase 14 pushed. GitHub Actions 53113091983 passed all 260 host tests and five simulator profiles. Full native CI passed all 273 jobs (one validation job and 256 + 16 native cases). Both shell fixtures and all seven previous size failures passed without relaxing existing limits. P4 GPIO has only 16 binary and 14 image bytes of headroom. See docs/stage-14-results.md. Phase 13 pushed. Phase 13A–13X plan finalized in docs/stage-13.md. 13A offline audit complete in docs/stage-13a.md. 13B–13W complete offline. 13X local review complete. Physical release qualification remains deferred. See docs/stage-13b.md for owner mapping, scalar grants, time windows and existing exclusive claims. User postponed hardware testing and wants the USB-primary image left installed. Guition alone selects USB Serial/JTAG. The board fingerprint isolates earlier UART builds. VFS hooks require CONFIG_VFS_SUPPORT_IO.

12A complete. COM8 USB Serial/JTAG rechecked with EIM v5.5.2 venv Python and esptool 4.14.0 after temporary disconnect. ESP32-P4 v3.2, 40 MHz crystal, 16 MiB flash, security flags zero, Secure Boot and flash encryption disabled.

2026-12-31 factory backup verified outside Git in the private device backup directory. Two independent reads from address zero, each 16,777,216 bytes. Byte comparison and SHA256SUMS.txt verification passed. No flash writes or restore test. Keep both images and hashes private.

ESP-IDF firmware for ESP32-S3 and ESP32-P4. Board profiles, memory configuration and selected features determine what gets linked. Hardware managers own activation. Keep optional features lightweight and preserve existing S3 and P4 configurations.

## Last verified repository state

2026-12-31 | 12C first flash succeeded on main 8de222c. Rechecked both backups, P4 identity/security and artifact budgets. Flashed guition-p4-bringup-rev3 on COM8 at 0x2000, 0x8000 and 0x10000 with esptool. All three write hashes verified. No full erase, C6 writes or settings changes. Four USB resets reached Boot complete and console with 605164 bytes free internal heap, 604248 minimum, 540672 largest block, PSRAM off, settings error 0. No panic, watchdog or spontaneous reset observed including 45 s idle. SDK warnings on eFuse PVT auto-bias and generic Boya flash driver. The original image had a Stage 6 banner. Phase 14 shortens the common boot logs.

USB-primary rev3 rebuild under build/guition-jc4880p443c-i-w-y/f16r0-rev3/board-specific-minimal-d5e2e907d4447a7f passed nine artifact hashes, image checks, flash map and budgets (189652 image, 190000 bin, 71198 DIRAM). Reverified backups, target and security, flashed COM8 and verified all three writes. USB and software resets returned to ROM download mode (boot 0x4, SPI boot strap clear). COM8 only seen in download mode after this flash. After operator reconnected without buttons Windows showed no Espressif USB device. Boot and interactive diagnostics on the new build remain unverified.

2026-12-31 follow-up, same HEAD. Operator identified BOOT, RST and battery power. In manual BOOT mode esptool verify_flash independently matched bootloader, partition table and app. RST alone disconnected COM8 with no return or startup log. Both saved builds pass artifact checks, share a partition table and differ in sdkconfig only by console settings. No new writes. The original UART build was never cold-start qualified, so causality is unresolved.

Stage 11 closed with CI recorded at 339fdd1. Stage 12A–12C prepared a minimal Guition JC4880P443C-I-W-Y profile with 16 MiB flash, DIO, PSRAM disabled and all GPIOs reserved. It does not enable screen, touch, radio or storage peripherals.

### Windows migration check, 2026-12-31

The Windows VS Code launcher now reads the matching Espressif EIM v5.5.2 profile for this process, with the previous SDK export as fallback. The user enabled Windows long paths. Both previously failing 260-character bootloader dependency paths then passed. The original build directory layout is retained.

The generic s3-minimal and p4-minimal builds passed with ESP-IDF v5.5.2. All 18 artifact hashes matched. The P4 bootloader had 1,488 bytes free. All 222 host tests passed with MSYS2 UCRT64 bin on the test process PATH and the IDF Python interpreter. All five registry checks and the 15 build utility tests passed. All five ESPGeneric tasks appeared in the VS Code Run Task picker. No hardware was flashed. The generic minimal builds are not Guition images.

## What to check next

### Phase 15 and next steps

2027-01-01 on main 0f93bf8. Opt-in ui-managers adapts Callisto 38e51cb layout, settings, policy and signed display-card workflows. The desktop archive build/ESPGeneric-Phase15.zip and review archive are verified. Nine runs of 20,000 synthetic inputs, restart/failure checks, 190 captures, SDL-free replay and all nine extracted launchers passed. Original 260 host tests plus three new tests passed, including a final 30-test rerun. Resolved 274 cases. S3 RGB 8 MiB and P4 DSI 16 MiB manager + console fixtures passed composition, hashes and size gates. Also verified synthetic S3 SPI without PSRAM and P4 32 MiB builds. Minimal and headless isolation passed. Existing 272 gates unchanged. Native SD exchange, trusted package provider, physical recovery and resource-detail integration remain open. No device access. Next verify full hosted CI, then plan Phase 16 Diagnostics, Memory Details and File Manager. Defer hardware through Phase 20.

### Phase 14

2027-01-01 on main 0f93bf8, pushed to origin. The optional touch shell, simulator, Callisto behavior adaptations and LVGL comparison passed hosted CI. Packet and LVGL passed nine synthetic runs with 10,000 actions each. S3 and P4 shell and keyboard fixtures passed. Keep packet for firmware. LVGL added 74,392 S3 and 74,384 P4 DIRAM bytes in isolated comparison links. Minimal and headless map isolation passed on both. Host suite initially 259/260. Corrected the stale gate-count assertion and passed 27 focused checks. Resolved 272 cases. Nine extracted Windows profiles passed dummy SDL startup. See simulator/README.md and local build/ESPGeneric-Phase14.zip. Pending checks include native zero/32 MiB touch coverage and console recovery. No flashing or hardware testing through Phase 20. One consolidated return per phase.

### Phase 13 plan

13J–13L implemented offline on main f274088. See docs/stage-13j-l.md. Startup validates physical flash, PSRAM and heaps. Configured RAM pools use protected reserves, capability-specific allocations, quiescent replacement and owner-verified release. The first consumer is opted-in serial console heap history. No other service buffers migrated.

13M–13O implemented offline. Firmware settings opt into factory or A/B planning, fixed recovery compatibility checks, runtime FAT quotas, transfer and read cache limits, file, event and tool admission and cooperative CPU slices. Changed maps require separate provisioning review. No live migration.

13P–13R implementation in docs/stage-13p-r.md. Added optional scanout, raster, input, interface, HTTPS and OTA limits. Foreground and background runs share token-backed member accounting with automation. Execution grants cover tool slots. The serial console owns the demo sessions. Physical display and radio paths remain unqualified.

13S–13U implemented offline. See docs/stage-13s-u.md. Added shared heap pressure detection with hysteresis, power-aware refresh and dispatch, bounded initial paint boost, cache and tool accounting, console output and system read operation 23. Pressure is sampled at service boundaries. Internal heap and fragmentation trigger reductions. PSRAM and DMA checks remain separate.

13V–13X local release review in docs/stage-13v-x.md. The Phase 13 push to main selects full native CI (256 + 14 cases, plus matched service pairs). GitHub Actions run 53074302596 passed 260 host tests and selected all 270 cases. Final result was seven size failures across keyboard, GPIO and power. The Phase 14 shared diagnostic log reductions resolved all seven in run 53113091983. Pinned container and hosted dependencies unavailable locally. Deployment remains on hold. Keep all board testing paused.

13A–13I foundations. One exact v3 physical variant per file, optional shared definitions and v2 firmware enablement. Bare Guition ID selects rev3. Legacy early labels map to the rev0-1 board. Rev3 32 MiB HEX remains provisional. Early P4 and Function EV PSRAM remain unknown and disabled. Migrated physical OTA identities change. All 24 lifecycle labels assigned. Track categories and tool operations separately. Firmware configurations own category and individual tool minimums, preferred percentages and hard maximums. Managers arbitrate at runtime from stable usable pools and category targets. Existing dynamic power management remains. No separate policy files. Keep optional accounting out of minimal builds. Physical heap, timing and stack measurements deferred.

### Agreed Guition roadmap

- 12C blocked on normal-mode USB enumeration. User wants USB build left installed. No rollback. Next try passive P4 UART0 ROM capture on a confirmed connector if available. USB-primary firmware may stop UART output after ROM. Once booting normally verify USB interactive commands and three cold starts. Leave C6 firmware untouched.
- 12D opt-in guition-p4-psram-rev3 built with 32 MiB hex PSRAM and startup memory test (202288 bin, 201936 image, 80204 DIRAM). Original no-PSRAM builds retained.
- 12E–12L portrait-sd-fixture rebuilt in an isolated test copy after 12U (428352 bin, 427946 image, 90884 DIRAM). Artifact, flash map, budget and symbol checks passed. Synthetic 480x800 DSI/GT911, keyboard, automation and optional LDO4 SD driver compiled together. Never flash this fixture. Real panel initialization, timing and routing remain unresolved. All Guition GPIOs remain reserved.
- 12M–12O offline integration on main, 2026-12-31. Paired P4 SD slot 0 and C6 slot 1 use shared claims, guarded shutdown and serialized transactions. Both host tests passed with nine runtime scenarios including concurrent traffic during 32 SD remounts. All five selected P4 objects compiled in an isolated IDF v5.5.2 project with synthetic routing and radio header stand-ins. Confirmed all five linker options. No physical board declarations changed. ESP-Hosted 3.1.0 and esp_wifi_remote 1.6.5 are absent from the local cache. Next native check when available is to link the paired fixture against these packages, verify ELF symbols and inspect SDK call paths for wrapper bypass. Real radio operation and simultaneous hardware traffic are unverified.
- 12P–12R offline integration on main, 2026-12-31. Added system-info, ota-console and ota-https to guition-p4-services-rev3. IDF v5.5.2 build passed artifact, image header, flash layout, symbol and budget checks (637488 bin, 637104 image, 93806 DIRAM independently confirmed from map). Same A/B layout as prior services build, new compatibility ID. Bring-up layout differs. Host integration passed accept and reject trials, browser replay, persistence and independent sleep holds with ephemeral signatures and simulated TLS, network, NVS and partitions. No credentials, release trust key, download trigger or physical link configured. Automation changes, activation, confirmation and restart stay local.
- 12S–12U offline work, main, 2026-12-31. Both 24-hour simulated trials passed with real power manager and mocked SDK locks, 1440 cycles and 24 induced timeouts each. Shared management payload saves 64 bytes DIRAM. Smaller OTA readback scratch reduced eg_ota_manage_command stack frame from 1072 to 304 bytes. P4 services rebuild passed digests, layout, symbols and budgets (637504 bin, 637114 image, 93742 DIRAM). Temporary host allocation wrappers found zero direct allocator calls inside each workload loop and all 133 tracked digest contexts released per trial. Shared-library internals excluded. The HTTPS downloader is synchronous. Physical power, sleep and wake measurements deferred.
- 12V–12X offline checks complete on main, 2026-12-31. Preserved 12C artifacts with verified hashes in build/guition-installed-12C. Rebuilt rev3 bring-up differs only in embedded ELF digest and trailing checksum/digest. Added tools.verify_guition to CI. All four Guition profiles including rev0-1 and the separate portrait fixture passed native checks. See docs/stage-12.md for measurements and build/guition-verification.json for the local four-profile report. No deployment approval. Next release gate is clean full native CI on a release commit when online, plus paired SDK integration and deferred board qualification.

No flashing or hardware access through Phase 20. After Phase 20 resume qualification only with explicit authorization. Keep board details outside core managers.

### Verification

2026-12-31 13V–13X on main, Phase 13 candidate based on f274088. Generated 270 CI cases, 17 named configurations and 15 storage/OTA capacity profiles with tools.verify_phase13. Both host targets passed 10,000 event/tool rounds and 100 pressure recoveries. All 259 host tests and 22 focused tests passed (260 distinct). Schemas, links and whitespace passed. Four generic IDF v5.5.2 rebuilds passed artifact, composition and budget checks with 8–16 bytes added DIRAM and unchanged sampled frames versus 13A. Matched 32-module service pairs passed digest, layout, OTA identity and symbol checks. Adaptive binary/DIRAM growth in bytes was 5808/272 S3 and 6160/264 P4. No hardware access.

2026-12-31 13S–13U on main f274088, uncommitted. Both IDF v5.5.2 workload demos passed image, partition, composition, artifact and symbol checks (605440 S3 and 668096 P4 bytes). Both UI-only owner paths passed syntax checks with the workload SDK headers. Legacy S3 reference PSRAM and P4 rev3 bring-up retained previous binary and DIRAM sizes and excluded monitoring symbols. Simulated 10,000 pressure/recovery cycles per target and passed 12 focused telemetry, storage and grant tests. Validated 17 configurations, 270 CI case resolutions, schemas and links. All 258 host tests passed. Three final scanout and authenticated service checks passed, including simulated OTA trials and the resource page. Whitespace checks passed. Full native matrix, physical power, sleep, latency and real fragmentation remain unverified. No board access.

2026-12-31 13P–13R on main f274088, uncommitted. IDF v5.5.2 devkitc-s3-workload-demo (603680 bytes) and guition-p4-workload-demo (665984 bytes) passed final composition, artifact, partition and grant symbol checks. Schemas, 17 firmware configurations, 270 case resolutions, links and whitespace passed. Host cases include portrait/landscape packet resizing, scanout refusal, input batching, network pressure, local and HTTPS OTA faults, simulated P4 accept/reject trials and tool cancellation. All 257 host tests passed across four groups after rerunning the 72-test group with the keyboard catalog assertion scoped to the two opt-in demos. Eight final keyboard and workload tests passed with split six-event input and failed cleanup retention. No hardware access. Full native matrix and device measurements remain pending.

2026-12-31 13M–13O on main f274088, uncommitted. IDF v5.5.2 S3 and Guition P4 adaptive demos passed composition, artifact, partition and symbol checks (311344 and 331456 byte binaries, identical 2490368 byte A/B slots). Legacy reference PSRAM and rev3 bring-up passed budgets with unchanged sizes and no budget symbols. All 254 host tests passed, with 30 focused tests rerun after cache changes. Simulated 32 media remounts and 500 steps per continuously due tool in 1000 pumps. Checked schemas, 15 configurations, 270 case resolutions, links and whitespace. Full native matrix, real timing and media behavior remain unverified. No hardware access.

2026-12-31 13J–13L on main f274088, uncommitted. Both IDF v5.5.2 budget demos passed composition and allocator/lifecycle symbol checks. S3 reference PSRAM and P4 rev3 bring-up passed artifact, flash layout, budget and composition checks without allocator symbols. Bin/DIRAM 176016/52019 and 190544/71214. Guition verifier passed. Resolved 270 CI cases, validated 13 configurations, schemas, documentation and whitespace. All 249 host tests passed after separating the generated test headers. Temporary stress checks per target passed 10,000 simulated pressure cycles with zero final outstanding bytes and 32 dual-pool rounds including partial startup rollback. No hardware access. Full native CI deferred.

2026-12-31 13G–13I on main f274088, uncommitted. Full host run passed 247 tests. Later focused runs passed 11 configuration and migration tests plus four runtime tests including generated tables on both profiles and 1,025 fair-share cases. Validated schemas, 13 configurations, 270 CI case resolutions, links, example and whitespace. IDF v5.5.2 built devkitc-s3-budget-demo and guition-p4-budget-demo with expected composition and linked budget tables. Legacy S3 reference-psram and P4 rev3 bring-up builds retained 13F sizes and passed artifact, layout, budget and composition checks with no budget symbols. Full native CI deferred. No hardware access.

2026-12-31 13C–13F on main f274088 plus working changes. All 241 host tests passed, 96 focused checks passed and all seven migration tests passed after adding shared-field isolation coverage. Schema and documentation link checks passed. Resolved all 270 CI cases and generated headers for 21 physical cases and 11 named configurations. Native IDF v5.5.2 S3 N16R8 with PSRAM and Guition rev3 bring-up without PSRAM passed artifact, layout, budget and composition checks. Guition verifier passed. Full native CI and hardware qualification remain pending. No hardware access.

2026-12-31 13B on main at f274088 plus working changes. All 76 focused host tests passed including contract, storage, coexistence, power and Guition services. Compiled contract and test sources on both IDF v5.5.2 toolchains. All four 13A native builds passed artifact, flash layout, size and composition checks with identical manifest hashes and no unused grant functions linked. Verified 24 owner labels, documentation links and whitespace. No device access. Full CI pending.

2026-12-31 13A on f274088. IDF v5.5.2 minimal and stage6-headless-complete builds passed artifact, layout, budget and symbol checks on both targets. DIRAM minimal/headless S3 48935/55095, P4 66624/74414 bytes. Both minimal CI margins 1992 bytes. Inspected ELF objects and sampled compiler stack frames. All 61 focused host tests passed. Checked the four documented results, six partition layouts, audit links and whitespace.

2026-12-31 after 12X, 233 host tests passed across four groups using IDF Python and MSYS2 UCRT64. Added a further mismatched ELF and corrupt image test, then all 24 focused CI, bring-up and verifier tests passed. All five registries, six board documents, firmware catalog schema, Bash syntax and Git whitespace checks passed. Fast plan 10 cases. Full and working-tree plans selected 270 (256 + 14), not compiled as a full matrix. Recheck target identity when hardware testing resumes.

## Repository references

- docs/stage-14.md
- docs/stage-13.md, docs/stage-13a.md, docs/stage-13b.md, docs/stage-13c-f.md, docs/stage-13g-i.md, docs/stage-13j-l.md, docs/stage-13m-o.md, docs/stage-13p-r.md, docs/stage-13s-u.md and docs/stage-13v-x.md
- docs/stage-12.md
- docs/board-profiles.md
- docs/build-composition.md
- docs/ci-validation.md

## Recent changes

- f274088 Phase 12 integration covers USB console follow-up and offline 12D–12X. Check the full native CI result for this commit before release.
- ad263cd Stage 12A-12C: prepare revision-aware Guition hardware bring-up
- caedea5 Add portable VS Code firmware build, flash and monitor tasks
- 339fdd1 Merge branch 'main' of https://github.com/fredsm/ESPGeneric
- 52a90e8 Stage 11V-11X: integrate optional keyboard into UI owner
- f66eb81 Stage 11V-11X: integrate optional keyboard into UI owner
