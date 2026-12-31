# ESPGeneric | Project handover

Local check on main at b8797b1. Check the current branch and working tree before resuming.

ESP-IDF firmware for ESP32-S3 and ESP32-P4. Board profiles, memory configuration and selected features determine what gets linked. Hardware managers own activation. Keep optional features lightweight and preserve existing S3 and P4 configurations.

## Last verified repository state

Stage 11 closed with CI recorded at 339fdd1. Stage 12A–12C prepared a minimal Guition JC4880P443C-I-W-Y profile with 16 MiB flash, DIO, PSRAM disabled and all GPIOs reserved. It does not enable screen, touch, radio or storage peripherals.

### Windows migration check, 2026-12-31

The Windows VS Code launcher now reads the matching Espressif EIM v5.5.2 profile for this process, with the previous SDK export as fallback. The user enabled Windows long paths. Both previously failing 260-character bootloader dependency paths then passed. The original build directory layout is retained.

The generic s3-minimal and p4-minimal builds passed with ESP-IDF v5.5.2. All 18 artifact hashes matched. The P4 bootloader had 1,488 bytes free. All 222 host tests passed with MSYS2 UCRT64 bin on the test process PATH and the IDF Python interpreter. All five registry checks and the 15 build utility tests passed. All five ESPGeneric tasks appeared in the VS Code Run Task picker. No hardware was flashed. The generic minimal builds are not Guition images.

## What to check next

### Last conversation checkpoint

Code - EspGeneric - 2 paused before the first Guition flash. The recorded plan is to identify the chip, preserve the complete original 16 MiB flash, use the VS Code build tasks, then check boot stability and serial diagnostics. Physical validation remained open.

### Verification

Follow the identification and factory-backup procedure in stage-12.md before writes. Confirm physical P4 revision and matching SDK image. Check the current CI result independently of the earlier Stage 11 pass.

## Repository references

- docs/stage-12.md
- docs/board-profiles.md
- docs/build-composition.md
- docs/ci-validation.md

## Recent changes

- ad263cd Stage 12A-12C: prepare revision-aware Guition hardware bring-up
- caedea5 Add portable VS Code firmware build, flash and monitor tasks
- 339fdd1 Merge branch 'main' of https://github.com/fredsm/ESPGeneric
- 52a90e8 Stage 11V-11X: integrate optional keyboard into UI owner
- f66eb81 Stage 11V-11X: integrate optional keyboard into UI owner
