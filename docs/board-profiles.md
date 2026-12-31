# Board profile design (Stage 0D–0F, 1A–1C)

Every registered board is described by a `boards/**/board.json` file conforming to `schemas/board-v1.schema.json` or `schemas/board-v2.schema.json`. The standard-library Python validator enforces the structural schema plus semantic constraints (unique IDs, target GPIO numbering, memory mode/capacity, default variant, no GPIO conflict, no target mismatch). No external JSON parser is needed on the device.

Processor capability flags and GPIO mask come from the selected ESP-IDF SoC headers. The host validator mirrors only the necessary target constraints; these are silicon constraints, never a board pinout. Native radio support is distinct from compiled services and wireless readiness.

Board configuration declares a profile identity, target, native radio presence, routing confidence, explicitly reserved and assignable GPIOs, required driver IDs, initialization policy and supported memory variants. Generic profiles have empty GPIO allowlists, no required device drivers and a no-op initialization hook. Required drivers are validated and automatically included by the composition resolver; unknown driver IDs and incompatible requirements are rejected. Specialized init remains unsupported. An unverified routing profile may not allow GPIO assignment. A verified profile must explicitly list safe assignable pins; reserved pins cannot appear there.

The Guition bring-up profile selects `"primary_console": "usb-serial-jtag"` for all its variants. This opt-in setting is limited to unverified v2 P4 profiles. Verified v2 boards retain the UART requirement.

For verified P4 SDMMC slot 0 only, the optional interface field `"io_ldo": 4` requests a fixed 3300 mV rail. The storage driver claims LDO4 alongside the slot and pins, powers it before host initialization, and releases it after slot and GPIO cleanup. Omitting the field retains the fixed external supply behavior. DSI may independently claim LDO3. The physical Guition profile declares neither supply.

