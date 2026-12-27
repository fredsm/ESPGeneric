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

## 0D–0F acceptance

- Versioned board registry with processor and memory variants, immutable generated board metadata, verified-routing and pin allowlist policy.
- Processor capabilities derived from native SDK silicon definitions; native radio/PSRAM compatibility checked before configuration.
- Generic boards deny arbitrary pin assignments until actual routing is verified.

## 0G–0I acceptance

- Versioned feature, driver and preset definitions; deterministic host dependency closure.
- Strict target, mode, conflict, mandatory-driver and hardware prerequisite validation.
- Both build modes use the same native ESP-IDF component list, with default minimal exclusion and explicit opt-in.
- Build identity protects board and feature configurations; linked ELF/component verification in CI.
- Demonstration components are a one-shot diagnostic and software-only loopback; no real peripheral driver or runtime service lifecycle yet.

## 0J–0L acceptance

- Standard-library Python CLI supports listing, validation, interactive selection and portable versioned profiles.
- Native actions use the pinned SDK and invoke idf.py without a shell; selection fingerprint deterministically isolates each output directory.
- Configurations can be generated independently of building; serial operations require explicit port and action. No SDK installs, hardware probing or automatic flashing.
- Build artifacts include original native images, ELF, flash arguments, resolved board/composition, SDK configuration, portable profile and a size/SHA-256 report.
- CI exercises save/reload, configure, build and size for both processor targets and both build modes. Physical flash/monitor testing remains pending.

## 0M–0O acceptance

- Core identity uses the running app descriptor, reset reason, monotonic uptime and factory eFuse identity when available; no persistent state.
- Fixed manager registry validates dependencies and activates required managers before selected boot-enabled optional managers. Required failure rolls back active managers; optional failure blocks dependents without blocking independent optional managers.
- Bounded FIFO events, filtered subscribers, explicit dispatch budget, drop accounting and no background task, polling or dynamic allocation.
- Safe/degraded boot states and reverse-order cleanup; no automatic retries or persistent safe-mode trigger.
- Host C tests cover event and lifecycle behavior; both SDK targets link the core and preserve optional-component exclusion. Physical boot and eFuse validation remain pending.

See [core runtime](core-runtime.md).

## 0P–0R acceptance

- Static resource ownership for board-approved GPIO and controller instances, atomic multi-resource claims and owner-only release, with no SDK peripheral activation. Generic profiles deny all claims; controller allowlists remain empty until explicit board routing metadata is supported.
- On-demand native heap snapshots distinguish internal and PSRAM byte-addressable heaps, including total, free, minimum free and largest block. No extra task or PSRAM component dependency in non-PSRAM builds.
- Four compact capability masks distinguish silicon support, board declaration/configuration, compiled provider and runtime readiness. Actual registered PSRAM heap and successful optional manager initialization determine readiness; no hardware assumptions based on silicon alone.
- Host C tests validate ownership/rollback/capability transitions; CI checks core linkage, existing feature exclusion and both targets.

See [resources and capabilities](resources-capabilities.md). Hardware allocation, peripheral arbitration and physical measurements remain separate follow-up work.

## 0S–0U acceptance

- Fixed, versioned 8-byte settings record with validation, safe-boot policy and boot-report control. Invalid/unsupported/unavailable settings force safe boot and remain read-only; absent settings use defaults.
- Native NVS in a dedicated 12 KiB partition preserving the existing default NVS/PHY/factory layout. Mount only during load or an explicit changed-value save; no automatic erase, migration or reformat.
- Opt-in local serial console with bounded parsing, core status/heap/capability/manager/resource diagnostics and staged settings with explicit save/discard. No new application task or background polling; minimal builds exclude the console.
- Host tests cover settings, mocked NVS error paths and parser bounds; CI verifies actual partition table and feature inclusion on both targets. Physical flash, persistence and console interaction remain pending.

See [core settings and console](config-console.md).

## 0V–0X acceptance

- Consolidated host validation covers every declared memory variant and module combination, malformed selection identities, C/C++ interop, failed-stop dependency retention, event-dispatch re-entry, resource conflicts, settings/NVS failures and UART/USB transport contracts.
- CI validates six native builds, actual components and ELF symbols, partition and flash maps, artifact SHA-256/size integrity, and per-variant linked-image, binary-size and DIRAM limits against the measured 0U reference. Each job publishes a budget report.
- Physical qualification procedure and result template are documented. Generic profiles are not promoted to verified boards on compilation alone; real boot/flash/console/NVS/heap evidence is still required.

## Stage 0 closure

All 24 engineering checkpoints are implemented. Software acceptance requires the final host suite and six native CI variants to pass. Physical hardware qualification remains explicitly open; no actual device boot, wiring, PSRAM behavior, flash persistence or real runtime memory budget is certified by CI. See [Stage 0 validation and qualification](stage-0-validation.md) for the closure criteria, measured baseline and hardware checklist.
