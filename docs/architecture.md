# ESPGeneric architecture

## Design contract

One source tree, separate processor and board builds. Native ESP-IDF provides the SDK, toolchain and FreeRTOS foundation. C/C++ is the implementation language; Python is reserved for host-side build selection and validation. No mandatory Arduino or PlatformIO.

Configuration layers (in order):

1. Processor: target, silicon capabilities and SDK settings.
2. Board: memory variant, fixed peripherals, pins and mandatory drivers.
3. Build: selected features and additional drivers, dependency closure and resource limits.
4. Runtime: configured devices, service state and user settings.

Known-board and generic-configurable builds use the same components. Generic builds include only selected optional drivers, not every driver. Board-required drivers cannot be silently removed. Capabilities distinguish hardware support, board availability, compile-time inclusion and runtime readiness.

## Component boundaries

The intended dependency direction is applications/interfaces -> functional managers -> core services -> platform/driver interfaces -> ESP-IDF. Keep native processor-specific details at the hardware boundary. Use explicit dependencies and avoid cycles. Do not create empty components in anticipation of future work.

The board/build resolver will select components before SDK dependency expansion. Immutable hardware metadata should be resolved on the host and represented compactly in firmware, not parsed from full JSON during each boot.

## Resource rules

- Exclude optional components at build time where practical.
- Do not start optional services automatically without explicit policy.
- Avoid dedicated tasks, polling loops, large static buffers and heap allocations unless justified.
- Use bounded buffers, measured stack sizing, allocation appropriate to memory capabilities, and shared buses with explicit ownership.
- Do not assume PSRAM, an attached display, a radio or a working network.
- Board-specific wiring must be verified before configuring pins.
- Record firmware size and memory baselines; establish numeric budgets from measured results rather than guesses.

## Development workflow

Work on main in small, reviewable staged commits. Run native ESP-IDF CI for both processors after each stage group. Host tests, compile verification and physical hardware validation are distinct gates. Record limitations rather than equating successful builds with hardware verification.

Use consistent descriptive identifiers, explicit error handling, short functions, documented ownership and ESP-IDF logging. Keep generated SDK configuration and binary outputs outside source control. Keep processor-specific code behind platform interfaces. Prefer native SDK facilities over duplicating them.

The [core runtime](core-runtime.md) implements immutable manager descriptors, dependency-ordered boot, explicit failure states and a bounded, single-owner event bus. No manager task or event loop is required.

The [resource and capability foundation](resources-capabilities.md) keeps exclusive ownership in a bounded registry, denies unverified routing, and differentiates silicon support, board declarations, compiled providers and runtime readiness. Inspect native heap pools on demand rather than scheduling memory-monitor tasks.

The [settings and serial console](config-console.md) hold only versioned core runtime flags in an isolated NVS partition. Invalid or unavailable settings request safe boot, and unknown records are not overwritten. Serial management is a build-time opt-in; it blocks on the SDK primary console using the existing main task.

Stage 0 closes with [CI resource gates and physical qualification](stage-0-validation.md). Resource ownership and initialization remain single-owner-task contracts. A failed stop must not tear down dependencies that may still be in use. All public C interfaces have C++ linkage guards. Size growth beyond a measured limit requires an explicit review rather than automatic rebasing.