For paired `storage-sdmmc` and `wifi-hosted`, the verified board must bind one SD memory device to slot 0 and declare `"companion": "esp32c6-sdio-slot1"`. Reserve GPIOs 14–19 and 54 for the C6. Slot 1 is never a second storage interface on this board. The [shared lifecycle](stage-12.md#12m12o--shared-sdmmc-controller) is compiled only when both drivers are selected.

## Reference profiles

| Board | Memory variants |
|---|---|
| generic-esp32s3 | f4r0, f8r0, f4r2-quad, f8r8-octal, f16r8-octal |
| generic-esp32p4 | f4r0, f16r0, f16r16-hex, f16r32-hex |

The F/R convention denotes configured flash/PSRAM MiB; R0 means PSRAM is disabled, not necessarily physically absent. The selection is an explicit build-time declaration, not a probe. Only DIO flash and the listed PSRAM combinations are supported in these provisional profiles. For PSRAM variants use the declared SDK mode (quad, octal or HEX), boot initialization and conservative clock setting (S3 40 MHz, P4 80 MHz). These values are compile baselines and must be checked against actual modules and chip revisions. Memory capacity is expected configuration, not a measured runtime value.

## Build flow

CMake invokes the resolver before the ESP-IDF project, selects target-specific SDK defaults, generates a board-specific defaults file, and selects the PSRAM SDK component only when requested. The immutable generated C header is compiled into the board component with compile-time configuration checks. The JSON selection manifest is a host artifact, not bundled in firmware. A fingerprint protects each build directory from profile or variant changes; use a fresh build directory when changing either. The SDKCONFIG is isolated within its build directory.

The board component exposes immutable metadata, safe pin eligibility checks and a metadata-only initialization contract. The platform component exposes target, CPU architecture and silicon capability flags. Neither initializes hardware. Physical board profiles, real peripheral drivers, actual PSRAM detection and configurable GPIO remain later work. Optional component linkage is now handled by the build composition resolver.

Host validation: `python -m unittest discover -s tests -v`.

### Optional P4 silicon revision family (Stage 12)

A P4 v2 memory variant can declare `p4_revision_family`: `rev0-1` (SDK range v0.1–v1.99) or `rev3` (v3.0–v3.99). ESP-IDF v5.5.2 cannot produce one image for both families. The resolver emits the selected SDK revision switches and a compile-time range check. The choice is part of the existing board fingerprint and isolated build directory. Variants without this optional field keep exactly their previous settings; S3 and v1 profiles reject it. The actual silicon must be identified before selecting a family. No runtime auto-detection or additional allocation is introduced.

## Version 2 logical hardware bindings

V2 extends v1 with exact manufacturer/model/revision identity, a routing-reference string, input-only GPIOs, and named interfaces/devices. A profile author must verify the actual schematic, module, flash/PSRAM pins, boot straps, console and electrical constraints. A routing-reference string records the source; the software cannot independently prove wiring safety.

- Each interface has a logical ID, kind, native controller instance, named signals and rate (Hz, or baud for UART). I2C uses SDA/SCL; SPI uses SCLK and optional MOSI/MISO; UART uses optional TX/RX. At least one data signal is required for SPI and UART.
- Each device has a unique logical ID, driver ID and kind. GPIO devices describe direction, physical initial level, pull and polarity; I2C devices describe interface/address; SPI devices describe interface, CS, mode, maximum clock and CS polarity; UART devices identify the interface.
- At most 32 interfaces and 32 devices per profile. Pins, logical IDs and controller instances cannot collide. I2C addresses may repeat only on different buses; UART is point-to-point. Input-only pins cannot drive outputs.
- Conservative native controller allowlists (ESP-IDF v5.5.2): S3/P4 HP I2C 0–1 and general-purpose SPI hosts 1–2; S3 UART 1–2 and P4 HP UART 1–4. UART0 and flash SPI are reserved; low-power controllers are out of scope. Verified v2 profiles reserve default SDK UART and USB Serial/JTAG GPIO alternatives and require the default UART console configuration.
- Device driver IDs must exist for the target in the module catalog and explicitly declare support for the device binding kind. Metadata alone never selects a driver; existing explicit or mandatory build selections still determine linkage.
- Unverified profiles cannot declare physical bindings. Existing v1 profiles retain their original fingerprints and no controller allowlists or logical binding tables.

The host emits sorted immutable C tables, controller masks and input-only pin masks. Empty tables are not emitted. The board API supports read-only enumeration and lookup by logical ID, controller permission masks and output-pin eligibility. No driver or GPIO is initialized by the board binding layer. Resource policy consumes controller masks; board capability declarations are distinct from compiled and ready providers. Selection JSON and identity/reference text are not embedded by this binding layer.

See [Stage 1](stage-1.md) for current scope and validation.

For a physical GPIO device, specify `"driver": "gpio"` and include this driver explicitly or in required_drivers. The API takes a logical device ID, never a raw pin. Initial is the physical output level, while read/write use logical active/inactive with active_low. The board routing reference and verified flag are author declarations, not proof of electrical safety.

For I2C, the verified interface's `rate` applies to its devices (up to 400 kHz); use an unshifted 7-bit address in the existing 0x08–0x77 range. The native transport expects external pull-ups appropriate to both bus voltage and rate, as documented by board qualification. Neither binding generation nor selecting the module scans or configures a bus.

For SPI, use verified general-purpose host 1 or 2, SCLK and MOSI and/or MISO. Each device declares its exclusive CS, mode 0–3, polarity and maximum clock at or below the interface rate. The optional native transport checks the achieved SDK frequency against the device maximum and limits transactions to 64 bytes without DMA. Board qualification must verify idle CS bias, startup behavior and actual signal integrity. Selecting SPI does not activate any interface.

For UART, declare one logical device per interface and TX and/or RX, with the board rate (baud) as the only framing setting in v2. The optional native transport uses fixed 8N1, no flow control, only HP UART1–2 on S3 or UART1–4 on P4; UART0/default console and debug pins stay reserved. A verified profile must qualify electrical levels and the achievable baud rate. No raw-port access or automatic activation.

Stage 1S–1U adds two exact revision-specific, schematic-reviewed profiles with conservative explicit allowlists and no mandatory drivers. See [reference boards](reference-boards.md) for the selected physical configurations and explicit expansion-slot assumptions. No board is automatically discovered or physically qualified by CI.

### Optional Ethernet binding (Stage 3)

Version 2 profiles may provide a single optional top-level `ethernet` object. P4 native IP101 uses `kind: ip101-rmii`, `phy_address` and explicit `pins` (mdc, mdio, tx_en, txd0, txd1, crs_dv, rxd0, rxd1, clock, reset). W5500 uses `kind: w5500-spi`, native SPI `instance`, `rate` in Hz and explicit `pins` (sclk, mosi, miso, cs, irq, reset; reset may be null). All pins must be verified assignable and distinct from every other declared binding. SPI instance must not be declared for another interface. Missing record means no Ethernet routing is available, even if compiled. Use exact wiring from the actual board/module; no generic expansion routing is implied.

Stage 7: GPIO/I2C/SPI/UART logical devices may optionally declare `"peripheral": true`; absence or false leaves existing bindings unchanged. This marks the immutable catalog only, never enables a driver or probes a device. SDMMC remains owned by the storage subsystem. See [Stage 7](stage-7.md).
