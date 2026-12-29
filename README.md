# ESPGeneric

A unified, modular firmware platform for ESP32 devices, built with native ESP-IDF in C/C++.

The same source tree supports separate ESP32-S3 and ESP32-P4 firmware builds. Board profiles, hardware abstraction, compile-time feature selection and runtime service ownership will let each board use only the functionality it needs.

## Status

**Stage 0 foundation complete (0Aâ€“0X); Stage 1 hardware abstraction complete (1Aâ€“1X); Stage 2 storage services complete (2Aâ€“2X); Stage 3 connectivity and network management complete (3A-3X); Stage 4 power, sleep and battery management software complete (4A-4X); Stage 5 display, touch and input abstraction software complete (5A-5X).** Shared native runtime with board and feature selection, dependency-ordered managers, bounded events, static resource ownership, capability masks, native heap diagnostics, versioned isolated NVS settings and an opt-in local serial console. Default minimal builds exclude optional diagnostics, loopback and console. Generic routing is unverified; no real peripherals or optional radios are initialized. Version 2 profiles can declare logical hardware devices and native controller bindings, checked entirely on the host. Existing v1 profiles remain compatible. The common hardware driver contract provides atomic claims, explicit rollback and exclusive/shared-bus ownership without default peripheral activation. An opt-in native logical GPIO driver supports verified board devices without raw-pin access or background tasks. An opt-in native I2C master provides shared board-approved buses, device registration and bounded synchronous transfers; no automatic scanning or bus activation. An opt-in native SPI master provides shared buses, exclusive hardware chip selects, bounded transfers and explicit timeout recovery without DMA. An opt-in native UART transport adds exclusive logical HP UART ports, bounded partial I/O, nonblocking FIFO writes and console protection. Two schematic-reviewed reference profiles now cover ESP32-S3-DevKitC-1 v1.1 N16R8 and ESP32-P4-Function-EV-Board v1.5.2, with explicit capability and diagnostic reporting. Stage 1 closure adds cross-driver ownership regression tests, tighter integration size gates and an explicit native S3 reference PSRAM build. The optional storage service adds a two-volume bounded lifecycle, provider contract, four shared file/directory handles, streamed filesystem operations and volume-relative path policy, without automatically mounting media. Optional `storage-flash` adds a dedicated 1 MiB internal data partition, native FatFs and wear levelling only when selected; formatting requires explicit confirmation. Optional `storage-sdspi` uses native SD over SPI with exclusive resource ownership, shared bounded FatFs operations and explicit board-declared wiring; no automatic mount or SD formatting. Optional `storage-sdmmc` supports board-declared 1-bit and 4-bit native SD on S3/P4, shares the removable-media adapter with SDSPI, and requires explicit mount. At most two storage providers can be selected; four shared owner-bound handles, snapshot enumeration and best-effort volume events use the existing core event bus. Bounded versioned CRC-checked persistence records and opt-in read-only serial storage diagnostics provide reusable application persistence and status without extra tasks. Stage 2 closure hardens native fault isolation and teardown, partition verification and measured storage-size gates. Stage 3Aâ€“3C adds the optional central connection manager with owner bitmasks, OFF/AUTO/ON policy, symmetric coexistence permissions, aggregate admission, generation-checked state reports and retained cleanup failures. The manager-only build includes no physical network/radio provider, native networking stack, automatic activation or credential storage. Stage 3Dâ€“3F adds opt-in `network` with lazy native ESP-NETIF/lwIP, three interfaces, DHCP/static configuration, owner-task event coalescing and separate preferred/observed route status. No provider starts at boot; once explicitly initialized, the native SDK IP stack remains until reboot. Stage 3Gâ€“3I adds an opt-in S3-only native Wi-Fi station provider with explicit ownership, RAM-only credentials, bounded connection deadlines, on-demand scanning and RSSI diagnostics; no automatic radio activity or P4 native Wi-Fi. Stage 3Jâ€“3L adds opt-in secure S3 SoftAP, AP-first STA/AP coexistence on a shared radio, and caller-owned volatile connection profiles with DHCP or static IPv4. Encrypted credential persistence is deferred pending key provisioning. Stage 3M-3O adds opt-in P4 native IP101 Ethernet and S3/P4 SPI W5500 Ethernet; one logical provider, verified board routing, exclusive resource ownership, DHCP and shared network event handling. Stage 3P-3R adds opt-in P4 C6 companion station Wi-Fi using pinned ESP-Hosted and Wi-Fi Remote, with explicit activation and failure quarantine. Stage 3S-3U adds opt-in native S3 NimBLE passive scanning and nonconnectable advertising,
central radio coexistence admission and read-only connectivity diagnostics on S3/P4. No automatic BLE activation,
GATT, pairing or companion BLE. Stage 3 closure hardens scan lease revocation, route withdrawal and shared-radio fault isolation, establishes measured connectivity budgets and adds a four-provider S3 composition gate. Physical qualification is pending. Stage 4A-4C adds an opt-in central Power Manager policy: a single Power Saving ON/OFF preference, temporary owner-based Performance requests, independent sleep inhibitors and idle tracking. Stage 4D-4F adds opt-in native DFS and two shared SDK power locks. Stage 4G-4I adds explicit guarded light/deep sleep, bounded timer and verified RTC input wake, and wake reporting. Stage 4J-4L adds conservative explicit sleep admission across connectivity, networks, storage and peripheral resource claims; no forced teardown or reconnect. Uncoordinated or PSRAM compositions remain excluded. Stage 4M-4O adds optional, on-demand battery/source observations and calibrated board-declared ADC sensing with voltage thresholds; no battery hardware is assumed. Stage 4P-4R adds a cooperative idle boundary with Power Saving-only guarded automatic light sleep and bounded deadline-aware timer wake; Stage 4S-4U adds compact boot-local sleep diagnostics, last wake/result and saturating attempt/resume counters, an eight-byte backward-reading settings record for Power Saving ON/OFF, optional console provisioning and an opt-in boot-only idle runtime using the existing main task. Stage 4 closure hardens lifecycle cleanup and clock/deadline edge cases, captures measured size references and adds real S3/P4 PSRAM power composition gates. Physical power/current and wake qualification remains pending. No automatic deep sleep. Stage 5A-5C adds independent opt-in display, touch and input foundations. Display and touch have immutable provider contracts, explicit activation and checked logical geometry; input has eight compact events and latest-motion coalescing. Stage 5D-5F adds opt-in dedicated native SPI/QSPI LCD transport, bounded 1 KiB DMA tiles allocated only on explicit start, ST7789/ST7735/ILI9341 SPI panel providers, and an explicit board-scripted QSPI DCS framing option. No automatic panel start, full framebuffer, touch driver, PSRAM requirement or UI framework is introduced. Stage 5G-5I adds separately selectable allocation-free partial rendering, basic filled/outline rectangles and fixed bitmap text, plus a verified-board SSD1306 128x64 I2C OLED provider with a 1 KiB active-only page shadow. Stage 5J-5L adds opt-in native RGB parallel on S3/P4 and MIPI DSI on P4, with board-verified timing, explicit one-frame PSRAM budgets, atomic resource claims and no additional application task. Stage 5M-5O adds opt-in native FT6x36/GT911 capacitive and XPT2046 resistive touch, board-calibrated single-contact coordinates and bounded synchronous sampling on existing I2C/SPI drivers. Stage 5P-5R adds optional cooperative GPIO buttons, rotary quadrature decoding and primary-contact touch gestures, preserving the eight-event input queue and retaining blocked edges. Stage 5S-5U adds optional native PWM backlight, explicit display/touch standby coordination under the existing Power Manager, and independent eight-byte persistent presentation preferences. Stage 5 closure hardens peer faults and gesture restart, establishes measured display/input size references and adds full S3 RGB / P4 MIPI DSI PSRAM presentation composition gates. Physical display/input and wake qualification remains pending. Stage 6A-6C adds the independently selectable headless Tool Manager, immutable catalog, capability-aware availability and a 24-ID shared owner capacity; Stage 6Dâ€“6F adds bounded cooperative start/step/stop, one foreground and optional background slot, per-slot scoped cleanup and sleep admission without new tasks; Stage 6G-6I adds typed invocation, headless console and scalar results; 6J-6L adds optional UI navigation and adaptive layout; 6M-6O routes existing physical input and gestures. Stage 6P-6R adds optional responsive packet rendering, focus/status invalidation, and an owner-task presentation/input loop without a framebuffer, new task or PSRAM requirement. Stage 6S-6U adds compile-time add-on bundles, persisted enablement/grid preferences and optional headless-friendly reference tools with explicit serial/UI invocation. PlatformIO and Arduino are not required.

