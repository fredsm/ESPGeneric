# Stage 10 â€” OTA and firmware distribution

Independent opt-in OTA for ESP32-S3 and ESP32-P4, including headless,
no-PSRAM builds. Existing providers and all default compositions are retained.

| Increment | Scope | Status |
| --- | --- | --- |
| 10Aâ€“10C | OTA lifecycle, A/B layouts, read-only compatibility discovery | Complete; CI 52596285578 green |
| 10Dâ€“10F | Native flash streaming, verification and cancellation | Complete; covered by signed native streaming in later CI |
| 10Gâ€“10I | Signed release metadata, identity and version policy | Complete; Fast CI 52605313555 green |
| 10Jâ€“10L | HTTPS download and connectivity coordination | Complete; Fast CI 52611848725 green |
| 10Mâ€“10O | Local storage and trusted local streaming | Complete; Fast CI 52615500406 green |
| 10Pâ€“10R | Trial acceptance/rollback, power and lifecycle coordination | Implemented; Fast CI pending |
| 10Sâ€“10U | Management, optional web panel and release packaging | Planned |
| 10Vâ€“10X | Edge cases, budgets, regression and closure | Planned |

## 10Aâ€“10C: read-only foundation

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
until 10Pâ€“10R integrates OTA admission and sleep guards.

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

## 10M-10O: local files and trusted local source streaming

Two independently selected optional extensions:
- ota-stream depends only on ota. It provides a synchronous trusted
  owner-task source adapter for arbitrary local pull streams, including
  a local transport implemented by the integrator. No storage, network,
  display, timer, queue or extra task dependency.
- ota-local depends on ota-stream and storage. The caller explicitly
  selects a mounted internal FAT, SD-SPI or SDMMC volume and two canonical
  volume-relative paths (the 148-byte EGU1 manifest and native app binary).
  Neither a concrete storage driver nor any network feature is implied.
  Existing OTA-only and HTTPS compositions are unchanged.

Both use the same signed release metadata, compiled public key, exact
composition/layout compatibility and strictly newer version checks.
No unsigned or local trust-key bypass, no automatic discovery, file
mutation, mount, format, remount, boot activation, or reboot.
Prepare the signed manifest and image with the existing offline signing
tool from the matching build composition, and copy them onto the chosen
volume. If a large image does not fit the internal FAT volume, use a
removable volume; no partition change is introduced.

### Explicit owner-task APIs

eg_ota_stream_install accepts a signed manifest and trusted source with
open(exact signed image length), read and close callbacks. The source
opens only after authentication and token reservation. Every attempted
open is followed by exactly one close, including partial-open failure.
A source must certify complete release or return a cleanup error; it
must not reenter lifecycle/OTA APIs. Short successful reads coalesce into
aligned 1024-byte chunks. Zero progress before the expected end, excess
bytes, overreported byte counts and I/O errors fail closed. Exactly one
EOF probe follows the final signed byte. Close completes before native
finish. Errors cancel only the owned OTA token, retaining primary and
cleanup diagnostics. Existing source ownership can be represented by a
caller-defined open/close pair but no resources are implicitly inherited.

eg_ota_local_install uses Storage Manager file tokens, one read-only
handle at a time. A caller reserves a dedicated OTA owner ID (M_OTA in
the core application); preexisting handles for that ID are rejected.
The adapter validates manifest path/type/size, checks actual opened
length and rewinds, reads exact bytes with an EOF probe, then closes.
Only after signed admission is the image statted/opened. The opened
image length is checked again before the first flash write, and exact
EOF, native image verification and signed payload digest are required.
No file handle is held across the transition from manifest to payload.
Other owner IDs are not closed, nor is the volume unmounted. A failed
close uses existing Storage Manager quarantine; no uncertain native
handle is retried. This may affect other users of a quarantined shared
volume by design. Media removal is a provider I/O error, not a separate
card detection task.

One caller-provided 1 KiB scratch buffer and a 148-byte manifest on the
local call stack. Local file coordination is <=16 bytes on 32-bit native
targets; result <=24 bytes. No manager-owned firmware buffer or retained
source contexts. General source callbacks and native filesystem IO are
synchronous and may block; no hard IO timeout is claimed. No user-facing
download command is exposed yet. Successful images remain STAGED;
trial acceptance, rollback and power/lifecycle admission are 10P-10R.

### Native and host validation

Retain the six earlier OTA cases and ten Fast CI baseline cases; append
four native cases: S3/P4 ota-stream without storage, S3 ota-local with
internal FAT + SD-SPI, P4 ota-local with internal FAT + SDMMC. All previous
233 case identities and limits are retained. For ota-stream, measure
against signed OTA-only values in green CI 52611848725 (S3 binary 210576,
image 210467, DIRAM 49799; P4 binary 231952, image 231640, DIRAM 69034) and
allow 8 KiB linked binary/image and 512 bytes DIRAM growth. For dual-volume
ota-local, provisionally use earlier dual-storage case ceilings plus
64 KiB binary/image and 2 KiB DIRAM to account for the signed OTA writer
and adapters. These are regression limits, not observed runtime heap/stack.

Host tests exercise both targets, the real Storage Manager and all
three logical provider kinds with fake media and OTA core callbacks.
Coverage includes read-only mounts, path validation, manifest and
image size changes, directories, fragmented reads, EOF, bad counts,
partial open cleanup, competing owners, invalid OTA state, dispatch
reentry, source cleanup and OTA verification failure/quarantine. Previous
host cryptographic and native writer tests remain intact. Native CI
checks feature linkage/absence, partition identity, and size budgets.
Physical SD removal, actual flash installation and peak runtime
heap/stack still require target hardware qualification.

## 10P-10R: optional activation, trial policy and power admission

Select ota-activation explicitly; it requires only ota and works on
both targets without a network, storage, display, PSRAM or Power Manager.
A staging-only build still has no activation/rollback entry points. All
OTA source extensions can be composed separately. No new task, timer,
persistent setting, flash partition, activation checkpoint or auto-update.

### Native activation and trial lifecycle

