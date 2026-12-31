# ESPGeneric | Project handover

2026-12-31 | main | Phase 12 integration commit based on 8de222c. Includes the Guition USB console changes and offline work through 12X. User postponed hardware testing and wants the USB-primary image left installed. No device access or writes during the offline work. Guition alone selects USB Serial/JTAG. The board fingerprint isolates earlier UART builds. VFS hooks require CONFIG_VFS_SUPPORT_IO.

12A complete. COM8 USB Serial/JTAG rechecked with EIM v5.5.2 venv Python and esptool 4.14.0 after temporary disconnect. ESP32-P4 v3.2, 40 MHz crystal, 16 MiB flash, security flags zero, Secure Boot and flash encryption disabled.

2026-12-31 factory backup verified outside Git in the private device backup directory. Two independent reads from address zero, each 16,777,216 bytes. Byte comparison and SHA256SUMS.txt verification passed. No flash writes or restore test. Keep both images and hashes private.

ESP-IDF firmware for ESP32-S3 and ESP32-P4. Board profiles, memory configuration and selected features determine what gets linked. Hardware managers own activation. Keep optional features lightweight and preserve existing S3 and P4 configurations.

## Last verified repository state

2026-12-31 | 12C first flash succeeded on main 8de222c. Rechecked both backups, P4 identity/security and artifact budgets. Flashed guition-p4-bringup-rev3 on COM8 at 0x2000, 0x8000 and 0x10000 with esptool. All three write hashes verified. No full erase, C6 writes or settings changes. Four USB resets reached Boot complete and console with 605164 bytes free internal heap, 604248 minimum, 540672 largest block, PSRAM off, settings error 0. No panic, watchdog or spontaneous reset observed including 45 s idle. SDK warnings on eFuse PVT auto-bias and generic Boya flash driver. The Stage 6 foundation banner is hardcoded in main/app_main.c.

USB-primary rev3 rebuild under build/guition-jc4880p443c-i-w-y/f16r0-rev3/board-specific-minimal-d5e2e907d4447a7f passed nine artifact hashes, image checks, flash map and budgets (189652 image, 190000 bin, 71198 DIRAM). Reverified backups, target and security, flashed COM8 and verified all three writes. USB and software resets returned to ROM download mode (boot 0x4, SPI boot strap clear). COM8 only seen in download mode after this flash. After operator reconnected without buttons Windows showed no Espressif USB device. Boot and interactive diagnostics on the new build remain unverified.

2026-12-31 follow-up, same HEAD. Operator identified BOOT, RST and battery power. In manual BOOT mode esptool verify_flash independently matched bootloader, partition table and app. RST alone disconnected COM8 with no return or startup log. Both saved builds pass artifact checks, share a partition table and differ in sdkconfig only by console settings. No new writes. The original UART build was never cold-start qualified, so causality is unresolved.

Stage 11 closed with CI recorded at 339fdd1. Stage 12A–12C prepared a minimal Guition JC4880P443C-I-W-Y profile with 16 MiB flash, DIO, PSRAM disabled and all GPIOs reserved. It does not enable screen, touch, radio or storage peripherals.

### Windows migration check, 2026-12-31

The Windows VS Code launcher now reads the matching Espressif EIM v5.5.2 profile for this process, with the previous SDK export as fallback. The user enabled Windows long paths. Both previously failing 260-character bootloader dependency paths then passed. The original build directory layout is retained.

The generic s3-minimal and p4-minimal builds passed with ESP-IDF v5.5.2. All 18 artifact hashes matched. The P4 bootloader had 1,488 bytes free. All 222 host tests passed with MSYS2 UCRT64 bin on the test process PATH and the IDF Python interpreter. All five registry checks and the 15 build utility tests passed. All five ESPGeneric tasks appeared in the VS Code Run Task picker. No hardware was flashed. The generic minimal builds are not Guition images.

## What to check next

### Agreed Guition roadmap

