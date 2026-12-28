# Firmware composition (Stage 0G–0I)

Features and drivers are first-class optional modules with a shared versioned JSON schema (`schemas/module-v1.schema.json`). Registry directories are `features/**/manifest.json` and `drivers/**/manifest.json`. Each module declares a globally unique ID, native ESP-IDF component name, supported targets and build modes, dependencies, conflicts, hardware prerequisites and optional linked symbols used by CI. Presets are versioned JSON definitions under `profiles/presets`.

## Build selection rules

- Default board-specific/minimal includes only the foundation plus mandatory board driver dependency closure.
- Generic-configurable includes the same foundation and only explicitly selected or preset modules. It does not include all available drivers. Mode compatibility is enforced from each manifest. No dynamic driver loading or runtime hardware configuration is implemented yet.
- Selecting a driver may pull in a feature or another driver. Dependencies are resolved before ESP-IDF expands native component requirements. Module manifests must represent the actual component dependencies; CI checks for optional modules unexpectedly included transitively.
- Explicit selections and board-required drivers cannot be excluded. Excluding a preset entry removes that optional root, but selecting a dependent fails if it needs an excluded module.
- Reject unknown/duplicate IDs, mismatched kinds, unresolved dependencies, cycles, one-sided or two-sided conflicts, target/mode mismatches and unmet hardware prerequisites.
- Hardware prerequisites represent declared profile capabilities, not successful device discovery. A radio capability does not enable a radio.

Native CMake cache settings:

| Option | Default |
|---|---|
| ESPGENERIC_MODE | board-specific |
| ESPGENERIC_PRESET | minimal |
| ESPGENERIC_FEATURES | empty comma-separated list |
| ESPGENERIC_DRIVERS | empty comma-separated list |
| ESPGENERIC_EXCLUDE | empty comma-separated list |

`python -m tools.build_selection --list` lists modules and presets. The interactive and non-interactive [build frontend](build-utility.md) uses the same resolver and native CMake entry point.

## Resource design

The host resolver emits a CMake component list, a compact C preprocessor header containing flags only for selected modules, and an auditable host JSON selection manifest. The fingerprint covers board identity, mode, preset, requested/excluded IDs and resolved module manifests. Changing it requires a new build directory. No JSON, dynamic module table, resolver, heap allocation, tasks or runtime registry are added to minimal firmware. The firmware has no dynamic feature-loading facility.

Stage 0 validation uses two optional components: `diagnostics` provides a one-shot reset reason report, and `diagnostic-loopback` is a software-only identity test driver depending on diagnostics. Both are opt-in and never configure a peripheral. Their one-shot checks run at boot only when compiled in; they are intentionally not models of future active service lifecycle. The `diagnostics` preset selects both. These demonstrate actual component assembly without implementing real hardware drivers.

CI asserts resolved IDs, actual ESP-IDF build component membership, PSRAM selection and presence/absence of registered symbols in the linked ELF. It runs both processor targets in both build modes and verifies representative PSRAM variants. Physical hardware validation remains distinct.

Stage 1 adds optional `binding_kinds` metadata to physical driver manifests. A board device must reference a driver declaring its binding kind and target support. Software-only modules without that field cannot satisfy physical bindings. Existing manifest identities remain unchanged. `gpio` may be selected on generic profiles for compile/link verification; actual GPIO opening still requires a verified v2 board binding. A selected GPIO driver exports its API without automatically opening hardware. The matrix includes two GPIO-only selection cases, budgeted against existing minimal reference limits.

The optional `i2c` transport similarly permits explicit compile/link verification on unverified generic boards while denying runtime opening. Physical devices declare `"driver": "i2c"` or a selected peripheral driver that declares `binding_kinds: ["i2c"]` and depends on the transport. The separate I2C-only CI cases verify native API symbol inclusion, optional component isolation, artifact integrity and initial I2C-specific size limits against the minimal measured reference.

The optional `spi` transport likewise links only when selected or required as a dependency. Verified SPI bindings may use `spi` directly or a selected device driver declaring `binding_kinds: ["spi"]` and depending on it. Separate SPI-only CI cases check linked symbols, isolation, artifacts and size budgets against the minimal reference. DMA and automatic activation are not included.

The optional `uart` transport likewise links only when selected or required. Use a verified device driver ID `uart`, or a selected device driver declaring `binding_kinds: ["uart"]` and depending on the transport. UART-only matrix builds check linked symbols, isolation, artifacts and size limits; no UART port is automatically opened.

The exact reference profiles introduced in 1S–1U retain empty mandatory driver lists. Both minimal and explicitly integrated GPIO/I2C/SPI/UART + diagnostics board-specific builds are verified by CI. Selecting the optional modules affects compiled capability bits but does not mark hardware ready or activate it.

Stage 2A–2C adds the explicit `storage` feature on either processor and in either build mode. It links only the compact storage lifecycle/API, with no concrete media provider, partition changes, native filesystem or SD library. No preset or existing board implicitly selects it. The new storage-only native cases verify symbols and reject native storage components even when the contract is selected. Future providers will explicitly depend on the feature.

Stage 3A–3C adds the optional `connectivity` feature on both targets and modes; no preset or board implicitly selects it. The software contract relies only on existing capabilities and events, not native Wi-Fi, Ethernet, BLE or TCP/IP. Future physical providers must explicitly depend on it and declare their target and board constraints. CI verifies the linked API and absence of network stack components and symbols in builds without the optional `network` feature.

Stage 3D–3F adds `network` on both targets, depending on `connectivity`. Native ESP-NETIF/lwIP/esp_event are linked only when selected; no Wi-Fi, Ethernet or BLE provider. SDK per-interface DNS and disabled data-traffic events apply only to these builds. Initialization stays explicit.

Stage 3G–3I adds `wifi-native` (S3 native-radio prerequisite), which requires `network` and `connectivity`. P4 selection fails explicitly. Only the selected S3 native driver links esp_wifi and applies STA-only buffer/NVS/IRAM settings; all previous compositions still exclude native Wi-Fi.

Stage 6A-6C adds opt-in `tool-runtime` for both targets and build modes. It requires only core capabilities; no display, input, console, networking or PSRAM is selected. No preset or board enables it implicitly. The catalog is empty until explicit tool descriptors are linked in later groups.

Stage 6G-6I: select `tool-console` explicitly for headless local tool invocation over the existing serial console. It pulls in `serial-console` and `tool-runtime`; standalone tool-runtime has no serial dependency. No presets change. See [Stage 6](stage-6.md) for commands and result semantics.

Stage 6J-6L: select `ui-manager` explicitly for logical UI navigation and layout. It selects `display` and `tool-runtime` but no concrete display, input, renderer, or PSRAM. No provider means an inert UI; headless tool-only builds exclude the UI completely. See [Stage 6](stage-6.md).

Stage 6M-6O: select `ui-input` to route the existing input queue to the UI Manager. Button, encoder and gesture providers remain independent opt-ins; no display or input hardware starts automatically. Headless tool/input builds do not select the UI router. See [Stage 6](stage-6.md).

Stage 6P-6R: select `ui-render` for bounded responsive rendering. Add `ui-input` and board-verified input/display providers for an interactive session. Existing serial/safe boot and headless compositions retain their behavior. See [Stage 6](stage-6.md).

Stage 6S-6U: select `addon-manager` for stable bundle enablement and persisted grid preferences, or `reference-tools` for three explicitly invocable tools. Combine with `tool-console` for local settings commands or `ui-render,ui-input` and board-verified providers for explicit Run controls. No hardware, serial, display or PSRAM is required by the reference catalog. See [Stage 6](stage-6.md).
