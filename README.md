# ESPGeneric

A unified, modular firmware platform for ESP32 devices, built with native ESP-IDF in C/C++.

The same source tree supports separate ESP32-S3 and ESP32-P4 firmware builds. Board profiles, hardware abstraction, compile-time feature selection and runtime service ownership will let each board use only the functionality it needs.

## Status

Stage 0G–0I: processor and board profiles, host-resolved feature/driver manifests, dependency validation, build modes and presets. An optional one-shot diagnostic and software-only loopback driver prove component inclusion; the default minimal build excludes both. No optional radios, external peripherals or UI are initialized; generic board routing is intentionally unverified. PlatformIO and Arduino are not required.

## Build

Use **ESP-IDF v5.5.2**, with the toolchains for both targets installed, and activate its environment before building. See [Espressif's setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/get-started/index.html).

List available board and memory profiles from the repository root:

```sh
python tools/board_profiles.py --list
```

Native ESP-IDF examples:

```sh
idf.py -B build/generic-esp32s3/f4r0 -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MEMORY=f4r0 build
idf.py -B build/generic-esp32p4/f4r0 -DIDF_TARGET=esp32p4 -DESPGENERIC_BOARD=generic-esp32p4 -DESPGENERIC_MEMORY=f4r0 build
idf.py -B build/generic-esp32s3/f8r8-octal -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MEMORY=f8r8-octal build
```

Target-only selection maps to the corresponding generic board and default memory variant. Always use a fresh build directory for a different board, memory or feature configuration (including builds from earlier stages). Generated SDK configuration lives in that build directory. The build rejects board-target mismatches and changed profile identities. The future interactive utility begins in Stage 0J.

**Physical compatibility is not established by a successful build.** Generic profiles use DIO flash and unverified routing, with conservative PSRAM options for explicitly selected compatible hardware. Verify actual flash mode/size, PSRAM technology/capacity, console routing, chip revision and board wiring before flashing. F4R0 disables PSRAM use; it does not assert physical absence. GPIO assignment is denied by default.

List the optional modules and presets:

```sh
python -m tools.build_selection --list
```

Select additional drivers at native build time, for example:

```sh
idf.py -B build/generic-esp32s3/f4r0/diagnostics -DIDF_TARGET=esp32s3 -DESPGENERIC_BOARD=generic-esp32s3 -DESPGENERIC_MODE=generic-configurable -DESPGENERIC_DRIVERS=diagnostic-loopback build
```

The dependency resolver automatically includes the diagnostics feature. Build options also include `ESPGENERIC_PRESET` (`minimal` or `diagnostics`), `ESPGENERIC_FEATURES`, and `ESPGENERIC_EXCLUDE` (comma-separated module IDs). See [firmware composition](docs/build-composition.md).

CI builds both modes and both processors with default and representative PSRAM variants, runs host tests and verifies actual component and ELF symbol inclusion/exclusion.

## Design

- [Architecture and engineering rules](docs/architecture.md)
- [Board profiles](docs/board-profiles.md)
- [Build composition](docs/build-composition.md)
- [Stage 0 implementation roadmap](docs/stage-0.md)

The current branch is `main`. No license has been selected yet.
