# Stage 2 — Storage, filesystem and persistence services

## Approved roadmap

| Checkpoints | Scope |
| --- | --- |
| 2A–2C | Storage types, bounded manager and provider lifecycle contract |
| 2D–2F | Filesystem and file/directory API, bounded handles and path policy |
| 2G–2I | Optional internal flash partition and native wear-levelled FATFS |
| 2J–2L | Native SDSPI provider and exclusive initial SPI host ownership |
| 2M–2O | Verified SDMMC bindings and native SDMMC provider |
| 2P–2R | Multiple volume and handle ownership, availability events and safe shutdown |
| 2S–2U | Persistence helpers, optional serial diagnostics and reliability tests |
| 2V–2X | Consolidated validation, memory/size gates and physical qualification procedure |

No storage is mandatory; no filesystem UI, USB mass storage, network sharing,
Vault, OTA, background indexing or automatic formatting is in scope. Existing
Stage 0 NVS stays unchanged. Additional board routing and application partition
layouts require explicit selection and validation in their respective phases.

## 2A–2C: implemented

- **2A:** Stable numeric volume IDs (255 reserved), explicit flash/SDSPI/SDMMC
  type, declared read/write/removable capabilities, volume states, native
  operation errors and separate cleanup error. Provider declaration does not
  discover physical media or assert a storage backend is implemented.
- **2B:** Optional `storage` feature (`eg_storage` component), with static
  caller-owned metadata for at most two volumes. Immutable provider descriptors
  validated before publishing the registry. Main registers one optional boot
  manager depending on capabilities; safe boot skips it. Its initial provider
  list is empty. No callback, allocation, mount, format or hardware access on init.
- **2C:** Synchronous explicit mount/unmount and reverse-mount-order shutdown.
  A provider must implement both callbacks, enforce the requested mode and
  confirm all resources released on cleanup. Failure during mount attempts
  local unwind; a clean failure permits explicit retry. A failed unwind or
  unmount quarantines that volume and saves the cleanup error without retrying.
  Independent volumes remain usable; a shutdown tries independent mounts and
  returns retained errors to the existing lifecycle so dependencies are not
  destroyed underneath uncertain resources.

### Lifecycle rules

All operations run in a single owner task, never ISR or concurrent access.
Callbacks may observe status, but mutation/re-entry is rejected across the
registry (including shutdown). A registry must be initially zeroed and is
one-shot, including after shutdown; no dynamic provider registration or
discovery. Provider descriptors and context must outlive it. The provider is
responsible for board/resource validation and native ownership; it may not
bypass Stage 1 reservations, storage policy or dependency retention. Only
independent providers may be used together at this stage; shared backend
ownership, file handles and busy unmount policy are later work.

Read-only mount intent is passed explicitly to the provider, which must enforce
it or fail. Write requests on declared read-only volumes are rejected before
callbacks. The common manager does not perform file access or enforce paths yet.
Unavailable or undeclared volumes have no status entry. Unmounted volumes do
not mount until requested; mounted duplicate requests are rejected, clean
unmount is idempotent, failed cleanup is never retried implicitly. The software
storage capability (bit 15) is compiled when selected; the ready bit is managed
by the storage owner and reflects at least one successful active mount, not
service init, a board declaration or hardware detection. Quarantined volumes
are not ready. No change to the 16-byte capability registry.

At 2A–2C the two-volume 32-bit registry was 40 bytes. The 2D–2F extension
below caps the combined volume and file/directory registry at 92 bytes;
provider descriptors/contexts and native storage allocations are separate. No dedicated tasks, polling, event queue, cache, wrapper heap,
filesystem library, SD library or new NVS/partition layout in 2A–2C. Stage 2A–2C did not provide file handles. Configurable capacity remains a later
design point. Neither phase provides a functional native filesystem.

## 2D–2F: implemented

- **2D:** The same optional `eg_storage` component exposes `eg_fs.h`: explicit
  file open/close, read/write and 64-bit seek. Calls are synchronous and
  bounded to 4096 bytes per transfer using caller buffers, with explicit
  actual byte counts (including partial success on error). Zero-length
  transfers validate the handle and mode but do not call the provider.
- **2E:** Single-entry directory iteration with explicit EOF, caller-owned
  256-byte name storage, file/directory kind and 64-bit size; stat, mkdir,
  nonrecursive remove and same-volume rename. No directory listing arrays,
  hidden caches, timestamps invented by the wrapper, or automatic overwrite.
