# Resources, memory and capabilities (0P–0R)

## Resource ownership

The application owns one static `eg_resources_t` registry, with space for 32 simultaneous exclusive claims and 24 possible owners (manager IDs 0–23, expanded in Stage 6). A key consists of a kind and index: GPIO 0–63, or SPI, I2C, UART, SDMMC, USB OTG, Ethernet, MIPI DSI, MIPI CSI, RGB LCD or LDO resource 0–15. Indices are logical board-approved instance IDs, not a claim that every chip has those controllers. The board policy must explicitly allow each controller; the generic profiles deny every controller; verified v2 bindings can declare native SPI/I2C/UART instances. GPIO permissions are the intersection of silicon and board assignable masks, excluding reserved pins, and zero unless routing is verified. The main application constructs the policy only after board validation.

A claim batch checks every key, owner, permission, conflict and capacity before modifying anything. Same-owner claims are idempotent (not reference counted); duplicates within a batch are rejected. Release is atomic and owner-only. Release-all is explicit and must only be called after successful hardware shutdown; never free a claim merely because a stop callback failed. The registry has no SDK side effects. The current generic profiles claim nothing. Stage 1D–1F provides logical bus ownership, controller/pin batches and a single-task transaction guard through the common driver contract. Optional native GPIO, I2C, SPI and UART adapters now perform explicitly requested physical initialization and bounded operations; no default activation or DMA is introduced. Failed cleanup retains claims and blocks new operations on a quarantined bus. All calls are single-owner-task only; no ISR/cross-task concurrency. Do not reinitialize a live registry. The application owns the context and future drivers should receive it explicitly, not create separate competing registries.

## Memory diagnostics

`eg_memory_snapshot` calls native ESP-IDF heap APIs only on demand. Its two pools use `MALLOC_CAP_8BIT` plus either `MALLOC_CAP_INTERNAL` or `MALLOC_CAP_SPIRAM`. Each includes registered capacity, free bytes, minimum free bytes and largest contiguous free block. Pools are separate; the minimum is the SDK's sum of region low-water marks, not necessarily a simultaneous global minimum. The queries are not one atomic cross-pool snapshot. Capacity is heap capacity after SDK reservations, not installed RAM. Zero PSRAM heap means no byte-addressable PSRAM heap registered, not necessarily absent physical PSRAM. No direct PSRAM driver dependency, periodic logging, allocator, persistent samples or automatic memory policy. Boot prints a single snapshot.

## Capability registry

Four 32-bit masks (16 bytes): silicon hardware support; board-declared hardware; compiled provider; runtime ready. The first two reuse the platform capability bit assignments. The board mask declares native radio capability, configured PSRAM and any verified v2 SPI/I2C/UART interfaces and GPIO devices; no generic board's external interface routing is assumed. GPIO uses hardware bit 14. Software bits 11, 12 and 13 denote diagnostics, diagnostic loopback and opt-in serial console; bit 15 denotes the optional storage service. These have no silicon or board prerequisite. The compiled PSRAM bit reflects SDK configuration, not the physical device. The compiled GPIO/I2C/SPI/UART and diagnostics bits reflect the generated host selection. Compiled-provider and board-declared masks are intentionally independent. Ready may only be set for eligible bits (compiled and either board-declared or software); loopback requires ready diagnostics. Clearing diagnostics clears loopback in the same update. No peripheral or radio ready bits are inferred from hardware support.

At boot the application sets readiness using authoritative manager states and observed PSRAM heap capacity, rather than best-effort event notification. Diagnostics ready denotes successful one-shot initialization, not a background service. Console readiness follows the selected transport's start/stop. Storage readiness indicates at least one successfully mounted volume, not an initialized registry or detected media. The storage owner clears readiness before the last unmount and never marks a quarantined volume ready. A configured PSRAM variant without a registered PSRAM heap is logged as a warning; SDK startup can still reject incompatible hardware earlier. The current hardware capability registry is a boot snapshot, with explicit setters for owners; no runtime rescans, automatic driver activation or dynamic lifecycle yet. Actual runtime driver owners must report/clear readiness on explicit start/stop or failure; current reference builds leave transport readiness unset. Optional diagnostics reports named declared bindings without opening them.

Host tests and cross-target builds do not establish physical compatibility or safe wiring. Both generic reference board profiles stay unverified and activate no hardware.

Stage 3A–3C adds software bit 16 (`EG_CAP_CONNECTIVITY`). Compiled means the optional manager contract is linked; ready means at least one declared, compiled provider has reported a usable service. Native board radio bits map only to STA/AP/BLE logical eligibility; the Ethernet MAC and USB silicon bits do not imply verified physical connections. Provider declaration and occupied/ready masks are distinct and the four 32-bit core masks do not grow.

Stage 3D–3F adds software bit 17 (`EG_CAP_NETWORK`); ready indicates at least one registered interface has usable local IPv4 as of the owner pump. It does not imply internet access, a usable default route or a fully reclaimed-to-idle SDK stack. Core capability registry size remains unchanged.

With `wifi-native` selected, S3 native Wi-Fi compiled bit follows the build; ready is reported only on valid IPv4 in the owner pump, and cleared before stop. Board native radio declaration alone never means readiness. No P4 native radio capability is introduced.


Stage 5A-5C reserves software bits 20 (display), 21 (touch) and 22 (input).
The four 32-bit masks do not grow. Display/touch readiness indicates a
successfully started provider, not merely a compiled manager or a board
declaration. Input readiness indicates the normalized event service, not
attached hardware. IDs 12-14 append three optional lifecycle owners without
changing existing IDs, the 16-owner limit, or the 32-claim registry.
No hardware routing or claims are added by the manager-only compositions.

Stage 7A-7C adds software capability bit 25 (`EG_CAP_PERIPHERALS`) and lifecycle ID 19. Manager readiness is independent of hardware/provider availability. The existing 16-byte capability masks, 24 owner IDs and 32 physical claims remain unchanged. See [Stage 7](stage-7.md).