- eg_ota_activate takes the exact live STAGED token and caller-owned
  scratch of at least 256 bytes. Buffers of 1024 bytes or more use 1 KiB reads.
  Smaller buffers use 256-byte reads. Requires valid running native metadata, same running
  and selected boot slot, and the previously signed length/digest.
  Re-read the actual inactive partition's exact payload using native
  partition reads and compare full SHA-256 against the verified manifest.
  Recheck slot identity and native state immediately before
  esp_ota_set_boot_partition. On success verify the native selected slot
  and NEW state, then record ACTIVATED (restart required). No reboot is
  initiated by selection. No stale-token activation, implicit activation,
  rollback to arbitrary slots, resume, or offset write.
- Initial erased metadata is initialized VALID by the pinned bootloader
  when provisioning the first native app. On a trial boot, discovery
  recognizes the SDK PENDING_VERIFY state. Unknown/invalid native state
  admits no install, acceptance, or coordinated sleep.
- eg_ota_trial_accept requires an explicit trusted healthy decision
  (normal lifecycle boot and application self-tests), an IDLE running
  PENDING_VERIFY trial and matching native boot slot. It uses the native
  mark-valid API and checks the resulting VALID state. No acceptance
  solely because the firmware reached app_main; safe/degraded boot never
  automatically confirms an image. app_main logs that a trial is pending.
- eg_ota_trial_reject only accepts a running PENDING_VERIFY trial and
  requires the SDK rollback-possible check. Marks the native trial INVALID
  using the no-reboot SDK API, checks that the other slot is selected and
  reports ROLLBACK_SELECTED. The trusted caller must coordinate orderly
  shutdown and explicit restart. Successful activation/rejection is never
  automatically rebooted by these APIs. A reset of an unconfirmed trial
  invokes native bootloader rollback (PENDING_VERIFY becomes ABORTED).
  If no rollback target exists, explicit rejection is refused. No timed
  automatic acceptance/reboot, and no eFuse anti-rollback/secure boot
  claim; bootloader recovery is not an independent security boundary.
- Metadata mutation errors or inconsistent read-back quarantine the OTA
  owner and clear readiness. No retry or release of uncertain state.
  Pre-selection payload hash/IO failure discards STAGED and safely releases
  its resources. Selected images cannot be cancelled by stale tokens.

### Optional native power/lifecycle coordination

If Power Manager is separately selected, OTA's existing manager ID owns
one idempotent NO_SLEEP hold using the shared native locks. The OTA
manager initializes independently and binds after Power Manager start.
An admitted authenticated write holds NO_SLEEP through staging and
selection. An unconfirmed/unknown boot state holds NO_SLEEP until trial
acceptance or orderly shutdown. Cancellation, verified failure or
acceptance releases only OTA's hold. Unexpected abort or power-release
failure retains ownership and quarantines; lifecycle keeps dependencies.
No performance-profile override, additional lock allocation, automatic
radio/storage shutdown or new manager ID.

The existing Power Manager peer guard also rejects sleep during writing,
staged/selected images, unknown/pending/rejected trials, quarantine,
cleanup or unavailable OTA lifecycle. Only an idle, valid, fully
coordinated composition can sleep. The composition allowlist admits
OTA transport modules only with ota-activation; prior staging-only
compositions remain conservatively sleep-ineligible. The user Power
Saving ON/OFF setting remains unchanged. All APIs belong to the existing
owner task. Main does not auto-confirm/reboot, and user-facing explicit
approval/restart integration is deferred to management stages. An orderly
OTA shutdown releases the hold and discards boot-local state; on a
selected image the native boot metadata continues to apply at next boot.

### Regression and budgets

All previous 237 identities and limits remain intact. Append four
no-PSRAM native cases (activation-only and activation + Power Manager
on each target). Fast CI covers these, ten earlier OTA cases and ten
baseline smoke cases. Activation-only provisional limits relative to
measured OTA-only CI 52611848725: +16 KiB binary/image and +512 B DIRAM.
Activation + power allows +64 KiB binary/image and existing power DIRAM
ceiling plus measured OTA DIRAM delta plus 1 KiB. These are linked
size gates, not runtime peak measurements.
Host tests use real signed manifest/hash and native API stubs to cover
both slots, stale token, altered/missing staged bytes, bad boot selection,
pending/unknown boot, deliberate acceptance and rejection, absent
rollback target, power hold acquisition/release faults, no-power path,
and quarantine. Existing tests cover native PM behavior. Native CI
requires selected activation functions and forbids immediate-reboot
rollback/resume linkage. Physical reset, brownout/boot failure and
rollback qualification on S3/P4 remain pending.

## 10S-10U: OTA management, read-only panel and release distribution

- Explicit ota-management selects OTA activation and the existing Management
  Manager, not a separate manager/task. A 32-byte versioned LE status
  snapshot reports ready, progress, trial, running/boot/inactive slots,
  restart readiness, live token, image/written bytes, error/cleanup and slot
  size. Local operation IDs 20 (status) and 21 (five-byte command) are in a
  new local-only group. The persisted remote authorization mask remains
  unchanged; it cannot grant the OTA group. No writes authorized at boot.
- Local trusted commands: cancel or activate with the exact nonzero staged
  token; accept only with an explicit healthy decision AND normal lifecycle
  boot; reject with explicit confirmation. The native manager rechecks state
  and signature/hash policy. The activation handler borrows 1 KiB stack
  scratch only during the operation. No automatic trial acceptance.
- Separately select ota-console for physical headless console commands:
  `ota status`, `ota activate TOKEN`, `ota cancel TOKEN`,
  `ota accept healthy`, `ota reject confirm`, `ota restart confirm`.
  Each mutation temporarily grants only the local OTA group and restores
  policy. Restart is armed only after verified activation/rejection; type
  `exit` to cleanly close console ownership, recheck OTA state and shut down
  the existing lifecycle. A console/manager cleanup failure refuses restart.
  No new console task, endpoint, remote firmware write or reboot authority.
- With ota-console plus ota-local, copy firmware.bin and firmware.manifest
  to the root of an already mounted logical volume and use
  `ota install VOLUME`. This explicitly invokes the existing read-only
  storage/stream installer with a 1 KiB temporary buffer and reserved OTA
  owner; it returns the staged token, never automatically activates or
  mounts/formats the volume. HTTPS installs remain explicit owner-task calls
  with caller-provisioned URL/CA and existing connection lease policy.
