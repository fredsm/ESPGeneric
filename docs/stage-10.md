# Stage 10 — OTA and firmware distribution

Independent opt-in OTA for ESP32-S3 and ESP32-P4, including headless,
no-PSRAM builds. Existing providers and all default compositions are retained.

| Increment | Scope | Status |
| --- | --- | --- |
| 10A–10C | OTA lifecycle, A/B layouts, read-only compatibility discovery | Implemented; native CI pending |
| 10D–10F | Native flash streaming, verification and cancellation | Planned |
| 10G–10I | Signed release metadata, identity and version policy | Planned |
| 10J–10L | HTTPS download and connectivity coordination | Planned |
| 10M–10O | Local storage and trusted local streaming | Planned |
| 10P–10R | Trial acceptance/rollback, power and lifecycle coordination | Planned |
| 10S–10U | Management, optional web panel and release packaging | Planned |
| 10V–10X | Edge cases, budgets, regression and closure | Planned |

## 10A–10C: read-only foundation

Select `ota` explicitly via `tools/build.py --feature ota`. There is no
network, storage, display, console, tool or PSRAM dependency. The optional
manager uses the last existing lifecycle owner ID, one capability bit
and a bounded partition snapshot (compile-time ceiling 32 bytes).
No write, erase, update activation, reboot, trial confirmation, new
task, timer or queue is performed. Safe boot skips the optional manager;
bad partition discovery fails closed, never reformats or repartitions.
Native bootloader rollback is configured at initial provision time, but
trial acceptance and rollback policy are deferred to 10P.

### A/B v1 layout (all addresses in bytes)

| Partition | Offset | Size |
| --- | ---: | ---: |
| nvs | 0x9000 | 0x6000 |
| phy_init | 0xf000 | 0x1000 |
| ota_0 | 0x10000 | 1 MiB |
| eg_config | 0x110000 | 0x3000 |
| eg_data (only with storage-flash) | 0x113000 | 1 MiB |
| otadata | 0x213000 | 8 KiB |
| ota_1 | 0x220000 | 1 MiB |

Both OTA layouts end at 0x320000 and fit 4 MiB or larger flash. Larger flash
profiles use the same layout initially; larger application slots would
require a separately versioned, explicitly provisioned layout. No changes
to the original factory layouts. Unused FAT area remains reserved in the
no-FAT OTA layout. The OTA feature selects the appropriate layout after
the storage defaults. CI checks exact partition bytes, checksum, app sizes,
flash mapping and the reserved settings/data offsets.

**Initial provisioning is a distinct operation.** The SDK full serial
flash writes bootloader, partition table, slot 0 and erased
`ota_data_initial.bin`; this intentionally resets OTA boot selection.
Verify hardware/flash profile and back up data before converting a device.
The addresses protect existing ESPGeneric settings/data but cannot guarantee
preservation of an unrelated/custom layout. Never run ordinary full serial
flash as an OTA update or overwrite boot metadata of a live installation.
The initial metadata image is hashed in the artifact manifest, uploaded
with CI artifacts, and checked to be exactly 8192 erased bytes. Existing
non-OTA serial flash maps remain unchanged.

### Compatibility

Compiled identity reports the board, target, memory variant, SDK app
version and a SHA-256 compatibility digest. The digest is based on the
resolved board fingerprint, target, memory variant, versioned A/B layout
and sorted selected module IDs, independent of release version, source
revision, preset aliases and module manifest implementation details.
Changing hardware bindings, selected features or layout changes identity.
The host generator and manager share the exact generated digest.

Discovery validates configured flash capacity, both app slots, boot metadata,
existing NVS/config, optional FAT and the absence of a factory slot. It
reports running/boot/inactive slot IDs and capacity without exposing SDK
partition pointers. Candidate checks reject mismatched identity/layout,
zero or oversized payloads, or a pending different boot slot. These checks
are **not signature, image-format, version or authenticity verification**;
untrusted firmware must not be installed until later stages provide those
gates. No normal OTA update is available in this increment. Explicit
coordinated sleep remains conservative for an OTA-selected composition
until 10P–10R integrates OTA admission and sleep guards.

### Validation

Four native cases (OTA-only and OTA + internal FAT, each target, f4r0).
All 227 pre-OTA native identities and limits retained. Initial regression
limits relative to measured minimal (CI 52584226735) or existing Stage 2
storage-flash measurements (per-case provenance in budget catalog):
+16 KiB binary/image and +1 KiB linked DIRAM. These include native
app-update discovery, not future stream/TLS or runtime heap costs.
Host tests simulate missing/corrupt/mismatched partition and capability
states, both boot slots, sizing and identity mismatch, and verify the
initial provisioning artifact. New native OTA cases must not link
installation or boot-selection functions. Fast CI includes the four new
cases and ten standard smoke cases; unrelated shared build-system changes
still trigger full coverage. Physical flash provisioning and rollback
qualification remain pending.
