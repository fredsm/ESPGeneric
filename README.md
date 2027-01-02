# ESPGeneric

**One modular firmware foundation for ESP32-S3 and ESP32-P4.**

Start with the [Phase 20 desktop comparison](simulator/README.md#phase-20-desktop-review), then review the [offline results](docs/stage-20-results.md) and [S3 and P4 qualification gates](docs/stage-20-hardware.md).

Explore [Panel Studio in the desktop simulator](simulator/README.md#phase-19-panel-tour) and see the [Phase 19 results](docs/stage-19-results.md) for the differences between the preview and native HTTPS builds.

Try the [desktop Vault and IDWallet walkthrough](simulator/README.md#vault-and-idwallet-preview) with synthetic data. See [Phase 18 validation and limitations](docs/stage-18-results.md) before enabling the optional components.

ESPGeneric is a native ESP-IDF platform for building custom embedded devices, from small headless controllers and sensor nodes to connected instruments and large touchscreen devices. It provides reusable system services, hardware drivers, a cooperative tool framework, local and network management, automation, and signed firmware updates in one C/C++ codebase.

Instead of shipping every subsystem on every device, ESPGeneric builds a separate firmware image for each board, memory configuration and selected set of features. Optional capabilities are linked only when required; hardware is activated explicitly through its owning manager. A headless device does not need a display, touchscreen, PSRAM, radio, web server or UI framework.

Stages 0-11 are implemented and covered by native CI and host regression tests for both processor targets. Stage 12 introduces the first provisional Guition hardware bring-up profiles. Physical board qualification remains separate: this is a firmware foundation for integration, not a universal preconfigured image for arbitrary ESP32 boards.

## Design principles

- **Native SDK:** ESP-IDF v5.5.2, C/C++ and FreeRTOS; Python tooling on the host. No Arduino or PlatformIO dependency.
- **Small by default:** minimal firmware includes the core foundation and any board-required driver closure; optional services are compile-time selections.
- **Board-aware:** verified logical devices, installed memory, firmware PSRAM selection, reserved pins and target-specific providers.
- **Cooperative execution:** shared owner-task lifecycles, bounded events, slots, buffers and deadlines instead of a task per manager or tool. Native SDK services may create their own tasks when activated.
- **Central ownership:** shared buses, radio coexistence, power policy and resource admission are coordinated by their respective managers.
- **Fail closed:** invalid settings, denied resources, uncertain native cleanup and unauthorized operations do not silently enable hardware or bypass policy.

## Architecture

```text
   Local serial / device UI / optional HTTPS management / automation
                                |
                    Tool Manager + Add-on Manager
                  UI Manager (layout + navigation)
                                |
      Storage | Connectivity | Power | Presentation | Peripherals
           System services | Management | Automation | OTA
                                |
       Lifecycle | Events | Resources | Capabilities | Settings
                                |
         Board metadata + logical driver/provider interfaces
                                |
                 ESP-IDF / FreeRTOS / native SDK APIs
                                |
             ESP32-S3 or ESP32-P4 + board-specific hardware
```

The diagram is a logical view of shared layers, not a mandatory dependency chain. Headless management and automation can operate without the UI, and individual service managers can be built without the tool framework where their manifest permits.

| Layer | Responsibility |
| --- | --- |
| Processor | Target-specific SDK settings, processor capabilities, native hardware boundaries |
| Board | Physical identity, flash/PSRAM options, verified interfaces and logical device bindings |
| Build composition | Feature and driver manifests, dependency resolution, conflicts, generated immutable metadata and isolated builds |
| Core runtime | Dependency-ordered manager lifecycle, bounded event delivery, resource registry, capability/readiness reporting, native heap diagnostics and versioned NVS settings |
| Functional managers | Explicit service/provider admission, ownership, state, teardown and cross-subsystem coordination |
| Tools and presentation | Immutable tool catalog, cooperative foreground/background execution, add-on bundles, optional UI layout, navigation, input routing and partial redraw |
| Management and policy | Local/remote management, UTC time, automation scheduling, power coordination and signed OTA lifecycle |

Capabilities distinguish what the silicon supports, what the board declares, what is compiled into the image and what is actually ready at runtime. Compiling a driver or declaring a device does not open the corresponding hardware. Tools use service APIs rather than bypassing the resource registry.

See [architecture](docs/architecture.md), [core runtime](docs/core-runtime.md), [resources and capabilities](docs/resources-capabilities.md) and [build composition](docs/build-composition.md).

## Supported functionality

All subsystem entries below are optional unless part of the core foundation. Feature availability depends on the selected module, target, board bindings, memory and runtime admission.

| Subsystem | Implemented functionality |
| --- | --- |
| Core and HAL | Manager lifecycle and events; safe boot; resource ownership; capability queries; NVS settings; optional serial diagnostics; logical GPIO, I2C, SPI and UART |
| Storage | Native FAT filesystem on wear-levelled internal flash, SPI SD and native SDMMC (1-bit/4-bit); explicit mount, two volumes, four shared file/directory handles, streamed operations and versioned CRC-checked persistence |
| Connectivity | Central Connection Manager with OFF/AUTO/ON policy, owner leases and coexistence; native ESP-NETIF/lwIP; DHCP/static IPv4; Wi-Fi STA, scanning, secure SoftAP, Ethernet and BLE providers as detailed below |
| Power | Performance, Normal and Power Saving profiles; one user-facing Power Saving ON/OFF preference; temporary Performance holds, native frequency scaling, shared SDK locks, independent sleep inhibitors, idle detection, guarded light/deep sleep, timer/RTC wake, battery/source observations and persistent preferences. Automatic light sleep is opt-in and Power Saving only; deep sleep is explicit. |
| Display | Native SPI/QSPI LCD, I2C OLED, RGB parallel and P4 MIPI DSI; transport-independent display manager, partial drawing and basic bitmap text, backlight PWM, presentation power and preferences |
| Touch and input | FT6x36 and GT911 capacitive touch, XPT2046 resistive touch, physical GPIO buttons, rotary encoders and touch gestures; unified bounded input routing |
| Tools and UI | Single Tool Manager (no separate application hierarchy), typed invocation, cooperative lifecycle and scalar results; one foreground and optional background slot; serial/headless invocation; combined layout/navigation UI Manager, adaptive grids, focus and partial redraw; static add-on bundles and reference tools |
| Universal keyboard | Optional UI framework service, adaptive QWERTY/split/paged layouts, numeric and symbols, persistent case toggle per session, bounded caller-owned editor, masked sensitive input, touch/buttons/rotary and partial packet rendering without a framebuffer. Opt in via firmware feature ui-keyboard; no keyboard tool or automatic session. |
| Peripherals | Optional ADC1, PWM, pulse counting, environmental and motion sensors, electrical monitoring, GPIO expansion, 1-Wire, RTC and GNSS providers; fixed-point measurements and explicit conversion/session lifecycle |
| System services | System information, reset/heap diagnostics, explicit UTC time with optional RTC/GNSS observations and one-shot SNTP; scoped settings management |
| Management | Optional local serial interface, bounded binary API, single locally provisioned credential and scoped authorization; native HTTP health endpoint and authenticated HTTPS API; embedded web panel with read-only status and specifically authorized reference-tool operations |
| Automation | Eight fixed rule slots; global enable defaults OFF; boot, delayed, interval, UTC calendar and event triggers with conditions; cooperative dispatch, timeouts, results, explicit persistent configuration, safe boot restoration, local management and deadline-aware power coordination |
| Firmware updates | Optional signed A/B OTA with native streaming, HTTPS download, trusted local source/Storage Manager files, signature/hash/version/compatibility verification, explicit activation, healthy trial acceptance, rollback and coordinated restart; local console approvals and read-only web status; optional independent 3 MiB single-slot recovery with verified SD backup/restore and HTTPS-to-SD staging; unified firmware source/discovery tool |

### Processor-specific connectivity and display support

| Provider | ESP32-S3 | ESP32-P4 |
| --- | --- | --- |
| Native Wi-Fi STA / SoftAP | Yes | No native radio |
| ESP-Hosted Wi-Fi | - | ESP32-C6 companion STA, with compatible verified binding |
| Native NimBLE | Passive scanning and nonconnectable advertising | Not supported by the current provider |
| Ethernet W5500 over SPI | Yes | Yes |
| Native IP101 RMII Ethernet | - | Yes |
| SPI LCD (ST7789, ST7735, ILI9341) / board-scripted QSPI DCS | Yes | Yes |
| SSD1306 I2C OLED (128x64) | Yes | Yes |
| RGB parallel display | Yes, with configured PSRAM | Yes, with configured PSRAM |
| MIPI DSI display | - | Yes, with configured PSRAM |

Wi-Fi credentials and connection profiles are caller-owned and volatile; encrypted credential storage is not implemented. BLE GATT, pairing and companion BLE are outside the current provider scope. P4's companion Wi-Fi and Ethernet are separate providers, not automatic substitutes for S3's native radio. No radio starts simply because it was compiled.

### Display size and memory strategy

Display geometry, orientation, bus timings and touch calibration are provided by the board profile rather than fixed to a particular screen size. Small OLEDs, SPI panels and larger 800x480-class displays can use the same presentation interfaces.

SPI/QSPI uses bounded 1 KiB DMA tiles during active operation rather than a full framebuffer; SSD1306 uses a 1 KiB active-only page shadow. Native RGB and DSI scanout intentionally use one SDK-owned PSRAM framebuffer: an 800x480 RGB565 frame requires 768,000 bytes (750 KiB), before other SDK and application memory. There is no automatic full-frame fallback to internal RAM.

An 800x480 resolution does not by itself establish support for a particular 7-inch board. A new commercial board needs its actual panel/controller protocol, timing, pin routing, touch and backlight bindings verified.

### Supported sensors and peripheral drivers

| Category | Providers |
| --- | --- |
| Analog, output and pulses | Calibrated ADC1, isolated native PWM, gated PCNT pulse measurement |
| Environment | SHT31 temperature/humidity, BME280 temperature/humidity/pressure, BH1750 ambient light |
| Motion | LIS3DH accelerometer, MPU6050 accelerometer/gyroscope |
| Electrical and expansion | INA219 current/voltage measurements, MCP23017 permission-scoped GPIO expansion |
| 1-Wire | Native open-drain transport, DS18B20 temperature |
| Clock and positioning | DS3231 read-only UTC calendar, RX-only NMEA GNSS position/time |
| Battery and presentation | Board-declared calibrated battery ADC and isolated PWM backlight |

Device drivers reuse verified logical buses and are activated by explicit sessions. Battery ADC and backlight PWM keep their existing ownership separate from general-purpose ADC/PWM operations.

See [power, pressure recovery and resource diagnostics](docs/stage-13s-u.md) for runtime thresholds and the read-only resource report.
See [Phase 13 validation and release review](docs/stage-13v-x.md) for the cross-board tests, native size comparisons, migration steps and remaining release gates.
See [adaptive flash, storage and scheduling](docs/stage-13m-o.md) and [UI, network and tool resources](docs/stage-13p-r.md) for the S3 and P4 workload demos.
See [runtime resource budgets](docs/stage-13g-i.md) and [memory lifecycle](docs/stage-13j-l.md) for optional firmware settings, startup checks, protected reserves, DMA constraints and offline demos.

## Supported boards and memory configurations

These are the current public build profiles. Memory labels describe selected flash and PSRAM configurations in MiB, not automatically detected hardware.

| Board ID | Target | Configured memory labels |
| --- | --- | --- |
| `generic-esp32s3` | ESP32-S3 | `f4r0` (default), `f8r0`, `f4r2-quad`, `f8r8-octal`, `f16r8-octal` |
| `generic-esp32p4` | ESP32-P4 | `f4r0` (default), `f16r0`, `f16r16-hex`, `f16r32-hex` |
| `esp32-s3-devkitc-1-v1-1-n16r8` | ESP32-S3-DevKitC-1 v1.1 N16R8 | `f16r0` (default), `f16r8-octal` |
| `esp32-p4-function-ev-board-v1-5-2` | ESP32-P4-Function-EV-Board v1.5.2 | `f16r0` |
| `guition-jc4880p443c-i-w-y` | Guition rev3 (provisional PSRAM) | `f16r0-rev3` (default), `f16r32-hex-rev3` |
| `guition-jc4880p443c-i-w-y-rev0-1` | Guition rev0–1 (provisional) | `f16r0-rev0-1` |

The bare Guition ID now selects rev3. See [physical profile migration](docs/stage-13c-f.md) for legacy selectors, firmware `--psram on/off` and OTA compatibility.

Generic and provisional Guition profiles use DIO flash and unverified GPIO routing; real physical pin access is denied without verified bindings. The two Espressif reference profiles have schematic-reviewed routing, not comprehensive board support or hardware-tested peripheral configurations. Guition revision profiles must be matched to the physical P4 before any flash operation. PSRAM is disabled in an R0 build even if physically present. Select quad/octal/HEX modes only for matching hardware.

To add a board, define its exact processor, module/revision, installed memory, reserved pins, assignable signals, controller instances and logical devices in a versioned board profile. Include only required drivers and the appropriate optional providers. Do not reuse synthetic CI fixture profiles as flashable hardware descriptions.

See [board profiles](docs/board-profiles.md), [reference boards](docs/reference-boards.md), and [Guition hardware bring-up](docs/stage-12.md).

The [Phase 13 plan](docs/stage-13.md) covers exact board definitions and adaptive runtime resource management for ESP32-S3 and ESP32-P4.

Try the [desktop simulator](simulator/README.md) for touch navigation, Quick Controls, Tools and Recents. The [Phase 14 results](docs/stage-14-results.md) compare the packet renderer with LVGL. The [Phase 15 managers](docs/stage-15-results.md) add layout, device preferences, tool choices and add-on controls to the [desktop walkthrough](simulator/README.md#phase-15-walkthrough). The [Phase 16 implementation](docs/stage-16-results.md) follows the [plan](docs/stage-16.md) for Diagnostics, Memory Details and File Manager for internal storage and SD. Try the [Phase 17 GPS walkthrough](simulator/README.md#phase-17-walkthrough) for offline maps, waypoints, Track Logger and Car Finder. Select `gps-offline` for the extended tile readers, trip slots and waypoint exchange. See the [plan](docs/stage-17.md) and [implementation limits](docs/stage-17-results.md). See the [roadmap](docs/stage-14.md) for later phases and deferred hardware checks.

## Build and flash

### 1. Prerequisites

- Git and Python 3.
- **ESP-IDF v5.5.2**, with compiler toolchains installed for ESP32-S3 and ESP32-P4.
- An activated ESP-IDF environment (ESP-IDF Terminal on Windows, or source its export script on Linux/macOS).
- A physically compatible board and accessible serial port for flashing/monitoring.

Use Espressif's [ESP-IDF installation guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/get-started/index.html) for SDK installation. Run the following from the repository root:

```sh
git clone https://github.com/fredsm/ESPGeneric.git
cd ESPGeneric
idf.py --version
python tools/build.py --list-boards
```

### 2. Select and build

The Python frontend is a standard-library-only wrapper around native ESP-IDF. It resolves board/feature dependencies, selects the appropriate SDK defaults and isolates build output by composition fingerprint.

```sh
# Interactive selection
python tools/build.py

# Minimal headless builds for each target (no PSRAM)
python tools/build.py --board generic-esp32s3 --memory f4r0
python tools/build.py --board generic-esp32p4 --memory f4r0

# Example reference-board builds (verify actual hardware first)
python tools/build.py --board esp32-s3-devkitc-1-v1-1-n16r8 --psram on
python tools/build.py --board esp32-p4-function-ev-board-v1-5-2 --psram off
```

List available modules and resolve an optional feature configuration before compiling:

```sh
python tools/build.py --list-features
python tools/build.py --list-drivers
python tools/build.py --list-presets
python tools/build.py --list-configurations
python tools/build.py --configuration s3-minimal --validate
python tools/build.py --board generic-esp32s3 --feature tool-console,reference-tools --validate
```

### 3. Compose firmware for a use case

These examples select software capabilities, not automatic peripheral initialization. Replace the board and memory selection to match actual hardware.

| Use case | Example |
| --- | --- |
| Headless reference tools | `python tools/build.py --board generic-esp32s3 --feature tool-console,reference-tools` |
| Flash storage and diagnostics | `python tools/build.py --board generic-esp32p4 --driver storage-flash --feature serial-console,diagnostics` |
| S3 native Wi-Fi station | `python tools/build.py --board generic-esp32s3 --driver wifi-native` |
| P4 native Ethernet | `python tools/build.py --board esp32-p4-function-ev-board-v1-5-2 --driver ethernet-native` |
| Optional HTTPS panel on S3 | `python tools/build.py --board generic-esp32s3 --driver wifi-native --feature web-panel,serial-console,system-info,system-diagnostics` |
| Headless automation | `python tools/build.py --board generic-esp32p4 --feature automation-reference,automation-persistence,tool-console` |
| OTA management and local storage | `python tools/build.py --board generic-esp32s3 --feature ota-console,ota-local --driver storage-flash` |

The resolver pulls in required dependencies; it also rejects incompatible selections. The minimal preset includes no general optional modules. The diagnostics preset adds diagnostics and the software loopback driver. Both board-specific and generic-configurable modes include only selected and required modules; generic-configurable does not mean all drivers or unrestricted runtime pin assignment.

For display builds add the appropriate display driver (such as `lcd-spi`, `lcd-rgb` or `lcd-dsi`), `ui-render`, optional `ui-input` and board-specific input providers. Use a verified display binding and the matching memory requirements. See [display and input integration](docs/stage-5.md) and [tool/UI integration](docs/stage-6.md).

Save a configuration for repeatable builds:

```sh
python tools/build.py --board generic-esp32s3 --feature tool-console,reference-tools --validate --save-profile my-build.json
python tools/build.py --profile my-build.json
python tools/build.py --profile my-build.json --size
python tools/build.py --profile my-build.json --print-build-dir
```

Profiles contain selections, not credentials, serial ports or signing keys. Listing and validation do not require ESP-IDF. The generated native build directory contains isolated SDK configuration, board/module metadata, firmware binaries and ELF, bootloader, partition table, flasher arguments and an artifact report with sizes and SHA-256 digests.

Named firmware configurations are maintained in `profiles/firmware-configurations.json` as an array of standalone build profile objects. Select a configuration with `--configuration ID` or copy its object directly into an individual profile. `build-profile.json` preserves the selected object, including its ID, while the board JSON remains hardware-only. See [Stage 11](docs/stage-11.md).

For on-device text entry, add `ui-keyboard` to the firmware configuration's features array (not the board profile). Only verified display and input providers are used; no keyboard code is linked by default. With `reference-tools`, a display owner build (without serial-console) can open the existing Wait milliseconds tool and choose INPUT to demonstrate the digits-only keyboard. This does not add a standalone keyboard tool. See the [keyboard integration guide](docs/stage-11.md).

### 4. Flash and monitor

Only flash a board after confirming actual chip revision, flash size/mode, PSRAM technology/capacity, serial routing and pin assignments against the chosen profile. Back up existing firmware/data as appropriate, and verify the partition layout, particularly when enabling internal FAT storage or OTA. Generic profiles are not proof of compatibility.

Use the same saved build selection to flash and monitor (replace COM5 with the actual port, such as /dev/ttyUSB0 on Linux):

```sh
python tools/build.py --profile my-build.json --flash --port COM5
python tools/build.py --profile my-build.json --monitor --port COM5
```

Flashing is always explicit and includes the native partition table; it is not triggered by an ordinary build. With the optional serial console selected, commands such as `help`, `status`, `memory`, `capabilities`, `managers` and `resources` provide local inspection over the primary SDK console. See [settings and console](docs/config-console.md).

### Native ESP-IDF alternative

The frontend is optional. Direct native builds use the same resolver:

```sh
idf.py -B build/direct-s3-f4r0 -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MEMORY=f4r0 build
idf.py -B build/direct-p4-f4r0 -DIDF_TARGET=esp32p4 -DESPGENERIC_BOARD=generic-esp32p4 -DESPGENERIC_MEMORY=f4r0 build
```

Native CMake selections include `ESPGENERIC_MODE`, `ESPGENERIC_PRESET`, `ESPGENERIC_FEATURES`, `ESPGENERIC_DRIVERS` and `ESPGENERIC_EXCLUDE`. Use a fresh build directory whenever the board, memory or composition changes. The frontend manages that isolation automatically.

See the full [build utility guide](docs/build-utility.md) and [composition options](docs/build-composition.md).

## Management, automation and firmware distribution

The optional HTTPS web panel is served directly by the device, without external assets or a separate application server. It requires explicit local provisioning, caller-provided TLS identity and an already-ready connection. Plain HTTP is limited to a health endpoint. No default credential, listener, unrestricted remote execution or filesystem interface is enabled. Automation rules are disabled globally by default and use existing tool admission and lifecycle policies.

OTA is also an explicit selection. The optional `ota-single` strategy adds an independent factory recovery image and a single 3 MiB application slot; see the Stage 10 guide for separate initial provisioning and current limitations. Ordinary OTA remains A/B. Provision the initial compatible A/B flash layout, P-256 public trust anchor and canonical release version before deploying signed updates. Each subsequent image must have a strictly newer version, matching board/target/memory/layout/module composition, a valid signed manifest and SHA-256 image digest. This is a running-image version policy, not hardware eFuse anti-rollback. OTA does not automatically repartition existing firmware.

Select `firmware-update` with either `ota-https,ota-activation` (A/B) or `ota-single` (independent recovery) for the optional physical-console firmware tool. Set an HTTPS release directory with `firmware source set https://example.org/releases/device`, provision the release-server CA during the build, and use `firmware check` to authenticate the manifest without downloading or installing the image. The saved URL is not a trust anchor; the existing compiled P-256 signing key and exact compatibility identity remain mandatory. See [Stage 10](docs/stage-10.md) for commands and single-slot limitations. For one-step updates use `firmware update confirm` (the provisioned strategy) or the matching explicit strategy command; optionally enable bounded automatic trial health with `firmware health auto on`. For single-slot HTTPS-to-SD updates, select `firmware-sd` with exactly one dedicated, board-verified SDSPI or SDMMC provider. The application stages and rereads the signed release on SD; the independent recovery verifies, backs up and installs it after explicit activation. Paired recovery ABI 0.0.2 rotates two verified backup slots and restores the exact checkpoint-authorized backup following an interrupted installation or failed trial. Earlier SD recovery retains manual backup and restoration until the matching factory is provisioned. For direct HTTPS self-overwrite without SD, opt into `firmware-recovery-https` (at least 8 MiB flash; S3 native Wi-Fi or verified P4 native Ethernet) and provision its separate recovery layout. Use `firmware update confirm` (or `firmware update single confirm`) after configuring its recovery uplink and release trust. `firmware status` and `firmware method` report the available method, provisioning, and trial policy. It pre-verifies the complete image before erase; unlike A/B or SD backup, it cannot roll back the old image after erase.


After building an appropriately configured release, generate its signed distribution pair offline with OpenSSL installed:

```sh
python -m tools.ota_manifest release --build PATH_TO_BUILD --key PRIVATE.pem --output NEW_RELEASE_DIRECTORY
```

The tool verifies the artifacts and matching trust key, then creates `firmware.bin` and `firmware.manifest`. Keep the private key off the device and out of source control. Distribute the pair over HTTPS or local storage. Activation, trial acceptance/rejection and restart require explicit trusted approval; the optional web panel exposes status only, not remote firmware uploads or reboot approval. Firmware with changed composition requires ordinary provisioning rather than bypassing compatibility checks.

See [system services and management](docs/stage-8.md), [automation](docs/stage-9.md) and [OTA and firmware distribution](docs/stage-10.md) for detailed provisioning and integration.

## Repository layout

| Path | Contents |
| --- | --- |
| `main/` | Native application entry point and cooperative runtime integration |
| `components/` | Core, functional managers, shared contracts and most native providers |
| `optional_components/` | Separately isolated ESP-Hosted Wi-Fi provider |
| `boards/` | Generic and exact reference board profiles |
| `features/`, `drivers/` | Feature and driver manifests, dependencies, target constraints |
| `profiles/` | Build presets, examples, CI case catalog and measured budget limits |
| `schemas/` | Versioned host-side configuration schemas |
| `tools/` | Board/composition resolver, build helper, CI planning, verification and OTA signing tools |
| `tests/` | Host regression tests, native API stubs and synthetic fixtures |
| `docs/` | Architecture, integration contracts, stage history and validation notes |
| `.github/workflows/` | Native S3/P4 CI |

## Validation and resource budgets

Native CI uses the pinned SDK for both architectures and checks actual linked components and ELF symbols, binary/partition integrity, flash layout, artifact digests and independent linked-size limits. All optional modules have native coverage. The full catalog currently contains **253 native configurations**; Fast CI intentionally avoids rebuilding every configuration on every change.

| CI mode | Coverage |
| --- | --- |
| Fast (default push/PR) | Ten representative builds across both targets, plus affected compositions on automatic runs |
| Targeted (manual) | Fast baseline plus selected subsystem groups |
| Full (manual or structural fallback) | All 253 current native configurations; clean uncached native builds |

All modes run the complete host suite. A green Fast CI run confirms the selected subset; it does not imply every native configuration was rebuilt in that run.

```sh
# Host regression suite (requires host C/C++ tools; some tests also use Node.js/OpenSSL)
python -m unittest discover -s tests -v

# Inspect CI selection without compiling
python -m tools.ci_matrix --mode fast
python -m tools.ci_matrix --mode targeted --groups management,automation,ota
python -m tools.ci_matrix --mode full
```

The [budget catalog](profiles/stage-0-budgets.json) retains measured references and per-case binary/image/DIRAM ceilings. Runtime free heap, peak stack, display DMA memory, power consumption and actual peripheral behavior must be measured separately. Minimal, headless, no-PSRAM builds remain first-class configurations, rather than stripped-down versions of a mandatory full UI firmware.

Before deployment, qualify the actual hardware: boot and console routing, flash/PSRAM, electrical and peripheral operation, network/TLS, sleep/wake and power, runtime heap/stack high-water marks and OTA interruption/trial rollback. Synthetic fixtures and native CI are not physical certification.

See [CI validation strategy](docs/ci-validation.md) and the [hardware qualification checklist](docs/stage-0-validation.md).

## Implementation reference

The detailed implementation history and API contracts remain available in the stage documents.

| Area | Documentation |
| --- | --- |
| Foundation | [Stage 0](docs/stage-0.md) / [validation](docs/stage-0-validation.md) |
| Hardware abstraction | [Stage 1](docs/stage-1.md) / [validation](docs/stage-1-validation.md) |
| Storage and persistence | [Stage 2](docs/stage-2.md) / [validation](docs/stage-2-validation.md) |
| Connectivity | [Stage 3](docs/stage-3.md) / [validation](docs/stage-3-validation.md) |
| Power and battery | [Stage 4](docs/stage-4.md) |
| Display, touch and input | [Stage 5](docs/stage-5.md) |
| Tool, UI and add-on framework | [Stage 6](docs/stage-6.md) |
| Peripheral and sensor drivers | [Stage 7](docs/stage-7.md) |
| System services and management | [Stage 8](docs/stage-8.md) |
| Automation and scheduling | [Stage 9](docs/stage-9.md) |
| OTA and firmware distribution | [Stage 10](docs/stage-10.md) |
| Firmware configurations and universal keyboard | [Stage 11](docs/stage-11.md) |

Development branch: `main`. No license has been selected yet.