- When ota-management and web-panel are both selected, the existing HTTPS
  panel has one additional read-only Firmware update status view using
  authenticated system-read operation 22. The local approval token is zeroed.
  No new URL, server, upload, remote activation, remote approval or restart.
  The ordinary panel is unchanged; only one CSP-protected flash page is linked.
- Offline distribution: `python -m tools.ota_manifest release --build BUILD
  --key PRIVATE.pem --output NEW_DIRECTORY` verifies the build artifacts,
  compares the private key's public point to the build's provisioned trust
  anchor, and creates only firmware.bin and its signed firmware.manifest.
  Output must not exist; the manifest is written last. No key, bootloader,
  partition table, settings, automatic publishing or unsigned fallback.
  Host the exact files over HTTPS or copy them to local storage. Device-side
  signature, compatibility, version and image verification remain authoritative.

Four new native composition cases per target cover management-only,
console-only, console + local flash storage and management + web panel.
All 241 prior IDs and regression limits are retained (249 total).
Provisional new linked-size gates use previous case ceilings plus explicit
feature headroom; actual measurements and target peak stack/heap are to be
reviewed in closure. Existing no-OTA compositions do not gain resident state,
OTA commands, remote operations or panel content. Hardware qualification
of power-loss recovery, trial self-tests and orderly restart is still pending.

## 10V-10X: final OTA regression and closure

### State and failure hardening

- Unexpected running/boot/inactive slot identity drift during an authenticated
  write or finish aborts the owned native handle, invalidates the cached trial
  state and retains the optional sleep hold until orderly shutdown. Admission
  remains closed until fresh native discovery; no blind retry. Unexpected
  state or slot drift before or during staged flash read-back quarantines OTA,
  even if boot selection has not yet been attempted. A selected activation or
  rollback cannot be replaced by another begin request.
- Local/stream and HTTPS results report native OTA quarantine cleanup errors
  even when an admission failure did not allocate a new token. Source/lease
  cleanup still takes place in the existing owner task; unrelated owners are
  preserved. Regressions cover no-token cleanup faults, native metadata drift,
  retained power holds and refusal to activate on uncertain metadata.
- No new persistent data, background task, timer, lock, buffer or manager.
  The existing <=384 byte OTA resident ceiling and 1 KiB adapter scratch
  remain unchanged. Physical-console approval and authenticated web read-only
  status remain distinct; no remote upload, approval or reboot.

### Measured budgets

Run 52625831438 built all 22 OTA configurations. Twenty passed their
native budgets; both console-only configurations exceeded their provisional
DIRAM ceiling. Their actual binary and DIRAM sizes are shown below.
The console links the native RX driver and management policy; compared
with management-only, its measured DIRAM delta is 4,568 bytes on S3 and
5,922 bytes on P4. Correct only those two underestimated DIRAM ceilings
to measured +512 bytes (55,055 and 75,644 respectively). All other
previous case limits remain intact.

| Configuration | S3 binary / DIRAM (bytes) | P4 binary / DIRAM (bytes) |
| --- | ---: | ---: |
| OTA only | 210576 / 49807 | 231952 / 69042 |
| OTA activation | 212816 / 49807 | 234480 / 69042 |
| OTA management | 214848 / 49975 | 236944 / 69210 |
| OTA console | 234272 / 54543 | 261488 / 75132 |
| OTA console + local flash | 296256 / 56355 | 332000 / 77516 |
| OTA web panel | 485696 / 56307 | 547904 / 76306 |
| HTTPS download | 775040 / 86107 | 610176 / 79750 |

The independent stage10_final_reference records measured binary/image/DIRAM
for every prior OTA case, with a 4 KiB binary/image and 512-byte DIRAM
growth fence intersected with each existing ceiling. These values are from
actual native linked-size output, including the two failed size gates;
not runtime peak measurements. No non-OTA case limits changed.

Add one all-source headless, no-PSRAM case per target (ota-complete):
HTTPS download + local flash/stream + activation + management + Power
Manager, native Wi-Fi on S3 and native Ethernet on the reference P4.
Both use the 1 MiB A/B slots, no server, serial, display or touch.
Provisional coexistence gates use prior measured HTTPS sizes +128 KiB
binary/image and +20 KiB DIRAM; actual limits must be confirmed by CI.
All 249 previous case identities remain available (251 total); closing
Fast CI includes 24 OTA cases plus 10 baseline smoke builds.

### Qualification boundary

Stage 10 software implementation is complete with closing native CI pending.
No default layout changes; signed OTA requires explicit feature selection,
initial A/B provisioning, matching trusted key, and compatible newer image.
A firmware running a different build composition must be provisioned by
the ordinary flash workflow rather than bypassing the compatibility hash.
Deployment still needs physical S3/P4 qualification of flash interruption,
unconfirmed trial reset, explicit rollback, media removal, native TLS,
peak heap/stack and power behavior. Do not confuse linked DIRAM and image
gates with actual free runtime heap or battery consumption.

## 10Y-10AA: independent single-slot recovery strategy

A new opt-in `ota-single` feature selects layout version 2 (single-v1).
Existing no-OTA and A/B v1 profiles, manifests, partitions and budgets are
unchanged. The first independent layout supports every existing >=4 MiB
flash variant: a 512 KiB factory recovery slot, one 3 MiB OTA application
slot, isolated settings and OTA metadata. It moves eg_config; provision
on a spare compatible board, not over a live installed layout. Internal FAT
is incompatible with this initial layout; removable-storage adapter,
larger layout choices and unified management follow later. The normal
single-slot image contains boot-selection/explicit healthy acceptance APIs
only, not application flash-write operations. There is no implicit reboot,
health acceptance or recovery selection; callers must quiesce the lifecycle
before selecting recovery. Single-slot images are release-only: the normal
frontend refuses flash and native flash targets fail intentionally.

The independent factory recovery project links native OTA, SHA256/P-256,
NVS and physical UART0 only, with no display/network/PSRAM. On the exact
factory layout it accepts a signed 148-byte layout-2 manifest and a
paced 1 KiB stream. It checkpoints the authenticated manifest in a separate
NVS namespace before erasing application flash. Subsequent retries must
match the same signed identity/hash or be strictly newer, never older than
the provisioning baseline. Missing/corrupt checkpoint initialization is
not erased to recover; a genuinely missing checkpoint allows initial
provisioning at the configured baseline. This is not an eFuse floor;
physical NVS erasure can reset it to the provisioning baseline.
Each transfer checks factory running/selected status, exact image size,
target header, payload hash, native image verification, descriptor version
and actual flash readback before selecting the application and restarting.
A failed transfer leaves factory recovery selected; uncertain cleanup
refuses further writes until reset. Factory is never an OTA write target.

