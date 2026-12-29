# Stage 10 — OTA and firmware distribution

Independent opt-in OTA for ESP32-S3 and ESP32-P4, including headless,
no-PSRAM builds. Existing providers and all default compositions are retained.

| Increment | Scope | Status |
| --- | --- | --- |
| 10A–10C | OTA lifecycle, A/B layouts, read-only compatibility discovery | Complete; CI 52596285578 green |
| 10D–10F | Native flash streaming, verification and cancellation | Implemented; native CI pending |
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


## 10D-10F: native sequential staging

The same optional `ota` feature now provides a trusted owner-task streaming
API. No network/storage/console interface, authentication, activation,
reboot, background worker, resume or persistent checkpoint is introduced.
The resident manager ceiling is 64 bytes (including slot status, one
native handle, one non-wrapping boot-local token sequence and progress).
No manager-owned firmware buffer or heap allocation; the SDK allocates its
small active OTA operation context and frees it on end/abort. The caller
supplies a borrowed chunk, maximum 4096 bytes and length aligned to 16 bytes.
Later source adapters must coalesce partial reads to these boundaries.
The first chunk must include the complete 24-byte image header; the exact
declared native binary size must be a nonzero multiple of 16.

- `eg_ota_begin`: validate identity, length, live boot/running/inactive
  slots and reserve one token. No flash write or SDK handle yet. Refuse
  simultaneous sessions or boot-local token wrap.
- `eg_ota_write`: require the exact token and sequential byte offset, valid
  length and available capability. Reject zero/oversized/unaligned/out-of-order
  chunks before touching flash. Validate native magic, chip ID, segment count
  and appended native image hash flag on the first chunk, then call
  `esp_ota_begin(..., OTA_WITH_SEQUENTIAL_WRITES, ...)` and
  `esp_ota_write`. Erase incrementally in the SDK; no full-slot erase or
  copy. Recheck actual boot/running/next-slot identity before native writes.
  Progress counts only successful writes; no pointer to the buffer retained.
- `eg_ota_finish`: require the entire declared stream and live inactive
  slot. `esp_ota_end` performs native format/chip/checksum/hash validation
  and consumes the handle on success or failure. Parse verified native image
  metadata with the received byte bound and require the exact native image
  length, rejecting stale trailing flash or excess bytes. STAGED is only
  structural/integrity validation, not authenticity or permission to boot.
  Native secure-boot signature sizing and verification policy comes later.
- `eg_ota_cancel`: abort an active handle or logically discard a staged
  result. No post-cancel erase or boot selection; the inactive flash contents
  are not restored. Cancelling a reservation before the first valid chunk
  performs no native write.
- `eg_ota_progress`: bounded snapshot of token, expected/accepted bytes,
  state, primary error and cleanup error. Keep diagnostics after readiness
  loss. SDK write/begin errors abort once; an end error never aborts its
  already-consumed handle. NOT_FOUND from native abort confirms no owned
  handle. Unexpected cleanup failure clears readiness, retains the handle
  and quarantines the manager; shutdown returns cleanup error without
  retrying or releasing dependencies. Normal shutdown cancels an active
  session and preserves token sequence against reuse within this boot.

Pinned ESP-IDF rollback-enabled `esp_ota_begin` can invalidate the old
inactive-slot OTA record once native staging begins; A/B is not a third
backup slot. This does not select the staged app or modify the running
application. Never expose the staging API to untrusted callers before
signed metadata/admission work; normal boot is not switched by this
increment. The bootloader's independent recovery behavior if the running
image becomes invalid is not a security boundary. No call to native
set-boot, mark-valid/invalid, resume, or write-with-offset is linked.
Explicit coordinated sleep remains excluded for OTA compositions until
OTA power/resource guards are implemented in 10P-10R.

### Regression gates

All four 10A-10C OTA cases were green in CI 52596285578. Their measured
image, binary and DIRAM values are recorded as `stage10_stream_reference`
in the budget catalog. Existing per-case ceilings remain unchanged;
no earlier budget or matrix case is relaxed. Host fault tests exercise
both slots, full 1 MiB streaming, wrong magic/chip/hash flag, premature
finish, malformed chunks, stale tokens, begin/allocated-handle errors,
write/end/metadata errors, short/long parsed image, cancellation, capability
loss, changed boot selection, shutdown, token exhaustion and cleanup
quarantine. Both target configurations run with and without internal FAT.
The native composition gate now requires the staging SDK linkage and
forbids activation/rollback/resume symbols. Fast CI selects four OTA cases
plus ten baseline cases; unrelated shared verifier changes still run full CI.
Physical flash writes, timing, peak stack and heap qualification remain
pending.