- **2F:** Four shared file/directory slots in the storage registry, including
  uncertain native handles. Nonzero 32-bit tokens are never reused during
  one initialized manager lifetime; token exhaustion fails closed. Validate
  handle kind, open mode and mounted/write policy before callbacks. No
  per-client identity or dynamic capacity policy yet (2P–2Q).

The manager passes canonical volume-relative paths unchanged. Maximum 255
bytes, with slash separators only; empty root is permitted only for stat and
directory open. Absolute paths, drive prefixes, traversal, dot/space suffix
aliases, empty segments, alternate separators, control characters and FAT-style
invalid ASCII characters are denied. Lead/trailing spaces in components are
also refused. Non-ASCII bytes are passed through for provider encoding
validation. Provider must confine paths to its volume and reject escaping
aliases, including symlink-like semantics if ever supported. This wrapper
does not claim to normalize Unicode, enforce a native filesystem's complete
naming constraints or resolve paths on real media.

A verified provider declares its optional immutable filesystem operation table
alongside the existing mount operations. Mount-only providers still work.
Filesystem providers must supply file read/open/close/seek, directory
open/next/close and stat; writable providers additionally supply write,
mkdir, remove and rename. Open mode flags must include read and/or write;
create, truncate, append and exclusive require write, exclusive requires
create, and truncate + append is rejected. Providers enforce flagged
semantics (including open conflicts and rename without silent overwrite)
or fail. The wrapper denies rename/remove while any handle is live on the
volume, avoiding tracking filenames or unsafe mutation under active handles.

Native open failure with a published object triggers a close attempt. A clean
error without an object requires the provider to confirm no resources acquired.
A reported success without an object or any failed close quarantines just that
volume, retaining uncertain slots and native resources; no further access or
unmount is allowed. Explicit unmount refuses while handles remain. Shutdown
closes handles newest-first within each volume before reverse-order unmount;
failed close skips native unmount and other access to that volume and retains
its error for core dependency retention. Independent volumes still shut down.
Multiple providers must own independent native resources for now. Media removal,
filesystem corruption recovery and provider-specific runtime allocation remain
later stages, not inferred from host tests.

No new worker, mutex, task, allocation, native filesystem, mount at boot,
partition change or PSRAM requirement. Combined storage registry capped at
92 bytes on S3/P4 (52 additional bytes vs 2A–2C); native objects, provider
descriptors and caller-provided directory entry/buffers are separate.
The existing 21 native builds and partition layout checks remain; storage-only
initial image/bin ceilings increase from +4 KiB to +8 KiB over the original
minimal reference for the new API, retaining the +512 byte DIRAM ceiling and
all other budgets. No actual filesystem provider is included.

## 2G–2I: internal flash provider

- **2G:** Selecting driver `storage-flash` automatically selects `storage`.
  Both modes, targets and all current 4/8/16 MiB flash variants support this
  opt-in driver. Its partition table adds only `eg_data` (data/FAT,
  0x113000–0x212fff, 1 MiB). Factory, PHY, default NVS and isolated
  `eg_config` retain identical locations and sizes. No filesystem image is
  written on ordinary firmware flash. Builds without this driver retain the
  original partition table. Erase-all, partition changes and flashing other
  firmware may destroy existing data; back up first.
- **2H:** The immutable internal provider (volume ID 1) registers with the
  common storage manager only if selected. Explicit mount uses native
  ESP-IDF FatFs and wear levelling through a dedicated logical drive, without
  VFS path registration. The shared filesystem API implements read/write,
  create/exclusive/truncate/append, bounded seek (no implicit growth), streamed
  directory iteration, stat, mkdir, nonrecursive remove and rename.
  The backend uses 512-byte sectors, safe wear-levelling mode, one shared
  filesystem cache, native file/directory objects allocated only on open,
  transient long-filename workspace, UTF-8 API and four native file locks.
  No PSRAM requirement, background task or new common handle slots.
- **2I:** Mount is explicit and never formats a blank or damaged volume.
  `eg_storage_format(storage, EG_STORAGE_FLASH_VOLUME, true)` is destructive
  and only allowed while unmounted, with confirmation; success leaves the
  volume unmounted. Every mount/format attempt unwinds partial ownership,
  preserving the original error and separately recording cleanup failures.
  Failed cleanup quarantines the volume until reset. Read-only mount prevents
  application-level file mutations; native wear-levelling initialization may
  still modify its own metadata. FAT is not transactional, so power-loss
  recovery and endurance are not guaranteed by safe sector mode.