### Development provisioning (not hardware qualified)

1. Build a normal image with `--feature ota-single`; set its
   `CONFIG_EG_SINGLE_TRUST_KEY_HEX` public anchor with native menuconfig
   and choose a canonical release version. Rebuild through the frontend.
2. `python -m tools.single_recovery build --app-build BUILD` builds the
   separate recovery firmware using the exact resolved compatibility,
   baseline version and public key. Native CI uses an explicit empty-anchor
   compile-only test; empty anchors cannot install and the host refuses
   to provision them. The recovery project has its own isolated SDK config.
3. Only after verifying layout, hardware and backups, explicitly
   `python -m tools.single_recovery provision --app-build BUILD --port PORT`
   flashes the factory bootloader/table/recovery/empty otadata. It does not
   flash the main image or erase the entire device.
4. The existing `tools.ota_manifest release` command creates the signed
   layout-2 binary/manifest pair. `python -m tools.single_recovery send
   --port PORT --release DIRECTORY` sends it over the physical UART0
   maintenance connection (not ROM USB flashing). It requires pyserial,
   supplied by the SDK environment. Recovery validates independently.
5. The trial application must explicitly call eg_ota_single_accept(true)
   after trusted health validation; no default automatic health policy
   or UI/serial acceptance frontend is introduced in this group.
   A normal trusted owner can select recovery with
   eg_ota_single_select_recovery() and perform orderly shutdown/restart.

HTTPS URL, SD staging/recovery, unified health policy and management
frontends remain 10AB onward. The initial single-slot path does not retain
a full previous image. Recovery-native rollback/reset, NVS interruption,
physical UART, actual peak stack/heap and deployment-specific flash
qualification require hardware testing. Linked checks bound main firmware
growth and the factory binary to 512 KiB with linked DIRAM <=96 KiB S3 /
128 KiB P4. Those are provisional CI gates, not measured runtime memory.
Two new native configurations independently compile main and recovery
for both processors; the 251 existing native cases are retained (253 total).


## 10AB: authenticated SD staging, native recovery and firmware backup

The initial SD workflow prepares a removable-media release without changing
any native firmware composition, flash partition, runtime allocation, or
existing A/B and single-slot boot policy. Use the generated independent
recovery build directory (containing `identity.json`) as the deployment
identity. A real provisioned public anchor is required; an empty CI anchor
cannot stage releases.

```sh
python -m tools.single_recovery stage-sd --recovery-build RECOVERY_BUILD --release RELEASE --card SD_ROOT
```

The host checks the exact layout, board/composition compatibility, minimum
provisioning version, P-256 signature, native S3/P4 image header and version,
length and SHA-256. It writes `EGUPDATE/firmware.bin` in bounded chunks,
flushes and verifies the staged image, and writes `firmware.mft` last. Both
names fit FAT 8.3. An existing directory is never overwritten; an incomplete
folder after power loss must be inspected and explicitly removed before
restaging. Safely eject the card after staging. `--backup` instead archives
an authenticated release in `EGBACKUP`, without modifying `EGUPDATE`.
It is not a snapshot of current flash, NVS or user files and not an authorization
to restore an older release.

For development, `tools.single_recovery send --release SD_ROOT/EGUPDATE
--port PORT` accepts the staged pair using the existing paced UART path.
The independent recovery still enforces its live checkpoint and all original
signature, target, size and hash checks. Host staging does not advance the
checkpoint or select a boot partition. A staged older image may still be
rejected by the live device version policy.

### Optional native SD recovery (no UART host needed after provisioning)

Select a real, explicitly verified v2 board profile declaring a dedicated
`storage-sdspi` or fixed-3.3 V `storage-sdmmc` device. Recovery selects one
binding by its logical device ID, not guessed pins or the generic board
profile. Application drivers do not need to be started in factory recovery.
Build/provision the independent image using:

```sh
python -m tools.single_recovery build --app-build BUILD --sd SD_DEVICE_ID
python -m tools.single_recovery provision --app-build BUILD --sd SD_DEVICE_ID --port PORT
```

The second command is initial provisioning, not an update command. It
rewrites boot metadata: do not use it as an in-service update or repartition
an existing device without backups. Leaving `--sd` out keeps the UART-only
recovery image (no FatFs or SD driver linked). Both variants retain the
same 512 KiB factory and 96/128 KiB linked-DIRAM gates. The optional recovery
mounts one FAT volume with at most two files and no auto-format, uses a
conservative 400 kHz interface clock, and has one 1 KiB shared stream buffer.
No main-application memory, radio, display, PSRAM or partition changes.

**Legacy manual SD recovery (superseded by 10AI for paired `firmware-sd` only):** stage a newer compatible signed release in `EGUPDATE`,
insert the card, and use the trusted existing `eg_ota_single_select_recovery()`
API followed by orderly restart. Factory recovery independently checks the
full candidate signature, exact native header, version, size and SHA-256
before any application erase. If the device has an existing checkpoint,
it must find its exact authenticated current flash image (or its last pinned
restored image). It writes that image into `EGBACKUP/firmware.bin`, flushes
and rereads it, then writes and verifies `firmware.mft` last. A pre-existing
backup is accepted only if it is the exact authenticated image to preserve;
otherwise the update stops. Archive old backup directories before staging
subsequent releases; incomplete backups require inspection and explicit
removal. Initial provisioning with no checkpoint has no earlier image.

Only after candidate and backup verification does recovery atomically store
both the new signed high-water manifest and exact prior manifest in the
existing checkpoint NVS key. The old 148-byte checkpoint format is supported;
the optional pair is 296 bytes. The app writer uses the same native OTA
writer and checks the stream and flash again. It closes and unmounts the
card before selecting the trial app. If any step fails, factory stays
selected. A failed trial is not automatically retried: equal-version SD
retry needs an explicit empty `UPDATE.REQ` file in the card root, which is
consumed before writing. Only the exact high-water image can be retried.

