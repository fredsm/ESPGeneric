# Board profile design (Stage 0D–0F)

Every registered board is described by a `boards/**/board.json` file conforming to version 1 of `schemas/board-v1.schema.json`. The standard-library Python validator enforces the structural schema plus semantic constraints (unique IDs, target GPIO numbering, memory mode/capacity, default variant, no GPIO conflict, no target mismatch). No external JSON parser is needed on the device.

Processor capability flags and GPIO mask come from the selected ESP-IDF SoC headers. The host validator mirrors only the necessary target constraints; these are silicon constraints, never a board pinout. Native radio support is distinct from compiled services and wireless readiness.

Board configuration declares a profile identity, target, native radio presence, routing confidence, explicitly reserved and assignable GPIOs, required driver IDs, initialization policy and supported memory variants. Generic profiles have empty GPIO allowlists, no required device drivers and a no-op initialization hook. Required drivers are validated and automatically included by the composition resolver; unknown driver IDs and incompatible requirements are rejected. Specialized init remains unsupported. An unverified routing profile may not allow GPIO assignment. A verified profile must explicitly list safe assignable pins; reserved pins cannot appear there.

## Reference profiles

| Board | Memory variants |
|---|---|
| generic-esp32s3 | f4r0, f8r0, f4r2-quad, f8r8-octal, f16r8-octal |
| generic-esp32p4 | f4r0, f16r0, f16r16-hex, f16r32-hex |

The F/R convention denotes configured flash/PSRAM MiB; R0 means PSRAM is disabled, not necessarily physically absent. The selection is an explicit build-time declaration, not a probe. Only DIO flash and the listed PSRAM combinations are supported in these provisional profiles. For PSRAM variants use the declared SDK mode (quad, octal or HEX), boot initialization and conservative clock setting (S3 40 MHz, P4 80 MHz). These values are compile baselines and must be checked against actual modules and chip revisions. Memory capacity is expected configuration, not a measured runtime value.

## Build flow

CMake invokes the resolver before the ESP-IDF project, selects target-specific SDK defaults, generates a board-specific defaults file, and selects the PSRAM SDK component only when requested. The immutable generated C header is compiled into the board component with compile-time configuration checks. The JSON selection manifest is a host artifact, not bundled in firmware. A fingerprint protects each build directory from profile or variant changes; use a fresh build directory when changing either. The SDKCONFIG is isolated within its build directory.

The board component exposes immutable metadata, safe pin eligibility checks and a metadata-only initialization contract. The platform component exposes target, CPU architecture and silicon capability flags. Neither initializes hardware. Physical board profiles, real peripheral drivers, resource ownership, actual PSRAM detection and configurable GPIO remain later work. Optional component linkage is now handled by the build composition resolver.

Host validation: `python -m unittest discover -s tests -v`.