[Version 2 board bindings](board-profiles.md#version-2-logical-hardware-bindings) extend the board layer with static logical device and interface records. Physical routing is validated at build time and remains separate from driver lifecycle and runtime readiness.

The [common driver contract](stage-1.md#1d1f-common-driver-lifecycle-and-resource-ownership) uses the existing resource registry; shared SPI/I2C bus managers own the controller and common signals, while devices own their private resources. No default hardware driver instances or SDK installations are created.

The optional [connection manager](stage-3.md) arbitrates logical connection ownership and top-level coexistence policy; native network and radio providers remain separate. It is single-owner-task only and does not introduce an SDK event loop or background task in 3Aâ€“3C.

Stage 3Dâ€“3F separates the optional network IP stack from the provider-independent connection manager. An explicit stack start shares ESP-NETIF and the SDK default loop; bounded per-interface task-context mailboxes wake the original owner without direct callback access to the core event bus. No native adapter runs at boot in this stage. The pinned SDK does not support fully deinitializing lwIP.

Stage 3Gâ€“3I registers optional S3 native STA metadata through the Connection Manager. All operations are owner-task-only except the short SDK event bridge. Native Wi-Fi and scan results are released on confirmed shutdown; no automatic radio activation or credential persistence. P4 remains radio-less unless a future companion provider is selected.

Stage 3M-3O adds optional native P4 IP101 and SPI W5500 Ethernet providers using one logical Ethernet lease and the existing network event bridge. Only explicitly verified board bindings can activate hardware. Both providers use native SDK tasks and DMA only when leased; no new application task.

The optional [presentation managers](stage-5.md) expose independent display,
touch and input contracts. Display/touch providers own verified hardware
routing and shared resources; the manager layer is transport-independent and
does not allocate a framebuffer. The input manager uses an independent bounded
owner-task queue rather than flooding the core event bus. Native panel,
touch, and physical-input drivers are introduced separately.

The optional [Power Manager](stage-4.md) arbitrates a single Power Saving ON/OFF preference, temporary Performance holds and independent no-sleep requirements with the existing owner-task and event contracts. In 4A-4C it is a policy-only service; the Connection, Storage and Resource Managers retain hardware ownership, and native CPU/sleep integration follows in later stages.

The [Stage 6 tool framework](stage-6.md) uses an optional single Tool Manager on both targets, including headless boards. The optional UI Manager combines logical layout and navigation, with an opt-in unified input adapter and rendering added in later groups; the optional Add-on Manager extends compiled functionality. There is no separate application hierarchy or manager per tool.

Stage 6Dâ€“6F adds bounded cooperative tool execution, an optional second slot with its own reserved owner tag, and composition-local scoped cleanup through existing services. Optional lifecycle peers preserve teardown dependencies without gating unrelated tool availability. No new runtime task or implicit activation.

The optional [Stage 8 management interface](stage-8.md) reuses existing
capabilities and functional managers through an immutable catalog and one
bounded cooperative owner-task request slot. Its local policy defaults to
system read-only; remote admission is denied until a later authenticated
transport is implemented. No manager task, hardware owner, remote server,
persistent management setting or new default dependency is introduced. Stage 8G-8I adds opt-in management access to existing core settings: compare-before-save delegates to the unchanged NVS adapter with reboot-only application. The optional local management console is read-only through the same single owner request slot; existing explicit serial configuration save and safe-boot recovery are preserved. Optional Stage 8J-8L versioned binary frames and single-credential authentication add a separate persistent verifier and scoped remote policy without changing the core record. A future trusted TLS owner frontend must authenticate each request and intersect remote permissions with the unchanged owner policy. No server, network activation or default credential is introduced by authentication itself. Stage 8M-8O adds an optional native HTTPD listener (fixed health only on plaintext) and separately selected HTTPS binary endpoint, with one bounded cross-task exchange to the owner, existing ready-link lease and optional no-sleep hold. No listener or network activation at boot. Confirm native cleanup before releasing dependencies; quarantine on uncertain cleanup. Stage 8P-8R adds an independently selected static HTTPS Web Panel, no alternate request path, no persistent TLS identity or background application task. Optional already-selected physical serial console stages identity in RAM, provisions the scoped verifier and cooperatively pumps the existing owner while the explicitly started panel is active.

Stage 8S-8U adds independently selected management adapters for two reviewed synchronous reference tools and read-only storage volume status. Tool invocation uses the existing foreground lifecycle, resource/add-on admission, and the intersection of scoped remote and owner write policy; no additional task or result cache. Storage snapshots do not acquire or change volumes. The optional panel exposes only these bounded operations, with physical local opt-in for tool writes and boot-local grant teardown.

System information and diagnostics are optional on-demand projections of
existing core state. Optional system time tracks boot-local provenance
separately from monotonic uptime; RTC/GNSS observations borrow live
sessions, and optional SNTP uses one caller-driven native socket query.
No automatic clock update, new polling task or new persistent setting.
