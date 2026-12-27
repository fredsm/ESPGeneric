# ESPGeneric

A unified, modular firmware platform for ESP32 devices, built with native ESP-IDF in C/C++.

The same source tree supports separate ESP32-S3 and ESP32-P4 firmware builds. Board profiles, hardware abstraction, compile-time feature selection and runtime service ownership will let each board use only the functionality it needs.

## Status

Stage 0A–0C: minimal dual-target boot and CI baseline. No board-specific drivers, radio, networking, display, external storage, automation or user configuration services are implemented yet. PlatformIO and Arduino are not required.

## Build

Use **ESP-IDF v5.5.2**, with the toolchains for both targets installed, and activate the ESP-IDF environment before building. See [Espressif's setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/get-started/index.html).

Run from the repository root (commands work in PowerShell or Bash):

```sh
idf.py -B build/esp32s3 -DIDF_TARGET=esp32s3 build
idf.py -B build/esp32p4 -DIDF_TARGET=esp32p4 build
```

Inspect firmware size with the same arguments and the `size` command instead of `build`.

These are processor-only compile baselines, not certified board images. They assume a 4 MiB flash configuration, default SDK console and no application PSRAM dependency; verify flash, chip revision, console wiring and other board requirements before flashing. The board profile/selection utility begins in later stages.

CI builds both targets, checks firmware artifacts and records SDK size reports independently.

## Design

- [Architecture and engineering rules](docs/architecture.md)
- [Stage 0 implementation roadmap](docs/stage-0.md)

The current branch is `main`. No license has been selected yet.