All calls must use the storage manager, not the native descriptor directly.
Close files to flush their native data before unmount. No boot mount,
automatic format, serial format command, partition resizing, encryption or
data migration. The 1 MiB reservation includes filesystem and wear-levelling
metadata, so usable file capacity is smaller. Runtime heap for mounted native
FatFs, wear levelling, open objects and transient path/format work is additional
to the static 92-byte common registry; physical high-water measurement is
pending. ESP-IDF v5.5.2 FATFS declares SD component dependencies even for
flash-only builds; CI checks the linked ELF excludes native SD mount/host
entry points, rather than claiming those SDK components were never compiled.

```sh
python tools/build.py --board generic-esp32s3 --mode generic-configurable --driver storage-flash
python tools/build.py --board generic-esp32p4 --mode generic-configurable --driver storage-flash
```

CI adds two flash-only cases on the smallest no-PSRAM variants, checks the
actual partition binary, native symbols, SDK settings, flash write map and
size budgets. Initial flash-only ceilings are +112 KiB image/bin and +8 KiB
DIRAM relative to the original minimal reference; existing cases keep their
limits. Host adapter tests simulate blank/missing filesystem, failed registration,
format failure, confirmed format, read/write persistence across unmount/remount,
append, seek bounds, read-only access and quarantine. They do not establish
real hardware persistence or power-loss resilience; those remain to qualify
on S3/P4.

## 2J–2L: native SDSPI storage

- **2J:** New optional driver `storage-sdspi` selects the common storage
  feature, but does not select the generic non-DMA SPI transport. It compiles
  for both S3/P4 and both build modes, including unverified generic profiles
  where no SD volume is registered. Verified v2 profiles may declare one
  SPI device with driver `storage-sdspi`, full SCLK/MOSI/MISO, active-low CS,
  SPI mode 0 and a board-declared 400 kHz–20 MHz clock ceiling. The interface
  must be exclusive to the SD device. Existing profiles are not modified or
  assumed to have a wired SDSPI slot. External SD wiring, 3.3 V signalling
  and required pullups must be confirmed before making a real board profile.
- **2K:** At explicit mount, volume ID 2 acquires five new registry keys
  atomically: SPI controller, SCLK, MOSI, MISO, CS. Even the same manager
  cannot reuse another driver's live claim. Native SDK SDSPI uses an
  exclusive DMA SPI bus (1024-byte transfer ceiling; SD blocks 512 bytes),
  native card metadata allocated on demand and conservative SPI clock
  divisors. No application block buffer, shared SPI transaction queue,
  dedicated task, CD/WP/SDIO interrupt or global SDSPI deinit. Board clock
  ceiling and native card type/sector size are checked. The shared FatFs
  adapter replaces duplicate internal-flash operations, with a single
  per-mounted-volume cache and four combined native file/directory slots.
- **2L:** Direct diskio callbacks bound to the one SD provider enforce
  sector bounds and read-only writes at the disk boundary, latch failed
  native I/O until explicit remount, and never issue format/TRIM.
  Failed card probe, blank/unsupported filesystem, or mount error unwinds
  ownership. Native detach, SPI free and CS reset must succeed before
  releasing claims; uncertain teardown quarantines the volume. Ordinary
  firmware flashing does not write SD data or change the flash partition
  table unless internal flash is independently selected.

The SDSPI provider registers metadata at boot only when the board explicitly
declares the binding, and does not mount automatically. No SD formatting,
hot removal/reinsertion detection, power switching, SDIO, MMC, exFAT or
automatic retry. Use a preformatted supported FAT volume. Unmount and close
all handles before physically removing the card; a transport failure is not
a reliable card-change detector. The common storage capability reflects the
manager's mounted lifecycle, not instantaneous card presence. Card detection,
cross-volume policies and physical mount/throughput/heap/power-loss testing
remain for later checkpoints. Native SDK DMA/bounce buffers are allocated
only when needed; runtime usage is separate from static linked DIRAM.

```sh
python tools/build.py --board generic-esp32s3 --mode generic-configurable --driver storage-sdspi
python tools/build.py --board generic-esp32p4 --mode generic-configurable --driver storage-sdspi
```

