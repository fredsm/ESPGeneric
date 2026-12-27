# Stage 0 — Platform foundation

## Scope and checkpoints

| Stages | Deliverables |
| --- | --- |
| 0A–0C | Repository and engineering rules; pinned native SDK; minimal boot application; isolated S3/P4 configurations and dual-target CI |
| 0D–0F | Platform definitions, versioned board schema/registry, reference profiles and memory variants |
| 0G–0I | Feature/driver manifests, dependency and compatibility validation, build modes and conditional inclusion |
| 0J–0L | Python CLI and interactive configuration, isolated build outputs, manifests and native build integration |
| 0M–0O | System identity, registry/lifecycle, bounded events, startup and failure handling |
| 0P–0R | Hardware resource ownership, memory diagnostics and capability registry |
| 0S–0U | Versioned core configuration/persistence, diagnostics and minimal serial console |
| 0V–0X | Host tests, firmware size/resource baseline, CI matrix, physical validation procedure and final review |

## 0A–0C acceptance

- Single native ESP-IDF project, pinned to v5.5.2.
- Explicit ESP32-S3 and ESP32-P4 native builds with isolated generated configurations.
- Minimal app reports target, SDK and available heap and returns; no application tasks, radio/network services or optional drivers.
- Both CI matrix jobs compile and emit independent binaries and size reports.

No peripheral pins are assigned in this baseline. Actual hardware boot, RAM consumption and flash/console configuration require board-specific validation. Board profiles, full feature selection, manager lifecycle and recovery are deliberately deferred.

## 0G–0I acceptance

- Versioned feature, driver and preset definitions; deterministic host dependency closure.
- Strict target, mode, conflict, mandatory-driver and hardware prerequisite validation.
- Both build modes use the same native ESP-IDF component list, with default minimal exclusion and explicit opt-in.
- Build identity protects board and feature configurations; linked ELF/component verification in CI.
- Demonstration components are a one-shot diagnostic and software-only loopback; no real peripheral driver or runtime service lifecycle yet.

## End-of-stage acceptance

Both processor targets and both build modes; validated board/feature/dependency definitions; isolated reproducible build profiles; minimal core services; serial introspection; host tests and CI; measured hardware baselines and explicit outstanding physical tests.
