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

At the default two-volume limit the 32-bit registry is compile-time capped at
40 bytes; provider descriptors/contexts and native storage allocations are
separate. No dedicated tasks, polling, event queue, cache, wrapper heap,
filesystem library, SD library or new NVS/partition layout in 2A–2C. File
handles and configurable capacity are later design points. Stage 2A–2C does
not provide a functional filesystem.

## Verification

```sh
python -m unittest discover -s tests -v
python tools/build.py --board generic-esp32s3 --mode generic-configurable --feature storage
python tools/build.py --board generic-esp32p4 --mode generic-configurable --feature storage
```

Two new native cases select only storage; the existing 19 native configurations
remain untouched. Composition verification checks selected and excluded ELF
symbols, and rejects all native filesystem/SD/wear-levelling components in this
phase. New storage-only initial ceilings are the existing measured Stage 0
minimal references plus 4 KiB binary/image and 512 bytes linked DIRAM; no
existing ceilings change. Host tests exercise schema and selection on both
targets, fake providers, callback re-entry, read-only selection, duplicate
mounts, clean rollback, lost cleanup, independent volumes, reverse shutdown,
safe boot and lifecycle dependency retention. Physical testing is pending;
fake providers must never be flashed as real hardware.