To create a real board profile, declare a verified SPI interface and the
single corresponding `kind: "spi", driver: "storage-sdspi"` device with
the reviewed CS, mode and clock. Do not repurpose an existing generic SPI
binding implicitly. Select the module at build time; it does not require
the generic SPI driver. When both native storage drivers are selected,
the common adapter is linked once and the internal partition is still
selected solely by the flash driver.

CI adds SDSPI-only and combined flash/SDSPI native cases on the no-PSRAM
S3/P4 profiles, checks native symbols including absence of native SDMMC and
VFS mounts, verifies shared FAT configuration and partitions, and preserves
all previous size ceilings. Initial new image/bin ceilings are +192 KiB
for SDSPI-only and +224 KiB for combined over original minimal references,
with +12 KiB DIRAM ceiling; actual measurements will guide later tightening.
Host tests exercise declared binding restrictions, same- and different-owner
SPI conflicts, failed initialization/probe/mount, sector bounds, read-only
disk access, simulated remount persistence, latched I/O error and failed
bus cleanup. These are not physical SD validation.

## 2M–2O: native SDMMC storage

- **2M:** Optional driver `storage-sdmmc` selects the common storage feature.
  A verified v2 board may declare one native SDMMC interface and a matching
  device with `kind: "sdmmc"`, `driver: "storage-sdmmc"`, explicit
  `width` (1 or 4), `io_voltage_mv: 3300` and 400 kHz–20 MHz rate.
  Declare CLK, CMD and D0, plus D1–D3 for four-bit mode. Both S3 slots use
  GPIO-matrix routing; P4 slot 1 uses the GPIO matrix and slot 0 requires
  CLK43, CMD44, D0=39, D1=40, D2=41, D3=42 (only the used pins for one-bit).
  The board must provide verified 3.3 V signaling/power and external pullups.
  Existing physical and generic board profiles are unchanged.
- **2N:** Volume ID 3 registers only with an explicit board binding. Mount
  claims the selected native controller slot and three or six GPIOs, rejects
  another active slot or foreign initialized host, initializes the native
  host and probes an SD memory card at the declared width and clock ceiling.
  No application DMA buffer, extra worker or automatic mount. Cleanup
  deinitializes only the owned slot, verifies host shutdown and resets used
  pins before releasing claims. An uncertain partial host initialization or
  failed teardown quarantines the volume until reset.
- **2O:** SDSPI and SDMMC now share a single bounded removable-media diskio
  adapter, with separate per-mounted-volume card contexts, sector bounds,
  read-only enforcement and a latched I/O error. They use the existing common
  FatFs operations and handle limits. The two-volume registry is unchanged:
  select one or any two of flash, SDSPI and SDMMC; three are rejected at build
  selection. No SD formatting, automatic retries, CD/WP, hot-plug handling,
  eMMC/SDIO, DDR, UHS, 1.8 V switching or rail management.

```sh
python tools/build.py --board generic-esp32s3 --mode generic-configurable --driver storage-sdmmc
python tools/build.py --board generic-esp32p4 --mode generic-configurable --driver storage-sdmmc
```

CI adds six builds: native SDMMC only, internal flash + SDMMC, and both SD
transports on each target. It verifies composition, partitions and size
budgets; new initial image/bin ceilings are +192 KiB, +224 KiB and +260 KiB
respectively, with +16 KiB, +16 KiB and +20 KiB DIRAM ceilings relative to the
original minimal builds. All existing ceilings are preserved. Mock tests
exercise slot/pin validation, explicit mount, ownership conflicts, cleanup,
read-only access and latched I/O failure. Physical card compatibility,
throughput, mounted heap and power-loss behavior still require hardware tests.

## 2P–2R: coordinated volumes, handle ownership and events

- **2P:** Keep two configured volumes and four shared file/directory slots.
  `eg_storage_volume_info(storage, index, &info)` enumerates immutable
  metadata and a current snapshot of status and allocated handles, including
  uncertain retained handles. No native provider pointers escape. A duplicate
  non-null provider context is rejected even if its volume ID is different;
  independent providers must still own independent native resources.
