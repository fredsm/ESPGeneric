# ESPGeneric | Project handover

Recovery snapshot from main at ad263cd. Check the current branch and working tree before resuming.

ESP-IDF firmware for ESP32-S3 and ESP32-P4. Board profiles, memory configuration and selected features determine what gets linked. Hardware managers own activation. Keep optional features lightweight and preserve existing S3 and P4 configurations.

## Last verified repository state

Stage 11 closed with CI recorded at 339fdd1. Stage 12A–12C prepared a minimal Guition JC4880P443C-I-W-Y profile with 16 MiB flash, DIO, PSRAM disabled and all GPIOs reserved. It does not enable screen, touch, radio or storage peripherals.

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
