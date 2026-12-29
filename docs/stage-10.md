# Stage 10 — OTA and firmware distribution

Independent opt-in OTA for ESP32-S3 and ESP32-P4, including headless,
no-PSRAM builds. Existing providers and all default compositions are retained.

| Increment | Scope | Status |
| --- | --- | --- |
| 10A–10C | OTA lifecycle, A/B layouts, read-only compatibility discovery | Complete; CI 52596285578 green |
| 10D–10F | Native flash streaming, verification and cancellation | Implemented; native size gates failed in CI 52598382684 |
| 10G–10I | Signed release metadata, identity and version policy | Complete; Fast CI 52605313555 green |
| 10J–10L | HTTPS download and connectivity coordination | Implemented; Fast CI pending |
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


## 10G-10I: authenticated staging and compatibility policy

The optional OTA feature now requires signed metadata before reserving an
installation token, and authenticates every complete stream before it can
be marked STAGED. The read-only identity check remains available but is
not an authorization mechanism. No unsigned or caller-supplied trust-key
override. The embedded deployment anchor defaults empty, so an ordinary
OTA CI build can discover its slots but cannot admit an install.

### Fixed wire format (EGU1)

Exactly 148 bytes, no JSON parser, allocation, certificate chain, or
variable-length fields on the device. The first 84 bytes are signed using
ECDSA P-256 / SHA-256. Numeric fields are little endian, except the raw
signature scalars.

| Offset | Length | Field |
| ---: | ---: | --- |
| 0 | 4 | ASCII EGU1 |
| 4 | 4 | Schema 1, layout 1, algorithm 1, flags 0 |
| 8 | 4 | Exact image bytes |
| 12 | 6 | Major, minor, patch (uint16 each) |
| 18 | 2 | Reserved, zero |
| 20 | 32 | Binary compatibility SHA-256 |
| 52 | 32 | SHA-256 of exact native binary |
| 84 | 64 | Raw ECDSA r and s, 32 bytes big endian each |

The compatibility digest binds the board, target, memory variant,
partition layout and module set. Only canonical three-field versions
(0 through 65535 per field, no padding or suffix) strictly newer than
the running SDK app version are permitted. Equal-version reinstall,
downgrade and cross-composition updates are rejected. The actual staged
native descriptor must match the signed release version. This is a
running-image version policy, not a hardware eFuse anti-rollback floor.

### Offline release preparation

Use an independently protected P-256 private key outside the repository.
OpenSSL is needed on the signing host only. Derive the SEC1 public point:

```sh
python -m tools.ota_manifest key-hex --key /secure/release-key.pem
```

Set the resulting 130-character public point as
CONFIG_EG_OTA_TRUST_KEY_HEX in the explicitly provisioned OTA build's
sdkconfig defaults. Never include the private key in firmware or CI.
Use CONFIG_APP_PROJECT_VER_FROM_CONFIG=y and CONFIG_APP_PROJECT_VER
(e.g. "0.0.2") to assign a canonical release version; prepare the initial
running firmware with the same trust anchor and a lower canonical version.
Build the identical target/composition/layout, then sign verified build
artifacts without altering them:

```sh
python -m tools.ota_manifest package --build build-release --key /secure/release-key.pem --output firmware.manifest
```

Distribute the 148-byte manifest and espgeneric.bin separately. The tool
checks artifact digests, target, native descriptor and image size, and
refuses to overwrite an existing manifest. Key rotation, TLS download,
local transport and activation are not introduced here.

### Resource and regression gates

One native mbedTLS SHA-256 context and expected digest/version are held in
the caller-owned manager (compile-time ceiling 384 bytes). ECDSA uses the
native P-256 primitives and temporary SDK allocations only during admission.
No added task, queue, flash buffer, PSRAM, transport, new persistence or
automatic retry. Hash state is freed on finish, cancellation and failure.
All existing native image validation, no-activation and cleanup gates remain.
Host tests use independent OpenSSL signing/verification and both target
configurations; native CI checks actual SDK authentication symbol linkage.