- **2Q:** File/directory open and every token operation now take a mandatory
  `uint8_t owner` immediately after the storage pointer. IDs 0–254 are
  trusted caller labels; 255 is reserved. The opening ID must match for read,
  write, seek, directory next and close. Path-only operations and volume
  lifecycle remain manager-controlled, without new ACLs. Owner identity
  occupies formerly unused padding in each 32-bit handle slot. There are no
  per-owner reservations or quotas; the global limit remains four.
  `eg_fs_close_owner(storage, owner)` closes only that owner's objects,
  newest-first across mounted volumes, continuing healthy volumes after a
  close failure. Quarantined objects stay retained and report the cleanup
  error; other owners' handles on that quarantined volume are inaccessible.
  Global shutdown retains reverse mount order and reverse open order per
  volume regardless of owner, and does not unmount uncertain objects.
- **2R:** Storage init now accepts an optional existing event bus pointer
  (NULL disables notifications). The main runtime supplies its core bus.
  `EG_EVENT_STORAGE_VOLUME` uses the existing 8-byte event: source is the
  volume ID (not manager ID), detail is the terminal volume state, and value
  is the operation error (cleanup error when quarantined). Accepted mount,
  unmount and format attempts emit one event after state and capability
  commit, including clean failures. Filesystem quarantine emits one event;
  rejected requests, idempotent unmount, initialization and repeated shutdown
  do not emit duplicates. Events are queued, not dispatched by storage.
  A full bus drops newest according to existing policy and cannot block or
  roll back storage operations. Events are best-effort historical notifications;
  query status/enumeration for authoritative current state and both errors.
  Event callbacks may inspect snapshots but cannot perform storage operations
  or shutdown during dispatch. No physical card insertion/removal detection.

This intentionally updates the pre-release filesystem API rather than
providing anonymous compatibility wrappers that bypass ownership. All existing
consumers/tests have been migrated; e.g.:

```c
eg_fs_handle_t h;
if (eg_fs_open(storage, client_id, volume_id, "data", EG_FS_OPEN_READ, &h) == ESP_OK) {
    /* Read/seek using the same client_id, then close. */
    eg_fs_close(storage, client_id, h);
}
```

Static registry ceiling is now 96 bytes on S3/P4 (+4 bytes for the optional
event bus pointer); the four handle slots do not grow. The event queue,
subscriber table, capability registry and volume/handle capacities are
unchanged. There is no extra worker, allocation, queue, polling, reservation,
copy buffer, partition or automatic mount. Owner IDs are not authenticated
caller identities; all operations remain single-owner-task synchronous.
Mock tests exercise enumeration, mixed-owner access denial, owner cleanup,
isolated teardown/quarantine, event ordering and saturation, callback
re-entry and unchanged native adapter behavior. Existing 34-job matrix and
all size ceilings remain in place. Physical SD presence and mounted heap
still require hardware qualification.

## 2S–2U: bounded persistence and storage diagnostics

- **2S:** `eg_persist_save` and `eg_persist_load` in the optional storage
  component operate on explicitly mounted volumes using one owner-bound
  file handle. Payloads are caller-serialized (not raw C structure padding),
  1–4096 bytes. The portable record uses a 16-byte wire header: ASCII EGP1,
  nonzero little-endian uint32 application schema, little-endian uint32
  payload byte count, and standard reflected IEEE CRC-32 of the first 12
  header bytes plus payload. Load requires exact schema, length, CRC and EOF;
  failed load clears the caller output after argument validation. Short I/O
  loops consume progress; zero progress or native error terminates. Always
  attempt close and report the original operation error before cleanup error;
  the manager preserves uncertain cleanup and quarantines the volume.
  There is no new buffer proportional to payload, heap allocation, CRC table
  or filesystem dependency. One 16-byte wire header and small local scalars
  are used on the caller's existing stack.
- Save defaults to exclusive creation when `replace=false`. An explicit
  `replace=true` creates/truncates the destination; this is destructive and
  **not crash atomic**. A failed write can leave a partial or invalid file;
  no automatic delete, retry, rename, repair or migration takes place.
  Keep an independently managed backup or recovery policy for valuable
  records. CRC detects accidental damage, not authentication, encryption or
  protection against deliberate modification. Successful close requests the
  provider's native flush, not a physical power-loss guarantee. Existing NVS
  core settings remain completely separate.
- **2T:** When both `serial-console` and `storage` are selected, the exact
  command `storage` prints the storage manager's declared volume IDs,
  kind/state, capabilities, writable flag, active/retained handles, last
  operation/cleanup errors and shared event-drop count. It distinguishes
  an uninitialized service (e.g. safe boot) from an empty registry.
  It does not mount, format, scan, probe capacity, open files, disclose
  contents or perform I/O to the media. Console-only builds omit the command.
  No additional task, event queue, parser buffer or static registry fields.