**Restoration:** insert the card containing the device's exact `EGBACKUP`
and place an empty `RESTORE.REQ` file at the root. Enter factory recovery
(or restart if already there). The marker is consumed before any erase.
The backup must pass independent signature, exact pinned identity, header,
length and payload checks; arbitrary signed older images are not allowed.
The high-water version is never lowered. A restored image still enters
native trial boot and requires explicit healthy acceptance. If media/write
failure occurs, re-create the request only after correcting the problem.
Do not set both markers simultaneously. A failed restoration does not loop
without a new explicit request. The UART fallback remains available for
same/newer signed releases; a newer UART install deliberately clears SD
backup authorization because it did not create a verified backup.

This backs up firmware only, not NVS, application data or external files.
No general-purpose downgrade, recovery self-update, flash encryption/eFuse
policy change or automatic health decision is introduced. Physical card
removal, reset at each flash/NVS step, bootloader fallback and runtime
stack/heap measurements still require S3/P4 hardware qualification. Fast
CI builds the ordinary recovery on both targets and additional synthetic
S3 SDSPI / P4 SDMMC recovery variants (empty trust anchor, never provision).
Host fault tests exercise both processor header paths and the native install
transaction with simulated flash/NVS and real file/hash operations.


## 10AC: unified activation, trial boot and health policy

The optional `eg_firmware_common` facade is linked only by `ota-activation`
(A/B) or `ota-single` (independent factory recovery). Ordinary builds and
A/B staging-only builds do not include it. Existing layout identities,
partition tables, manifests, SD backup/restore authorization, native A/B
writer and power locks are unchanged. Neither strategy gains a background
worker, timer, heap allocation, automatic confirmation or implicit restart.
The boot-local facade is bounded to 12 bytes on both 32-bit processors;
normalized status is at most 8 bytes. The A/B activation buffer remains
caller-owned 1 KiB; single-slot activation requires no image buffer.

Bind a zero-initialized, owner-task `eg_firmware_t` once per boot with
`eg_firmware_ab_bind(&firmware, &ota)` (existing initialized OTA manager) or
`eg_firmware_single_bind(&firmware)`. Adapters are mutually exclusive at
composition time; no runtime switching. The common calls are:

| Operation | A/B | Single-slot |
| --- | --- | --- |
| `eg_firmware_status` | Native-checked active/boot slot and staged, trial or restart phase | Native-checked app/factory selection and trial phase |
| `eg_firmware_activate` | Existing authenticated staging token and scratch, rehash then choose inactive slot | Zero token, null/zero scratch, select verified factory recovery only from a valid app |
| `eg_firmware_accept` | Explicit healthy trial confirmation and existing power-hold release | Explicit healthy trial confirmation, with native state readback |
| `eg_firmware_reject` | Native rollback if SDK confirms it is possible | Select verified factory recovery; no automatic SD restore |
| `eg_firmware_restart_ready` | Verify actual selected boot slot and expected native state | Verify factory selected by this owner, not an external/uncertain selection |

Activation and acceptance require a completed, idle normal lifecycle with
all boot-enabled managers still active and error-free. Safe/degraded boots,
shutdown, in-progress lifecycle transitions and event callbacks cannot
approve firmware. `eg_firmware_health_t` carries boot-local required,
passed and failed check masks; `EG_FW_CHECK_SELF_TEST` is mandatory, and an
application may add further checks. Missing results remain waiting, failed
results are not accepted, malformed masks and blocked lifecycle are refused.
The owner explicitly runs the appropriate self-tests for its board/tools
and supplies the evidence; no display, network or sensor is universally
required. There is no automatic acceptance based on uptime or lack of a
crash. The native trial must still be pending at the point of confirmation.

Rejection is deliberate and can be requested in safe/degraded boot when the
selected backend is available and the lifecycle owner is idle. If native
metadata or cleanup cannot be verified, no restart is armed. Single-slot
rejection goes to factory, retaining the high-water checkpoint; exact SD
restoration remains separately authorized by 10AB. Unconfirmed reset uses
the existing native bootloader fallback. The caller must perform orderly
lifecycle shutdown before restart. Resetting a quarantined facade in the
same boot is not supported. No new scheduled sleep is enabled for the
single-slot composition; A/B retains its current power coordination.

Existing A/B local management commands keep their wire format, staged
approval token, authorization and explicit `restart confirm` flow. Commands
now route through the common policy; the status packet remains cached
(no new metadata reads during web/status polling). Explicit restart
readiness is checked against live native metadata. Both strategy boot paths
report pending trials without confirming them. Legacy low-level trusted
owner APIs remain available for existing callers. A unified system/firmware
update tool and URL settings remain the next group, not an automatic UI or
remote mutation route in 10AC.

Host regressions exercise native state simulation on both processor targets,
missing/failed self-tests, safe/degraded and stopped lifecycle, stale token,
metadata drift, explicit reject, failed confirmation and restart readiness.
Existing 253 native cases and memory limits are retained; the fast planner
selects both OTA strategy families and baseline smoke, including optional SD
recovery compiles. Real bootloader rollback, power interruption and actual
runtime stack/heap still require physical S3/P4 qualification.


## 10AD — Unified firmware update tool and authenticated discovery

The optional `firmware-update` feature adds a trusted physical serial-console
interface to the existing unified firmware lifecycle. Select it explicitly with
`ota-https,ota-activation` for A/B or `ota-single` for recovery. It adds
`network` and `serial-console`; the board must also provide a ready station or
Ethernet default route for HTTPS. It does not start a radio, join a network,
run a web server, start a task or poll for updates. No source is set by default.
This is a headless-capable local tool; no graphical or remote mutation UI is
added in this increment.

Provision a release-server CA PEM (1–8191 bytes) at native configure time with
`-D EG_FIRMWARE_CA_FILE=/absolute/path/release-ca.pem` (idf.py CMake definition),
in the same isolated build directory as the rest of the profile. No CA is
embedded by default, and HTTPS commands then fail closed. Use the existing
`CONFIG_EG_OTA_TRUST_KEY_HEX` for A/B or `CONFIG_EG_SINGLE_TRUST_KEY_HEX` for
single-slot. The latter must match the independent factory recovery image.
CA trust authenticates transport; only the compiled P-256 deployment key
authenticates firmware. Keep private signing keys off-device.