See [Stage 1 validation and hardware qualification](docs/stage-1-validation.md), [reference boards](docs/reference-boards.md), [board profiles](docs/board-profiles.md) and [Stage 1 board bindings](docs/stage-1.md).

## Build

Use **ESP-IDF v5.5.2**, with the toolchains for both targets installed, and activate its environment before building. See [Espressif's setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/get-started/index.html).

From the repository root, start the interactive build selector or build a known board directly:

```sh
python tools/build.py
python tools/build.py --list-boards
python tools/build.py --board generic-esp32s3
python tools/build.py --board generic-esp32p4
python tools/build.py --board generic-esp32s3 --memory f8r8-octal --mode generic-configurable --driver diagnostic-loopback
```

The default selection is minimal; the mode does not implicitly enable drivers. Listing, validation and saving profiles need only Python, not an activated SDK. See [build utility](docs/build-utility.md) for actions and reusable profiles.

Native ESP-IDF examples (still supported):

```sh
idf.py -B build/generic-esp32s3/f4r0 -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MEMORY=f4r0 build
idf.py -B build/generic-esp32p4/f4r0 -DIDF_TARGET=esp32p4 -DESPGENERIC_BOARD=generic-esp32p4 -DESPGENERIC_MEMORY=f4r0 build
idf.py -B build/generic-esp32s3/f8r8-octal -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MEMORY=f8r8-octal build
```

Target-only selection maps to the corresponding generic board and default memory variant. Always use a fresh build directory for a different board, memory or feature configuration (including builds from earlier stages). Generated SDK configuration lives in that build directory. The build rejects board-target mismatches and changed profile identities. The frontend automatically selects an isolated output directory from the full composition fingerprint.

**Physical compatibility is not established by a successful build.** Generic profiles use DIO flash and unverified routing, with conservative PSRAM options for explicitly selected compatible hardware. Verify actual flash mode/size, PSRAM technology/capacity, console routing, chip revision and board wiring before flashing. F4R0 disables PSRAM use; it does not assert physical absence. GPIO assignment is denied by default.

List the optional modules and presets:

```sh
python tools/build.py --list-features
python tools/build.py --list-drivers
python tools/build.py --list-presets
```

Select additional drivers at native build time, for example:

```sh
idf.py -B build/generic-esp32s3/f4r0/diagnostics -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MODE=generic-configurable -DESPGENERIC_DRIVERS=diagnostic-loopback build
```

The dependency resolver automatically includes the diagnostics feature. Build options also include `ESPGENERIC_PRESET` (`minimal` or `diagnostics`), `ESPGENERIC_FEATURES`, and `ESPGENERIC_EXCLUDE` (comma-separated module IDs). See [firmware composition](docs/build-composition.md).

CI uses fast native builds on every check-in (10 representative S3/P4 cases plus affected configurations), targeted subsystem builds on demand, and full regression at stage closure/releases. All modes run the complete host suite and share the same native composition, ELF, partition/flash, digest and size checks. All 203 historical native cases remain available. See [CI validation modes](docs/ci-validation.md).

## Design

- [Architecture and engineering rules](docs/architecture.md)
- [Board profiles](docs/board-profiles.md)
- [Build composition](docs/build-composition.md)
- [Build utility](docs/build-utility.md)
- [Core runtime](docs/core-runtime.md)
- [Resources and capabilities](docs/resources-capabilities.md)
- [Core settings and serial console](docs/config-console.md)
- [Stage 0 implementation roadmap and closure](docs/stage-0.md)
- [Stage 0 validation and hardware qualification](docs/stage-0-validation.md)
- [Stage 1 hardware abstraction and closure](docs/stage-1.md)
- [Stage 1 validation and hardware qualification](docs/stage-1-validation.md)
- [Stage 2 storage services roadmap and closure](docs/stage-2.md)
- [Stage 2 validation and hardware qualification](docs/stage-2-validation.md)
- [Stage 3 connectivity roadmap and closure](docs/stage-3.md)
- [Stage 3 validation, measured budgets and hardware qualification](docs/stage-3-validation.md)
- [Stage 4 power management and validation](docs/stage-4.md)
- [Stage 5 display, touch and input](docs/stage-5.md)
- [Stage 6 tool framework and UI](docs/stage-6.md)

The current branch is `main`. No license has been selected yet.

Stage 6 (6A–6X) completes the optional tool/add-on and headless/UI framework. See [Stage 6](docs/stage-6.md) for lifecycle guarantees, measured regression budgets and validation scope.

Stage 7A-7C adds the independent peripheral-manager feature, immutable board catalog membership, explicit session lifecycle and fixed-point measurements with cooperative conversion deadlines. No physical sensor is activated by default. See [Stage 7](docs/stage-7.md).

Stage 7D-7F adds optional ADC1 calibrated sampling, isolated native PWM slots and gated PCNT measurements, including battery ADC and backlight coexistence safeguards.

Stage 7G-7I adds optional SHT31, BME280 and BH1750 environmental sensors with fixed-point measurements, on-demand conversions and shared native I2C transport.

Stage 7J-7L adds coherent XYZ motion observations, optional LIS3DH and MPU6050 native I2C providers, and bounded caller-driven motion-change reporting.

Stage 7M-7O adds optional INA219 electrical monitoring, permission-scoped MCP23017 GPIO expansion and dedicated open-drain 1-Wire with DS18B20 temperature sensing.

Stage 7P-7R adds optional DS3231 read-only UTC calendar access and bounded RX-only NMEA GNSS with explicit fresh position/time snapshots and session-based UART ownership.

Stage 7S-7U adds opt-in peripheral power admission, read-only diagnostics and bounded foreground reference tools integrated with the existing Tool/Add-on Managers.

Stage 7V-7X completes peripheral lifecycle/fault validation, measured S3/P4 regression fences and independent headless/status-only and battery/backlight coexistence build coverage. Physical board qualification remains separate.

Stage 8A-8C adds the independent management foundation with immutable operation metadata, one bounded owner-task request, local read/write group policy and fail-closed remote admission. See [Stage 8](docs/stage-8.md).

Stage 8D-8F adds independent system information, runtime diagnostics and explicit UTC time handling with optional RTC/GNSS observations and one-shot native SNTP. No background clock synchronization or mandatory network or hardware provider.

Stage 8G-8I adds opt-in `management-config` for read-only core settings snapshots and explicit policy-gated, compare-before-save persistence using the existing NVS record. Optional `management-local` adds bounded read-only management commands to the existing serial console; headless builds need no display, new task or network. Existing staged configuration commands and safe-boot recovery remain unchanged.

Stage 8J-8L adds optional `management-api` bounded v1 frames and `management-auth` with native SHA-256 verification, a single locally provisioned credential, persistent remote group permissions and explicit revoke. No plaintext remote access, default credential, listener or session table; protected transport and onboarding frontend follow in later stages.

Stage 8M-8O adds opt-in native `management-http` (fixed health only on plaintext) and `management-https` (authenticated binary API over caller-provisioned TLS), with one native client, bounded owner handoff, explicit already-ready connection lease and optional shared no-sleep hold. No server task or port at boot, no automatic radio activation, and no mandatory display or PSRAM.

Stage 8P-8R adds optional `web-panel`: one embedded HTTPS read-only browser page, existing authenticated binary API, explicit trusted start, and physical local provisioning/start/stop when serial-console is separately selected. TLS identity is caller-provided or staged in RAM; an already-ready link is required. No default listener, external web assets or display dependency.

Stage 8S-8U adds independent `management-tools` and `management-storage` adapters: explicitly authorized synchronous uptime/free-heap reference tools and read-only volume health, exposed through the same optional HTTPS Web Panel. No arbitrary remote execution, file access, new task or default write grant.

Stage 8V-8X closes management failure paths, pins 42 measured S3/P4 native size regression fences, and adds four local-only/native-network panel compositions. The minimal/default firmware is unchanged; physical TLS, network and runtime heap qualification remain separate. See [Stage 8 closure](docs/stage-8.md).

Stage 9A-9C adds an opt-in headless automation catalog, eight fixed rule slots, typed configuration and a cooperative explicit-deadline scheduler. Global automation defaults OFF; the foundation does not invoke tools or create tasks, timers or queues. See [Stage 9](docs/stage-9.md).

Stage 9D-9F adds cooperative startup-grace, delayed, fixed-delay interval and UTC weekday/minute calendar policies to the same optional manager. No new task, timer, mandatory clock provider or unattended tool dispatch.

Stage 9G-9I adds owner-task automation-to-tool admission via the existing background slot, finite cooperative timeouts, exact-token cancellation, per-rule scalar results and fail-closed cleanup quarantine. No foreground preemption or new execution task.

Stage 9J-9L adds bounded Event Manager triggers, source/detail filters, signed value comparisons, capability-readiness conditions and coalescing/cooldown. One shared subscription only when event rules exist; no secondary event queue or hardware dependency.

Stage 9M-9O adds optional `automation-persistence`: versioned CRC-checked NVS definitions and enablement, explicit compare-before-save, safe inert restoration and no runtime checkpoint writes. No filesystem, PSRAM or additional task.

Stage 9P-9R adds optional `automation-dispatch`: cooperative normal-boot execution in the existing owner task, merged tool/automation wake deadlines and deadline-aware automatic light sleep on coordinated headless compositions. No new task, timer, queue or mandatory power/clock dependency.

Stage 9S-9U adds optional `automation-management` and `automation-reference`: bounded trusted-local rule configuration, status, manual invocation, explicit save, serial commands and disabled reference templates. Remote privileges, default compositions, and the existing persistence format remain unchanged.

Stage 9V-9X closes automation edge cases, corrects cooperative serial linkage verification, and adds 22 measured S3/P4 memory regression fences without loosening existing limits. All 227 native build cases remain available; the closing Fast CI run verifies affected cases. Hardware qualification remains separate. See [Stage 9 closure](docs/stage-9.md).

Stage 10A-10C adds optional read-only OTA discovery and compatible dual-slot provisioning for S3/P4 with unchanged default flash layouts, no mandatory storage or network, and no firmware writing yet. See [Stage 10](docs/stage-10.md).

Stage 10D-10F adds trusted owner-task native OTA streaming, 4 KiB maximum borrowed chunks, exact-token progress and cancellation, native image/length verification, and fail-closed cleanup. Verified images remain staged; no activation or remote transfer interface yet.

Stage 10G-10I adds mandatory signed 148-byte OTA metadata within the optional OTA feature, a provisioned P-256 public anchor, exact compatibility and strictly newer release versions, full-stream SHA-256 and staged native version verification. Offline signing uses OpenSSL; no default trust key, unsigned fallback, activation or transport. See [Stage 10](docs/stage-10.md).

Stage 10J-10L adds optional ota-https: explicit HTTPS release download over an already-ready Connection Manager uplink, caller-provisioned CA, fixed signed manifest, 1 KiB borrowed streaming buffer and fail-closed lease/OTA cleanup. No radio auto-start, background download, route change or activation. See [Stage 10](docs/stage-10.md).

Stage 10M-10O adds optional ota-stream and ota-local for trusted local source callbacks and signed offline firmware installation through the existing Storage Manager. Read-only mounted FAT/SD files, a 1 KiB caller-owned buffer, exact size/EOF checks and fail-closed token/handle cleanup; no automatic mount, file mutation, network, or activation. See [Stage 10](docs/stage-10.md).

Stage 10P-10R adds optional ota-activation: rehash staged flash before native boot selection, explicit healthy trial acceptance or rejection, native unconfirmed-reset rollback, and optional Power Manager NO_SLEEP ownership. No automatic confirmation or abrupt restart. See [Stage 10](docs/stage-10.md).

Stage 10S-10U adds optional ota-management and ota-console, local explicit approval, trial decisions and controlled restart, a read-only status view when composed with the existing HTTPS web panel, and offline signed release-pair distribution. No remote OTA mutation, autonomous download or reboot. See [Stage 10](docs/stage-10.md).

Stage 10V-10X closes the planned OTA implementation with fail-closed native slot drift and no-token source cleanup reporting, 22 measured OTA size regression fences, and two headless all-source plus power composition gates. Existing non-OTA limits and all 249 prior build identities remain available (251 total). Closing Fast CI and physical hardware qualification are separate. See [Stage 10 closure](docs/stage-10.md).