- **2U:** Mock tests validate the stable wire bytes, corrupt magic/schema/
  length/CRC, truncated and trailing bytes, partial I/O, zero progress,
  exclusive create, explicit replacement, read-only media, maximum payload,
  failure output clearing and close-failure quarantine with independent
  volumes. Both console parser configurations are tested. CI adds two
  storage+console builds, verifying storage and console symbols without
  linking any native filesystem or SD provider. The new cases start with
  +40 KiB firmware and +8 KiB DIRAM ceilings relative to the original
  minimal references; existing budgets and build configurations are unchanged.

```sh
python tools/build.py --board generic-esp32s3 --mode generic-configurable --feature storage,serial-console
python tools/build.py --board generic-esp32p4 --mode generic-configurable --feature storage,serial-console
```

The helper is shared by internal flash, SDSPI and SDMMC through their existing
filesystem contract. Host tests do not establish physical persistence or
power-loss behavior. Mounted heap and physical media qualification are tracked by the final Stage 2 qualification procedure.

## 2V–2X: consolidated validation and software closure

- **2V:** Hardened the shared FatFs adapter so disk, structural and
  not-ready errors also latch on internal flash; subsequent native access
  fails closed until confirmed detach/remount. Close remains callable to
  attempt flush and release; an uncertain close continues to quarantine the
  volume. SD ownership loss latches rather than resuming on a recycled
  claim. Check diskio availability again before registration to avoid
  replacing another drive. SDSPI verifies distinct signal/CS pins and
  confirms all bus pin resets after successful native bus teardown.
  Compound persistence operations retain the first operation error and
  separate cleanup error on quarantine.
- **2W:** Fix native FatFs configuration to two logical drives, four file
  locks, 512-byte sectors, one per-mounted-volume filesystem cache and
  no exFAT. New host tests exercise two removable media contexts on one
  shared diskio adapter: read/write isolation, read-only enforcement,
  foreign registration, mount failure, sector bounds, fault latching,
  drive reuse and failed detach. Regression tests cover SDSPI GPIO reset
  failure, flash I/O latching and combined persistence errors. CI verifies
  the actual partition table length, MD5 checksum and erased padding,
  rejecting hidden or malformed entries. Existing artifact SHA-256 checks
  and exact flash map remain. The 16 storage composition ceilings are
  tightened against the measured 2S–2U run 52140821051 (commit 64d9462):
  no more than +2 KiB storage-only or +4 KiB concrete/console image/bin
  headroom and +512 B DIRAM, clipped to the previous ceilings. No unrelated
  size budgets increased. All 35 native build cases remain.
- **2X:** Software closure covers both S3 and P4, with the same source tree,
  two declared volumes, four owner-bound file/directory handles, the existing
  8-entry event bus and unchanged 96-byte static storage registry ceiling.
  No new workers, cache, automatic mounting, formatting or runtime policy.
  [Stage 2 validation and hardware qualification](stage-2-validation.md)
  records physical test procedures and remaining limitations; a green CI
  run is not hardware qualification. Verified physical SD wiring remains
  required; existing hardware profiles are not silently reassigned.

## Verification

```sh
python -m unittest discover -s tests -v
python tools/build.py --board generic-esp32s3 --mode generic-configurable --feature storage
python tools/build.py --board generic-esp32p4 --mode generic-configurable --feature storage
```

The full CI matrix contains 35 native build configurations and one host test job. Sixteen native cases cover storage-only, all three individual providers, all three pairs, and storage+console across S3/P4. The existing 19 non-storage configurations remain untouched. Composition verification
checks selected and excluded ELF symbols and rejects all native filesystem/SD/
wear-levelling components when no native filesystem driver is selected. Storage-only ceilings described above retain the original Stage 0 reference;
all non-storage ceilings are unchanged. Host tests exercise schema and selection on both
targets, fake providers, callback re-entry, read-only selection, duplicate
mounts, clean rollback, lost cleanup, independent volumes, reverse shutdown,
safe boot and lifecycle dependency retention. New filesystem fake-provider tests
cover path/mode denial, file/directory operations, capacity and stale tokens,
partial I/O, invalid provider outputs, clean and uncertain cleanup, and safe
shutdown with handles. Physical testing is pending;
fake providers must never be flashed as real hardware.
