# Stage 12: Guition JC4880P443C-I-W-Y hardware bring-up

The historical variant names below map to [separate physical revision profiles](stage-13c-f.md). The bare Guition ID now selects rev3.

## Hardware checkpoint and offline work

Physical tests are paused. The test board was identified as a P4 v3.2 with 16 MiB flash. Two full flash reads matched before the first write. The original UART-primary build reached the console after four USB resets. The current USB-primary image passed readback verification, but the USB port disappears after a normal reset. Cold starts and interactive commands are still open. Keep the installed image and C6 unchanged during offline development.

### Build-only checks

Run these from an activated ESP-IDF v5.5.2 shell. The new configurations are opt-in and retain all GPIO reservations. The services build uses OTA partitions, so its layout differs from first boot.

```powershell
python tools/build.py --configuration guition-p4-psram-rev3
python tools/build.py --configuration guition-p4-services-rev3
python -m unittest discover -s tests
```

| Stage | Offline coverage | Remaining qualification |
| --- | --- | --- |
| 12D | Rev3, 32 MiB hex PSRAM, 80 MHz, SDK startup memory test enabled. Both original bring-up profiles keep PSRAM off. | Detect physical capacity, boot memory test, largest contiguous DMA block and sustained allocations. |
| 12E–12F | Synthetic two-lane DSI, backlight and GT911. One 480 × 800 RGB565 buffer uses 768,000 bytes. Tests cover bounds, cache flush, startup failures and cleanup. | Confirm actual panel commands, timing, backlight control and touch calibration before declaring pins. |
| 12G–12I | Home screen, tool launch, focus-only redraw, touch keyboard, packet limits and redraw recovery in portrait mode. | Measure frame time and input latency under real load. |
| 12J–12L | Optional fixed 3.3 V LDO4 for P4 slot 0. Host simulations cover supply conflicts, missing media, filesystem operations, rollback and failed shutdown. | Confirm the supply and pull-ups, test real cards and power cycles. |
| 12M–12O | The storage and Hosted adapters use one controller with separate slots. Host tests exercise both startup orders, file I/O, background traffic, rollback and fault isolation. | Link with the pinned radio packages, confirm board routing and verify simultaneous traffic and restart behavior on hardware. |
| 12P–12R | Shared owner integration covers authenticated HTTPS panel requests, saved automation rules, signed HTTPS download, local approval and both trial outcomes. | A real network provider, identity, release trust key, trusted download caller and hardware qualification are pending. |
| 12S–12U | Two simulated days of power holds, timed work, listener restarts and update faults. Verified P4 stack and static RAM reductions. | Measure idle and active power, wake behavior, heap trends and sustained load. |
| 12V–12X | Native build cases, artifact digests, flash map, symbol isolation, resource budgets and host regression tests. | Full remote CI and physical qualification remain separate release gates. |