Publish the signed pair from the existing release tool at
`BASE/firmware.manifest` and `BASE/firmware.bin`. The base URL is limited to 220
ASCII characters, HTTPS only, DNS/IPv4 host with optional port and simple
directory path (no credentials, queries, fragments, escapes or traversal).
Trailing slash is optional. The setting uses the existing dedicated config
partition, a versioned key in its own namespace, explicit NVS commit and
no write on unchanged values. It never changes signing keys or boot metadata.

| Local command | Effect |
| --- | --- |
| `firmware status` | Live strategy, phase, running and boot slot |
| `firmware source` | Read saved HTTPS base URL |
| `firmware source set HTTPS_BASE` / `firmware source clear` | Explicit persistent setting, normal boot only |
| `firmware check` | Fetch exactly 148 bytes over verified TLS, authenticate and validate compatibility, version and image size; report release version and length, no image request |
| `firmware stage confirm` | A/B only: independently re-fetch and authenticate manifest, stream image to inactive slot, verify and report token |
| `firmware cancel TOKEN` / `firmware activate TOKEN` | A/B only: explicit staged update control |
| `firmware recovery confirm` | Single only: select independent verified factory recovery, not the running app slot |
| `firmware accept healthy` / `firmware reject confirm` | Explicit trial health decision through 10AC facade |
| `firmware restart confirm` then `exit` | Re-read native selection, orderly shutdown, restart only if cleanup succeeds |

Discovery shares the existing HTTPS transport: exact response size, ready
connection ownership, bound interface, no redirects, transfer encoding or
compression, bounded I/O and cleanup. A/B uses the existing manifest admission
API; single-slot checks the same signed layout/compatibility identity, running
version and authenticated recovery high-water checkpoint. A corrupt or absent
checkpoint, missing key, invalid TLS, incompatible or non-newer release is
not reported as available. Recovery remains the final installation authority.
Discovery metadata alone does not prove the binary contents; installation
always revalidates the manifest, complete binary, digest and native image.
Single-slot download-to-SD is not added here: prepare the signed SD pair with
the existing host staging utility or use the recovery UART transport. The
application still contains no native flash writer in single-slot mode.

Memory: no new manager, resident URL/cache, task, polling or sector buffer.
The serial parser expands only in the selected composition (64 to 256 bytes);
discover uses bounded call-local URL/manifest buffers, and A/B streaming borrows
a single 1 KiB dynamic scratch buffer for the duration of the explicit request.
TLS uses existing dynamic SDK buffers. The opt-in firmware-tool composition
sets the existing main-task stack to 8192 bytes for synchronous TLS headroom;
no extra task or stack is created. All other compositions keep their stack
default. Single-slot CI cases never publish ordinary flash bundles. A
provisioned PEM adds at most 8192
flash bytes. The three added native CI compositions preserve all 253 older
cases (matrix now at 256), with provisional new-case ceilings based on existing
OTA measurements: S3 A/B and single (950272 image/bin, 120000 DIRAM), P4
single with native Ethernet (820000 image/bin, 115000 DIRAM). Existing ceilings
and Stage 10 closure fences remain unchanged. Host tests exercise both strategies
for both targets; existing P4 A/B native regression remains, but there is no
separate native P4 A/B firmware-tool composition within this matrix.


## 10AE and remaining Stage 10 closure — HTTPS-to-SD installation

Select optional `firmware-sd` with exactly one native `storage-sdspi` or
`storage-sdmmc` driver on a schema-v2 verified board. It brings
`firmware-update`, `ota-single`, `network`, `serial-console` and `storage`.
The selected SD device must be on a dedicated bus (fixed 3.3 V for SDMMC);
generic/unverified routing, no SD driver, two SD providers and A/B layouts are
rejected for this feature. A/B continues using the existing inactive-slot
HTTPS writer. Ordinary firmware-update and single-slot builds do not link
the SD staging code.

Provision the independent recovery image using the regular
`python -m tools.single_recovery build --app-build PATH` workflow.
For a firmware-sd build the verified application SD binding is automatically
pinned in recovery; an explicitly provided `--sd DEVICE_ID` must match.
The synthetic recovery override is rejected for this feature. Initial
provisioning, the compiled signing key and release compatibility identity
must match the feature composition. An existing device of another composition
requires initial provisioning, not a bypass of the compatibility checks.

With a ready STA/Ethernet default route, trusted HTTPS CA and signed release
pair, the local firmware tool offers:

| Command | Effect |
| --- | --- |
| `firmware check` | Authenticated read-only discovery (148-byte manifest) |
| `firmware stage confirm` | Authenticate the manifest, download the exact image through HTTPS to SD, reread/verify, publish the recovery-ready pair |
| `firmware sd verify` | Independently reauthenticate and reread the staged pair, no network or boot change |
| `firmware install confirm` | Reverify SD and select independent recovery only on success; does not restart |
| `firmware restart confirm`, then `exit` | Native selection readback, orderly lifecycle shutdown and restart |
| `firmware accept healthy` / `firmware reject confirm` | Explicit trial decision in the newly booted application |

The existing manual `firmware recovery confirm` remains available for
UART/host-prepared SD recovery. No native application writer is linked in
the single-slot composition. Recovery remains the sole authority for
backup, flash erase/write, image validation, boot selection and exact
backup restoration.

### Storage transaction and failure handling

The updater uses the existing Storage Manager's owner-task API and only
one removable SD volume. It requires no live handles, mounts only when
needed (writable for download, read-only for verification), and unmounts
only its own mount. An already-mounted writable card is left mounted,
with all staging handles closed. No formatting or automatic retry.

1. Fetch and authenticate the signed manifest (strictly newer than the
   running version and the authenticated high-water checkpoint).
2. Refuse pre-existing `EGUPDATE`, `EGSTAGE`, or root `UPDATE.REQ` /
   `RESTORE.REQ` markers. With legacy recovery also refuse existing backups.
   With paired 10AI recovery, backups may coexist with staging; only independent
   recovery may retire verified obsolete pairs (see 10AI).
3. Create a new `EGSTAGE` directory and exclusively create its image file.
   Stream at most 1 KiB per chunk, requiring exact Content-Length, verified
   TLS, a leased ready route, and no redirects, encoding or chunked response.
