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

## Verification

```sh
python -m unittest discover -s tests -v
python tools/build.py --board generic-esp32s3 --mode generic-configurable --feature storage
python tools/build.py --board generic-esp32p4 --mode generic-configurable --feature storage
```

Two new native cases select only storage; the existing 19 native configurations
remain untouched. Composition verification checks selected and excluded ELF
symbols, and rejects all native filesystem/SD/wear-levelling components in this
phase. Storage-only ceilings described above retain the original Stage 0 reference;
all non-storage ceilings are unchanged. Host tests exercise schema and selection on both
targets, fake providers, callback re-entry, read-only selection, duplicate
mounts, clean rollback, lost cleanup, independent volumes, reverse shutdown,
safe boot and lifecycle dependency retention. New filesystem fake-provider tests
cover path/mode denial, file/directory operations, capacity and stale tokens,
partial I/O, invalid provider outputs, clean and uncertain cleanup, and safe
shutdown with handles. Physical testing is pending;
fake providers must never be flashed as real hardware.
