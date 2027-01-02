# Phase 20 | Physical qualification worksheet

**Offline preparation only. Both boards are on hold.** No hardware operation is authorized by this worksheet. The simulator profiles are examples of geometry and memory pressure. They are never firmware candidates. See the [plan](stage-20.md) and [results](stage-20-results.md).

## Before any physical session

Keep one record per board. Record operator approval scope, recovery owner, board product and revision, installed flash and memory type, firmware configuration, source commit, toolchain, application and partition hashes, console route and power source. Record a separate decision for reading a device, changing firmware, changing the partition layout and restoration. Stop on uncertainty. Do not store private images, keys, credentials or device identifiers in Git.

A release reviewer must reconcile the full CI jobs with the actual candidate catalog and inspect each image header, bootloader space, application size, flash map, partition compatibility and approved selection. Confirm that output hashes still match the manifest. Disqualify stale build directories and every synthetic fixture. Hardware roles remain with the corresponding managers.

## ESP32-S3

**Status: reference profile prepared, actual unit unconfirmed.** The reference is `esp32-s3-devkitc-1-v1-1-n16r8`. Check the hardware marking and routing before selecting it. The installed profile describes 16 MiB flash and 8 MiB octal PSRAM. Start with the PSRAM-disabled baseline. The simulator's 240x320 screen implies no real screen on this board.

1. With separate authorization, identify the actual unit, security and recovery constraints. Verify a known console path and original firmware preservation before considering a write. Stop on an unknown SKU, capacity mismatch or missing recovery route.
2. For a separately approved minimal candidate, expect normal boot and consistent target and memory diagnostics. Require three normal cold starts without unexpected reset, watchdog or settings failure. Verify that the selected console actually supports the desired commands.
3. Qualify octal PSRAM separately. Compare detected capacity, allocation failures, internal heap low-water mark, largest block and stack margins with the baseline. Stop on a memory test failure or unexpected fallback.
4. Add only physically documented peripherals, one owner at a time. Confirm display initialization, orientation, touch calibration, button timing, storage removal, network reconnection and power recovery only where installed. Reconcile each with the simulator trace. Keep unsupported functions unavailable.

## ESP32-P4

**Status: Phase 12C normal boot evidence missing.** Preserve the installed Guition JC4880P443C-I-W-Y rev3 USB Serial/JTAG image. Its bring-up configuration uses 16 MiB DIO flash, no PSRAM and reserved GPIOs. The early revision, Function EV and synthetic DSI fixtures are different targets.

1. Historical evidence shows COM8 only in ROM download mode after the USB-primary flash. RST disconnected the port. The earlier UART-primary build lacked a cold-start comparison. A missing USB device alone cannot establish the boot result or cause.
2. Following separate approval, confirm connector identity and electrical compatibility before any passive UART0 ROM observation. Distinguish ROM download, normal SPI boot, reset loop and a console routing change. USB-primary application logs may disappear from UART. Never guess a pin or treat the battery button as RESET.
3. Require an observed normal boot, interactive diagnostics and three stable cold starts before expanding the configuration. Stop if the normal-mode console is unavailable. Preserve the installed image and both private factory reads. Rollback, erase, restore and C6 programming require independent decisions.
4. Qualify the provisional 32 MiB HEX option only after confirming the installed part. Independently verify DSI initialization, timing, backlight, touch routing and SD pin ownership. The portrait fixture provides no wiring evidence.
5. The synthetic P4 image links the real Hosted and remote Wi-Fi components through checked wrappers. Before coexistence testing, independently verify the physical SD/C6 slot assignments and the installed companion firmware compatibility. Review the A/B services map independently. It differs from bring-up. No automatic partition migration.

## Future observations and stop rules

| Area | Capture and compare | Stop on |
|---|---|---|
| UI | Gesture direction, frame latency, button duration, orientation, wake and local takeover | Unreachable Home, stuck touch or unintended control |
| Resources | Reserves, grants, peak memory, largest free block, queue depth, thermal and power behavior | Repeated allocation failure, retained grants or unexpected reset |
| Storage and GPS | Verified copy, source retention, media generation, recording gaps and recovery | Data corruption, stale handles or false fixes |
| Privacy and Panel | Local consent, expiry, locks, browser clearing and redacted reports using test records | Credential disclosure or control after revocation |
| Recovery | Signed test artifacts, expected identity, trial state and documented recovery path | Wrong target or layout, invalid trust or inability to recover |

On a stop condition end the trial, preserve redacted observations, identify the last known configuration and escalate to the recovery owner. No automatic retry that changes device state. Record actual timings and physical measurements separately from the virtual workload figures.