- 12C blocked on normal-mode USB enumeration. User wants USB build left installed. No rollback. Next try passive P4 UART0 ROM capture on a confirmed connector if available. USB-primary firmware may stop UART output after ROM. Once booting normally verify USB interactive commands and three cold starts. Leave C6 firmware untouched.
- 12D opt-in guition-p4-psram-rev3 built with 32 MiB hex PSRAM and startup memory test (202288 bin, 201936 image, 80204 DIRAM). Original no-PSRAM builds retained.
- 12E–12L portrait-sd-fixture rebuilt in an isolated test copy after 12U (428352 bin, 427946 image, 90884 DIRAM). Artifact, flash map, budget and symbol checks passed. Synthetic 480x800 DSI/GT911, keyboard, automation and optional LDO4 SD driver compiled together. Never flash this fixture. Real panel initialization, timing and routing remain unresolved. All Guition GPIOs remain reserved.
- 12M–12O offline integration on main, 2026-12-31. Paired P4 SD slot 0 and C6 slot 1 use shared claims, guarded shutdown and serialized transactions. Both host tests passed with nine runtime scenarios including concurrent traffic during 32 SD remounts. All five selected P4 objects compiled in an isolated IDF v5.5.2 project with synthetic routing and radio header stand-ins. Confirmed all five linker options. No physical board declarations changed. ESP-Hosted 3.1.0 and esp_wifi_remote 1.6.5 are absent from the local cache. Next native check when available is to link the paired fixture against these packages, verify ELF symbols and inspect SDK call paths for wrapper bypass. Real radio operation and simultaneous hardware traffic are unverified.
- 12P–12R offline integration on main, 2026-12-31. Added system-info, ota-console and ota-https to guition-p4-services-rev3. IDF v5.5.2 build passed artifact, image header, flash layout, symbol and budget checks (637488 bin, 637104 image, 93806 DIRAM independently confirmed from map). Same A/B layout as prior services build, new compatibility ID. Bring-up layout differs. Host integration passed accept and reject trials, browser replay, persistence and independent sleep holds with ephemeral signatures and simulated TLS, network, NVS and partitions. No credentials, release trust key, download trigger or physical link configured. Automation changes, activation, confirmation and restart stay local.
- 12S–12U offline work, main, 2026-12-31. Both 24-hour simulated trials passed with real power manager and mocked SDK locks, 1440 cycles and 24 induced timeouts each. Shared management payload saves 64 bytes DIRAM. Smaller OTA readback scratch reduced eg_ota_manage_command stack frame from 1072 to 304 bytes. P4 services rebuild passed digests, layout, symbols and budgets (637504 bin, 637114 image, 93742 DIRAM). Temporary host allocation wrappers found zero direct allocator calls inside each workload loop and all 133 tracked digest contexts released per trial. Shared-library internals excluded. The HTTPS downloader is synchronous. Physical power, sleep and wake measurements deferred.
- 12V–12X offline checks complete on main, 2026-12-31. Preserved 12C artifacts with verified hashes in build/guition-installed-12C. Rebuilt rev3 bring-up differs only in embedded ELF digest and trailing checksum/digest. Added tools.verify_guition to CI. All four Guition profiles including rev0-1 and the separate portrait fixture passed native checks. See docs/stage-12.md for measurements and build/guition-verification.json for the local four-profile report. No deployment approval. Next release gate is clean full native CI on a release commit when online, plus paired SDK integration and deferred board qualification.

User postponed physical testing. Continue offline only, no flash or board access. Separate offline checks from later hardware qualification. Keep board details outside core managers. Defer audio, camera, companion Bluetooth and advanced USB until after Stage 12.

### Verification

2026-12-31 after 12X, 233 host tests passed across four groups using IDF Python and MSYS2 UCRT64. Added a further mismatched ELF and corrupt image test, then all 24 focused CI, bring-up and verifier tests passed. All five registries, six board documents, firmware catalog schema, Bash syntax and Git whitespace checks passed. Fast plan 10 cases. Full and working-tree plans selected 270 (256 + 14), not compiled as a full matrix. Recheck target identity when hardware testing resumes.

## Repository references

- docs/stage-12.md
- docs/board-profiles.md
- docs/build-composition.md
- docs/ci-validation.md

## Recent changes

- Phase 12 integration on main after 8de222c covers USB console follow-up and offline 12D–12X. Check the full native CI result for this commit before release.
- ad263cd Stage 12A-12C: prepare revision-aware Guition hardware bring-up
- caedea5 Add portable VS Code firmware build, flash and monitor tasks
- 339fdd1 Merge branch 'main' of https://github.com/fredsm/ESPGeneric
- 52a90e8 Stage 11V-11X: integrate optional keyboard into UI owner
- f66eb81 Stage 11V-11X: integrate optional keyboard into UI owner