4. Close/flush, reopen, check exact length, native chip/header/version and
   SHA-256 from SD contents. Write the signed 148-byte manifest as the last
   file, close and reread. Publish by same-volume directory rename
   `EGSTAGE` to `EGUPDATE`; the factory only recognizes the latter.
5. On failure remove only the newly owned temporary files, never an old
   candidate/backup. Uncertain cleanup is reported; partial directories
   remain for explicit inspection. No error, including card removal,
   write/close/unmount/lease failure, grants activation. A failure after
   rename can leave a published pair, which must pass a new verification
   before install confirmation.

FAT rename is not a power-loss transaction; independent recovery still
authenticates the manifest, validates the complete binary before erase,
backs up the authenticated running image, and revalidates written flash.
If a verified pair is present when factory is entered by another explicit
or fallback path, the existing recovery admission policy applies.
The staged image is not proof of successful installation or healthy trial.
Direct HTTPS endpoints must serve a fixed-length response (redirecting
release URLs are not accepted). No auto-network connect, auto-update,
automatic health approval, remote mutation UI or downgrade override.

### Resource and CI closure

The transfer borrows one 1 KiB on-demand scratch buffer; the SD coordinator
is at most 20 bytes of call-local state on either 32-bit target. Only fixed
paths, a single native file handle at a time and bounded manifest/hash
buffers are used. No resident image, manager, worker, polling, cache or
additional stack allocation beyond the previous 8 KiB firmware-tool main
stack. Temporary FatFs/TLS allocations are owned by the existing providers.

All 256 pre-existing native compositions and measured limits are retained.
Three additional cases cover S3 Wi-Fi + SDSPI, P4 Ethernet + SDMMC (compile-only
verified-routing fixtures), and P4 native Ethernet + A/B firmware tool.
The new SD cases use provisional image/bin ceilings of 1,050,000 / 950,000
bytes for S3/P4 and linked DIRAM ceilings of 130,000 / 125,000 bytes,
respectively. The independent recovery retains its earlier 512 KiB slot
and recovery size gates. The P4 A/B tool inherits the previous P4
firmware-tool ceiling. Native CI is sharded at 256 jobs without removing
coverage; fast runs remain one shard. Single-slot main images are never
published as ordinary flashing bundles.

Host fault tests cover both processor headers, signed admission, incomplete
streams, network loss/cleanup, hash and image-header mismatches, short
reads/writes, existing files/backups/markers, busy/no/multiple SD, mount
ownership, close/unmount quarantine, verification and explicit recovery
selection. Actual SD media/power interruption, bootloader rollback,
provisioned TLS peak heap and stack high-water still require hardware
qualification. Stage 10 implementation is complete; native CI and physical
qualification are separate validation gates.


## 10AF / 10AH - one-step update and opt-in automatic trial health

The existing `firmware-update` and `firmware-sd` selections retain their
partition layout, compatibility identity, native writers and individual
manual commands. The new local commands are composition-specific:

| Command | Effect |
| --- | --- |
| `firmware check` | Authenticate release metadata, with a temporary manager-owned ready uplink lease |
| `firmware update ab confirm` | A/B only: fetch and verify the release, stage inactive slot, release uplink, rehash/activate, exit the console and restart after orderly shutdown |
| `firmware update sd confirm` | SD only: fetch and stage signed pair, release uplink, reread SD and select recovery, exit the console and restart after orderly shutdown |
| `firmware health auto` | Read the persisted automatic trial policy (default OFF) |
| `firmware health auto on` / `firmware health auto off` | Explicitly change the automatic trial policy; no write on unchanged value |

No fallback to a different method, no radio-mode override, no automatic
update at boot, and no restart on a failed transfer, verification, lease
release, console close, live boot-selection check or lifecycle shutdown.
A/B cancellation is limited to the operation's still-staged token. Existing
manual `firmware stage`, `activate`, `install`, `restart`, `accept` and
`reject` remain available. The 10AI paired SD recovery rules below supersede the manual
directory/archive policy only when the matching recovery is provisioned.

The coordinator acquires only its exclusive M_OTA lease through the existing
connection manager. An already connected STA or Ethernet default route may
be used. If no default route exists, an eligible Ethernet provider in an
already allowed AUTO/ON mode may be acquired for up to 15 seconds; a disabled
provider is never enabled, and an unconnected Wi-Fi station still needs its
explicit RAM-only profile. The transfer adapter borrows this lease rather
than duplicating or releasing it, and continues to check the live interface,
IP and connection generation. The caller releases only its owned lease
before boot selection. No task, polling service or additional image buffer.

Automatic trial health is explicitly enabled in the existing firmware NVS
namespace (a two-byte versioned string value). Manual acceptance remains the
default. Only a native PENDING_VERIFY image with enabled policy arms one
30-second ESP timer before lifecycle initialization; normal/manual boots
create no timer. At successful lifecycle completion the owner samples the
existing required/boot manager evidence, valid normal config and current
internal heap (at least 16 KiB free and 4 KiB largest block) four times over
three seconds. No Wi-Fi link, display, optional unselected device or wall
clock is required. All checks must pass, the timer must stop/delete cleanly,
and the native trial must still be pending for automatic acceptance. Health
failure attempts the existing backend rejection and orderly shutdown, then
resets the unaccepted trial. If the owner stalls during initialization or
health checks the one-shot timer resets the trial; hardware watchdog and
actual bootloader fallback still require device qualification. This is not
an application-specific functional test or protection from arbitrary total
CPU/timer-service failure. Timer setup failure leaves manual acceptance
available rather than accepting on missing evidence.

### 10AG - Optional SD-less HTTPS recovery

Select `firmware-recovery-https` with at least 8 MiB flash and S3 native
Wi-Fi or verified P4 IP101 RMII Ethernet. The separate, incompatible
`single-net-v1` partition layout provides 2 MiB independent factory recovery,
3 MiB application and dedicated configuration/boot metadata. Initial USB
provisioning must flash the matching recovery, bootloader and partition table;
no in-place migration from another layout is supported. The original 512 KiB
UART/SD recovery is unchanged. Network and SD recovery profiles conflict.

Provision the release signing key and HTTPS CA in the application build and
matching recovery. Set a release directory with
`firmware source set https://example.org/releases/device`, then inspect it
with `firmware check`. S3 requires explicit recovery-only WPA2 credentials
from a trusted physical console: `firmware recovery wifi HEX_SSID HEX_PASSWORD`
(hex is encoding, not encryption). Credentials are separate from the main
Wi-Fi configuration, stored in NVS, and require flash encryption for at-rest
confidentiality. P4 uses verified wired DHCP; companion radio, static IP,
open/enterprise Wi-Fi and captive portals are not supported.