CI 52598382684 compiled all four native OTA compositions and verified their
composition, but exceeded the discovery-only size limits. The measured
native writer baseline is now recorded in stage10_auth_reference. Only
the four OTA budgets have changed, provisionally allowing 64 KiB linked
image/binary and 2 KiB DIRAM beyond those measurements for native crypto.
All 227 earlier cases and their ceilings remain unchanged. Actual crypto
size and peak runtime heap/stack must be measured before Stage 10 closure.
Physical flash tests, secure boot/enforced rollback and activation remain
separate; native bootloader fallback is not a distribution security boundary.

## 10J-10L: native HTTPS release transport

Select ota-https explicitly; it resolves OTA and Network/Connection
Managers but never selects a physical provider, power manager, web panel,
display, storage, or PSRAM. Existing OTA-only builds retain their signed
local staging API and have no HTTP client. S3 native Wi-Fi STA and P4 native
Ethernet are the new no-PSRAM native test compositions. Compatible hosted
or SPI Ethernet providers can use the same logical STA/Ethernet path.

The trusted owner task invokes eg_ota_https_download explicitly with a
manifest URL, image URL, caller-provisioned TLS CA (PEM including NUL or
DER), an exclusive connection lease owner (M_OTA in the core application),
a selected logical uplink, a caller-owned 1024-byte scratch buffer and
a result snapshot. URLs are limited to 512 characters and CA to 8192 bytes.
Use direct HTTPS URLs with HTTP 200 and exact Content-Length: no redirects,
chunked/compressed bodies, embedded credentials, automatic retry, resume,
insecure fallback, or default trust store. Certificate and hostname
verification are performed by native ESP-TLS; provision a correct clock
for certificate validity checking. Native TLS uses dynamic buffers only
in the selected composition. No connection is opened at boot.

Sequence:
- Admit only an already READY STA/Ethernet with matching live IP, current
  native default interface and connection generation. Take one additional
  Connection Manager lease; never enable a radio or change routing.
- Fetch exactly 148 bytes using a bound HTTPS client; close the client.
  Authenticate the manifest via eg_ota_begin before opening the image
  connection or writing flash.
- Fetch the exact signed image length. Coalesce short native reads into
  aligned 1024-byte chunks (last chunk may be shorter). Use the existing
  OTA token and stream/hash/native verification. Confirm complete native
  HTTP body before finish. No boot selection or activation.
- Pump network state without waiting between native calls; reject stale
  generation, changed IP/default route, or revoked lease. Bind both TLS
  sockets to the selected SDK network interface. Close each client before
  starting the next; release only this operation's lease. Cancel the
  owned OTA token on any error, retain independent cleanup diagnostics,
  and preserve pre-existing radio owners. No retry or implicit failover.

One synchronous owner-task call; 3-second native transport timeouts and
a 120-second cooperative deadline checked between SDK calls. This is
not a hard real-time DNS/TLS deadline; SDK operations may block until they
return. No new task, periodic timer, queue, retained HTTP client, dedicated
firmware allocation or persistent download state. Temporary coordination
state is bounded to 96 bytes on the native 32-bit targets, plus manifest
and SDK call stack; the caller provides the scratch buffer. SDK TLS heap
and stack peak remain to be qualified on hardware. The caller must not
invoke the adapter from event callbacks or run a second OTA API concurrently.
Explicit sleep remains excluded for OTA compositions; power/lifecycle
coordination, cooperative cancellation/activation and management exposure
remain later work. Existing UI/serial is not a download frontend yet.

### CI and budget gates

Fast CI retains all four signed OTA-only/FAT cases plus two new HTTPS
cases and ten smoke builds. No existing ceilings or identities are changed.
The new HTTPS budgets are provisional: existing native uplink baseline
plus up to 384 KiB linked binary/image (capped by the 1 MiB slot) and
16 KiB linked DIRAM. Stage 10 closure will fence actual measured growth.
Host regression simulates short reads, TLS/init failures, redirects,
wrong/missing/duplicate length, chunking/encoding, signature rejection,
lost link and changed route/IP, deadline expiry, incomplete data,
flash/verification failure and cleanup quarantine. Native verification
requires real HTTP client linkage and excludes activation/rollback
operations. Physical TLS handshake, heap/stack and transfer timing are
not proven by the host stubs or native compilation.