The non-publishable `portrait-sd-fixture` CI case uses [synthetic routing](../tests/fixtures/portrait-p4-fixture.json). Never flash it. Its example DCS commands, PWM output and 24 MHz timing exercise the driver APIs. They do not qualify an ST7701S panel. [Community notes](https://github.com/ultramcu/guition-jc4880p443c-i-w) describe a custom panel table, GPIO backlight and 34 MHz timing. The current exact 240 MHz divider rule rejects that requested frequency. Establish the correct panel variant and attainable clock before changing the rule.

### 12M–12O — Shared SDMMC controller

**12M — Selection.** The [ESP-Hosted combined example](https://components.espressif.com/components/espressif/esp_hosted/versions/3.1.0/examples/mcu_hosted_sdio_sdmmc_combined/mcu_host) provides the slot assignment reference. A verified P4 board can pair a bound SD memory device on slot 0 with the C6 on slot 1. The physical Guition profile still reserves every pin. The test adds the companion declaration to a synthetic board in memory. No paired firmware is published.

**12N — Lifecycle.** Only a paired build links [the shared controller](../components/eg_resources/eg_sdmmc_shared.c). The manager task compares native slot counts with the registry before and after each transition. A single-use permit limits slot initialization and teardown to the expected slot. A Hosted request for global teardown becomes a slot 1 shutdown while the authorized stop is in progress. A recursive mutex excludes transactions during slot changes and card clock and width negotiation. The manager releases the mutex between SDK operations so that a waiting transport worker can run.

Missing cards and failed Wi-Fi initialization after transport startup can unwind just the affected provider. A transport fault retains its claim. Failed native slot setup, an unexpected SDK count or unconfirmed native teardown blocks further shared transfers and retains claims until restart. ESP-IDF v5.5.2 increments the count only at the end of successful setup. Never call slot teardown to compensate for a failed second initialization.

**12O — Offline regression.** With GCC, GNU ld and pthreads available, run

```powershell
python -m unittest discover -s tests -p test_sdmmc_coexist.py -v
```

The test links both production adapters and managers against simulated SDK calls. It covers two startup orders, repeated peer shutdown and restart, file handles, SD power and media failure, Wi-Fi rollback, a transport fault, slot count drift and failed setup and teardown on either side. A worker issues simulated slot 1 transfers during 32 SD remounts. These tests do not measure real throughput, interrupts, timing or DMA behavior.

For the next native check, use the same synthetic routing in an isolated build with ESP-Hosted 3.1.0 and esp_wifi_remote 1.6.5. Verify the final ELF with `tools.verify_composition` and inspect the transport's slot initialization, transaction and shutdown call sites. Confirm that no vendor-internal call bypasses the linker guards. Keep physical tests deferred.

### 12P–12R — Offline management and update integration

`guition-p4-services-rev3` now includes system identity and health, the local OTA console and the HTTPS updater. It retains USB Serial/JTAG, PSRAM, power policy and diagnostics. The revised feature set has a new OTA compatibility ID. The A/B partition map differs from the first-boot map. The image has no link driver, embedded credentials, release verification key or automatic update trigger. The HTTPS download API needs a trusted owner to supply an existing route, URLs and CA. No production update is authorized by the test key.

Run the [integration test](../tests/test_guition_services.py) with GCC, OpenSSL 3 development files and Node.js on PATH. The browser replay requires Node.js. No network socket or device is used.

```powershell
python -m unittest discover -s tests -p test_guition_services.py -v
```

- **12P** exercises the embedded OTA page and the HTTPS request handler on a simulated listener. Missing credentials, an invalid token, a nonlocal destination and an expired request are rejected. Authenticated operation 22 reports firmware state with the approval token cleared. The browser test decodes five captured frames for each trial outcome.
- **12Q** installs and saves a manual rule through local management, checks the two-second startup grace period and runs the tool while an update is staged. Reload restores the definition and enablement without replaying the manual run. Remote requests cannot acquire automation privileges.
- **12R** feeds a synthetic image and an ephemeral P-256 signed manifest through the HTTPS downloader and A/B updater. Tests reject transport errors, invalid signatures, altered payloads, remote activation, stale approval tokens and degraded-mode activation. Local confirmation arms restart separately. A simulated trial can be accepted or rejected. Connection loss releases the panel hold without dropping the updater hold.

The SDK network, TLS listener and client, flash, native power locks and NVS are simulated. OpenSSL performs the host signature and digest operations. A real TLS handshake, device bootloader rollback, uninterrupted operation during download and physical storage endurance remain unverified. The downloader is synchronous on the owner task. Test scheduling and panel responsiveness under load before enabling it in the field.

### 12S–12U — Power, sustained workload and memory

Run the 12P–12R integration test above to repeat both trials. Each advances a simulated monotonic clock by 24 hours. One trial accepts the update and the other rejects it.

- **12S** uses the power manager with simulated SDK locks and checks the P4 frequency settings of 40–400 MHz. A failed performance request must preserve the panel's no-sleep hold. Independent panel and updater holds share one native lock. Shutdown with a live hold fails. Explicit sleep stays disabled for the PSRAM services profile.
- **12T** runs 1,440 authenticated polls and automation jobs per trial. Every simulated hour the listener restarts and the downloader encounters a TLS failure, an invalid signature and a corrupted payload before successfully staging an image for cancellation. The test deliberately delays the owner by nearly a minute on those 24 cycles, checks timeout cleanup and expects 1,416 normal completions. Event drops, incorrect lock counts and leaked connection leases fail the test. The delay is synthetic. Actual downloader latency remains unknown.
- **12U** reuses the management request buffer for the terminal response. Pending and running queries return metadata only. The OTA command now reads back 256 bytes at a time and checks contiguous coverage through the final 16 bytes of the 2,064-byte test image. More partition reads may increase activation time.

| Guition services rev3, ESP-IDF v5.5.2 | Before (bytes) | After (bytes) |
| --- | ---: | ---: |
| Linked DIRAM | 93,806 | 93,742 |
| OTA command handler stack frame | 1,072 | 304 |
| Application image | 637,104 | 637,114 |
| Padded binary | 637,488 | 637,504 |

A separate host run used temporary GNU linker wrappers around `malloc`, `calloc`, `realloc` and the OpenSSL digest context constructor and destructor. Each trial made four direct allocator calls outside the workload loop and zero inside it. All 133 tracked digest contexts per trial were released, with one live at a time. This excludes shared-library internals and SDK allocations on the device.

The linker map measures static memory. GCC `-fstack-usage` with the build's compile flags measures the individual handler frame. The task stack allocation is unchanged. Physical current draw, wake behavior, stack high-water marks, heap fragmentation and real-time stability require later board testing.

### Offline release checks

**12V — Final integration.** In an activated ESP-IDF v5.5.2 environment with
the local toolchain installed, run the following from the repository root.
This procedure builds all four named profiles and checks the resulting
artifacts. The verifier reads existing build directories. Rebuild after
source changes because a matching configuration alone cannot establish
source freshness.

```powershell
$env:IDF_COMPONENT_MANAGER = '0'
foreach ($name in 'bringup-rev0-1', 'bringup-rev3', 'psram-rev3', 'services-rev3') {
    python tools/build.py --configuration "guition-p4-$name"
    if ($LASTEXITCODE) { throw "Build failed for $name" }
}
python -m tools.verify_guition
if ($LASTEXITCODE) { throw 'Guition verification failed' }
```

The [verifier](../tools/verify_guition.py) compares build identities against
the named profiles and the independent CI catalog. It checks the SDK settings,
application and bootloader headers and digests, the application's embedded
ELF digest, artifact hashes, flash map, linked symbols
and size budgets. JSON output includes each manifest and partition digest.
The two bring-up builds target different silicon families even though they
both omit PSRAM. The PSRAM profile keeps the bring-up partition layout.
The services profile requires A/B partitions and rollback. Keep the synthetic
portrait fixture isolated from all four profiles.

Local measurements on 2026-12-31 with ESP-IDF v5.5.2 after 12U, in bytes.
The existing CI budgets remain unchanged.

| Native case | Binary | Image | Linked DIRAM |
| --- | ---: | ---: | ---: |
| guition-bringup-rev0-1 | 189,344 | 189,020 | 71,048 |
| guition-bringup-rev3 | 190,000 | 189,652 | 71,198 |
| guition-psram-rev3 | 202,288 | 201,936 | 80,204 |
| guition-services-rev3 | 637,504 | 637,114 | 93,742 |
| portrait-sd-fixture (isolated, never flash) | 428,352 | 427,946 | 90,884 |

**12W — Regression validation.** Use the host dependencies described above,
including Node.js for browser replay. Run `python -m unittest discover -s tests`
and `python -m tools.ci_matrix --mode full`. The latter checks registry resolution,
fixture publication policy and budget coverage and prints the planned jobs.
See [CI validation](ci-validation.md) for the native workflow.

**12X — Release decision.** Hold hardware deployment. Before release, record
a clean full native CI run for the release commit, resolve the missing Hosted
dependencies and verify the paired SD and C6 build with real SDK libraries.
Normal USB boot, physical routing, sustained power and heap measurements,
TLS provisioning and device rollback remain open. Keep the installed USB
image and C6 unchanged during offline work.

## First hardware bring-up procedure (12A–12C)

Stage 11 Full CI passed on `339fdd1`. This stage adds a deliberately providerless Guition v2 board profile (16 MiB flash, DIO; PSRAM disabled) with an optional existing serial console. All GPIOs are reserved, no interfaces/devices are declared, and no driver is mandatory. It is not a full board support package or a qualified flashing image. No display, touch, C6 radio, SD card, audio, battery, or camera initialization is included. Boot/console/flash still use native SDK peripherals. No manager or firmware lifecycle change is needed.

### 12A — Identify and preserve the physical board

The manufacturer's [model list](https://www.guition.com/model-selection) identifies JC4880P443C_I_W_Y as the 480 x 800 capacitive touchscreen model with P4, C6, 16 MiB flash and 32 MiB PSRAM. The [manufacturer specification](https://www.guition.com/icms/upload/fb081940d6fc11f09850077a33e1404f/file/productmanager-productfile/5dfbe9a7c0fc44869270528bd2411b1e/Directory/JC4880P443C_I_W%20Specifications-EN-V1.0_1776241869964.pdf) lists its USB, UART and camera interfaces. These are model-level facts, not confirmation of the installed silicon revision or actual routing. Community [board notes](https://github.com/ultramcu/guition-jc4880p443c-i-w) are a useful cross-check for later peripheral integration, not a source of enabled pin bindings in this stage.

Before writing anything:

1. Record the PCB/module revision if visible, find the P4 USB serial/download port in your OS, and disconnect other ESP devices to avoid selecting the wrong target. Use a known data cable and stable power. Close other serial monitors. If needed use the vendor's documented P4 bootloader sequence; do not select the C6 processor or modify its firmware.
2. In the activated ESP-IDF v5.5.2 terminal, replace `COM5` with the identified P4 port. Read the chip/flash identity and security information (no persistent writes):

   ```powershell
   python -m esptool --chip esp32p4 --port COM5 flash_id
   python -m esptool --chip esp32p4 --port COM5 get_security_info
   ```

   Record chip revision and detected flash size. Stop if the target is not ESP32-P4 or the detected flash is not 16 MB, if secure boot/flash encryption/download restrictions are enabled or unclear, or if the chip is outside the supported revision ranges. Do not bypass security or force esptool's chip/revision checks. Do not rely on the model or directory name as proof of silicon revision.
3. Back up the **entire P4 flash** to a new private file outside Git (factory firmware/data can include credentials). Only after verifying 16 MiB and the security state, read from address zero, using a portable explicit byte count. Choose a fresh directory/name; do not overwrite an existing backup. Example for Windows:

   ```powershell
   $backupDir = Join-Path $env:USERPROFILE ('ESPGeneric-device-backups/guition-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
   New-Item -ItemType Directory -Path $backupDir -ErrorAction Stop | Out-Null
   $backup = Join-Path $backupDir 'factory-p4-16MiB.bin'
   python -m esptool --chip esp32p4 --port COM5 read_flash 0x0 0x1000000 $backup
   if ($LASTEXITCODE -ne 0 -or (Get-Item -LiteralPath $backup).Length -ne 16777216) { throw 'Backup failed or incomplete; do not flash' }
   Get-FileHash -LiteralPath $backup -Algorithm SHA256
   ```

   Record the digest and retain the backup. A hash checks file identity, not restorability; preferably read again to a separate file and compare SHA-256 hashes before first flash. Do not publish the raw backup or hashes associated with private device data. Secure/encrypted devices may require vendor-specific recovery; a raw read is not a guarantee of restoration. Stage 12 does not read or write the C6 flash.

### 12B — Select the matching first firmware

ESP-IDF v5.5.2 `components/esp_hw_support/port/esp32p4/Kconfig.hw_support` explicitly separates P4 revision 0.x/1.x from revision 3.x. A single binary cannot target both. The new opt-in silicon family is included in the board fingerprint so build directories cannot be reused across revision families. Existing profiles are unchanged.

| Detected P4 silicon revision | Named configuration | Flash | PSRAM |
| --- | --- | --- | --- |
| v0.1 through v1.99 | `guition-p4-bringup-rev0-1` | 16 MiB DIO | off |
| v3.0 through v3.99 | `guition-p4-bringup-rev3` | 16 MiB DIO | off |
| Other / unknown | **Stop; establish compatibility** | - | - |

The default board memory variant selects the earlier family for build selection only, not hardware detection. Choose the explicit named configuration after identifying the chip. No profile is certified as flashable before hardware identification. Do not flash the generic P4 image or choose the revision based on the listing's marketing claims. The named configurations opt into `serial-console` as their only optional module. Both Guition bring-up variants select USB Serial/JTAG as the primary console for output and interactive input. Use the P4 USB Serial/JTAG port. This board setting changes the build fingerprint, so a previous UART build stays separate. Other boards keep their console defaults.

### 12C — Build, inspect, and perform first flash only after 12A

From an activated SDK terminal in the repository root, set `$configuration` to the matching configuration from the table (example is v3, not a hardware assumption):

```powershell
$configuration = 'guition-p4-bringup-rev3'
python tools/build.py --configuration $configuration --validate
python tools/build.py --configuration $configuration
```

Or use VS Code **Ctrl+Shift+B**, select named configuration, and choose the correct Guition revision family. Verify successful compilation and generated `artifacts.json`. The image uses a 1 MiB factory partition with separate ESPGeneric NVS settings; it will replace the factory project's bootloader, partition table and application in flash. The manufacturer display may remain dark; this is expected. No erase-all operation is necessary. Stop if any identification, backup, security or compatibility check is unresolved.

After these conditions are met, use **Tasks: Run Task → ESPGeneric: Flash firmware**, enter the confirmed P4 COM port, and choose the same named configuration; alternatively:

```powershell
python tools/build.py --configuration $configuration --flash --port COM5
python tools/build.py --configuration $configuration --monitor --port COM5
```

Or select **ESPGeneric: Monitor firmware** for the same port and configuration. Close other monitors before flashing. Monitor at the SDK default 115200 baud. Use `Ctrl+]` to exit. Observe boot banner, target, configuration name, core readiness and heap reports. Over USB Serial/JTAG send `help`, `status`, `memory`, `capabilities`, `managers` and `resources`. Do not set or save configuration during this first smoke test. Verify several cold starts by removing power between runs. Reopen the same P4 port without resetting it and query status and memory if USB enumeration missed the boot banner. Check for recurring resets, watchdogs and panics. The C6 and other board peripherals remain outside this composition. Keep original firmware until successful hardware testing and record the result before enabling PSRAM or display in 12D–12F.

## Validation gates

Both first-boot revisions retain their foundation cases and original limits. Additional offline builds use independent limits based on local ESP-IDF v5.5.2 measurements with 8 KiB image and binary growth and 2 KiB DIRAM growth. See [the budget catalog](../profiles/stage-0-budgets.json). The permanent Fast CI set is unchanged.