`firmware update single confirm` verifies the signed manifest using the
normal connection manager, persists the exact release and URL, selects recovery
and requests orderly restart. Recovery independently validates the signature,
compatibility, version and checkpoint, starts the selected uplink, obtains time
if needed via bounded SNTP, validates TLS CA/hostname and rejects redirects.
It reads and hashes the complete image in 1 KiB chunks before erasing app flash,
then downloads that exact image again with signed hash, native and physical
readback verification. No full-image RAM buffer or PSRAM is required.

The request is consumed before trial activation so a rejected trial cannot
loop. A reset following interrupted installation can retry the pinned release.
Physical signed UART maintenance remains available. No old-image rollback is
possible after erase without another slot or SD backup; independent recovery is
the repair path. New native CI cases enforce a 1.25 MiB recovery binary and
160 KiB linked DIRAM ceiling; hardware testing of runtime TLS heap, DHCP/SNTP
and power interruption is still necessary.

The existing 259 native cases and memory ceilings are retained, plus two network recovery cases. Host faults
cover owned/borrowed connections, no eligible uplink, bounded connect wait,
cleanup and activation failures, different strategy refusal, persistent
manual/auto policy, heap thresholds and native trial timer failures. Physical
trial acceptance, timeout and bootloader fallback are separate hardware gates.


## 10AI — Paired SD backup rotation and automatic restoration

The optional `firmware-sd` composition now provisions recovery ABI 0.0.2.
It retains the existing 512 KiB factory recovery, 3 MiB application slot,
signed manifest and checkpoint formats. The application detects that ABI
from the factory partition descriptor; an older 0.0.1 recovery continues
using the original manual backup/archive policy. Explicit standalone
`--sd` maintenance recovery without the paired feature stays manual.
Existing 0.0.1 devices need one matching recovery provisioning operation
over USB to gain the new behavior; an application-only HTTPS update cannot
replace its independent factory recovery. Preserve the existing checkpoint
and partition layout when provisioning an already installed device.

- Before overwrite, verify the candidate and authenticate the running flash
  against the high-water checkpoint or its exact authorized restored image.
  A plausible existing app without a signed checkpoint is refused; blank
  initial provisioning has no earlier image to back up.
- Use at most two fixed FAT-compatible backup directories: `EGBACKUP` and
  `EGBACK2`. Reuse an exact verified backup if available, prefer an empty
  slot, otherwise reclaim only a fully verified older pair that is **not**
  the checkpoint-authorized backup. The manifest is written and flushed
  last; verify the completed backup before persisting a new checkpoint.
  No format, recursive delete or unrelated file removal. Unknown or partial
  backup directories are left for explicit inspection; full or failed
  media prevents erase rather than proceeding without a backup.
- Before writing the application, commit the new checkpoint and a 32-byte
  trial marker (`sd_trial_v1`) bound to the new signed image digest. The
  marker is durable across install interruption or failed native trial.
  If interrupted before marker commit, the application has not been erased;
  the exact pinned release can be manually retried with `UPDATE.REQ`.
- On the next factory recovery boot with that marker, independently verify
  and restore only the exact prior signed image from either backup slot.
  A missing, unreadable, corrupted or substituted backup never authorizes
  an erase. Restoration can retry after a reset if interrupted; after a
  verified write the marker is cleared before trial selection, preventing
  automatic reinstall loops. A restored application still enters the native
  trial state; manual or configured automatic health acceptance applies.
- Native acceptance clears the marker after checking actual VALID state.
  A healthy application's deliberate factory selection also clears any
  stale marker; explicit rejection leaves it armed. Explicit physical
  `RESTORE.REQ`, `UPDATE.REQ` and authenticated UART maintenance remain
  available. A newer UART installation does not authorize an SD backup.
- Retire only the exact verified staged pair after install or automatic
  restoration to allow the next seamless download. Interrupted cleanup may
  require manual removal of the affected reserved stage directory. The
  high-water version never decreases, even after restoring an older image.

No application data, NVS settings, unrelated SD files, signing policy,
partition size, or existing A/B/direct HTTPS implementation is changed.
The storage overhead is at most two backup images (up to 6 MiB) plus one
staged candidate (up to 3 MiB), metadata and filesystem overhead. Runtime
uses the existing 1 KiB stream buffer and fixed-size manifest records.
Automatic restoration adds no task, timer or polling loop.

## 10AJ — Unified firmware tool

After selecting and initially provisioning the matching build profile, use:

```text
firmware method
firmware status
firmware source set https://example.org/releases/device
firmware check
firmware health auto on
firmware update confirm
```

The health setting is optional and defaults to manual. The generic update
command uses only the provisioned strategy: A/B, SD-assisted, or SD-less
HTTPS. Manual-only recovery reports that no unattended method is available.
The older explicit strategy commands remain valid and cannot silently
switch layouts. Status reports current version, actual method, native
phase, boot/restart selection, CA provisioning, trial health policy and
SD automatic-restoration capability. Existing stream and recovery progress
and errors are reported at the physical console. No new task, remote
mutation endpoint or persisted duplicate strategy setting is introduced.
The headless path is the same as on display-equipped boards.

## 10AK — Validation and closure gates

Retain all 261 native cases and existing budgets, including both processors'
A/B, network recovery, legacy SD and paired SD combinations. Fast CI
selects the OTA cases plus baseline representatives. Host fault tests
exercise signed baseline protection, two-slot rotation, insufficient
card space, corrupt/missing backup, interrupted write and restore,
failed checkpoint/marker commit, explicit retry and restore, native
acceptance/rejection marker handling, legacy recovery and all three
unified command variants. Native size limits remain unchanged: 512 KiB
legacy/SD factory image, S3 96 KiB and P4 128 KiB linked DIRAM; network
recovery has its separate 1.25 MiB/160 KiB budgets. Actual runtime heap,
physical removal and power interruption at flash/NVS/media boundaries
and bootloader fallback are device qualification gates, not implied by
host tests or compile-only CI. Full CI is a separate consolidated gate.
