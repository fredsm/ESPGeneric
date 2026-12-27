# Stage 2 — Validation and physical qualification

## Software closure (2A–2X)

ESPGeneric supports ESP32-S3 and ESP32-P4 using the pinned native ESP-IDF
v5.5.2 SDK. Storage is entirely opt-in. No storage is mounted at boot, no
generic board is assumed to have an SD slot, and safe boot skips the storage
manager. The existing application, NVS/PHY and settings flash offsets
remain unchanged. Only selecting internal flash adds the 1 MiB eg_data
partition; normal firmware flashing does not write that partition.

The service has two configured volumes (choose any two providers), four
shared owner-bound file/directory handles and a 96-byte 32-bit registry
ceiling. Calls are synchronous on the runtime's single owner task. There
are no separate storage tasks, queues or persistent application data buffers.
Actual native heap, stack, wear-levelling and DMA allocations must be
measured on hardware, not inferred from linked DIRAM.

## Automated validation

The firmware CI matrix comprises 35 native configurations plus the host
validation job. All 19 non-storage cases are preserved. Each target builds
the following eight storage compositions on F4R0:

| Case | Selection |
| --- | --- |
| storage | manager alone |
| storage-flash | internal flash |
| storage-sdspi | SDSPI |
| storage-sdmmc | SDMMC |
| storage-combined | flash + SDSPI |
| storage-flash-sdmmc | flash + SDMMC |
| storage-dual-sd | SDSPI + SDMMC |
| storage-console | manager + serial console, no native provider |

Host tests exercise lifecycle and cleanup, multiple volume ownership, stale
handles, paths, invalid provider responses, short and failed I/O, formatted/
blank simulated media, read-only policy, no automatic format, clock/binding
validation, resource conflicts, separate diskio drive contexts, fault
latching, persistence schema/CRC/length, event saturation, and safe shutdown.
Mocks test the adapter contract, not a real filesystem, hardware timing,
flash endurance or power-loss recovery.

CI checks the actual ESP-IDF component set, selected and excluded ELF
symbols, FatFs settings, exact flash map, partition layout and required MD5
record/padding, artifact hashes, image/bin size and linked DIRAM. MD5 is the
native partition integrity record, not a cryptographic authentication
mechanism. The Stage 0 budget catalog preserves its original reference and
includes the measured 2S–2U storage reference (commit 64d9462, run
52140821051). Stage 2 storage gates allow at most +2 KiB image/bin for
storage-only, +4 KiB for other storage cases and +512 B DIRAM over those
measurements, clipped to old ceilings. All non-storage ceilings are intact.

## Hardware qualification checklist — pending

Use confirmed board schematics and sacrificial media. Back up valuable files,
core settings and flash data before experiments. Do not erase flash or
format a card containing important data. No SD formatting is supported.
Do not assume that a successfully compiled generic board has compatible
physical flash, PSRAM, SD pins or power rails.

1. **Board identity and electrical validation.** Record exact board revision,
   target and flash/PSRAM variant, SDK version, firmware commit, selected
   modules, supply/IO voltage, SD card identity/type/capacity, and verified
   controller/pins/clock. Stage 2 SD supports fixed 3.3 V signaling; check
   pullups and external supply. For P4 native SDMMC slot 0 the reviewed IOMUX
   pins are CLK43 CMD44 D0=39 D1=40 D2=41 D3=42; only used signals for
   1-bit. Slot 1 supports matrix routing; both S3 slots support matrix
   routing. Existing reference profiles do not automatically declare SD.
2. **Build and boot.** Select the verified board and target; separately test
   no-PSRAM and the applicable PSRAM variant. Verify artifact identity,
   partition map, safe boot and baseline heap. Storage should show unmounted
   declared providers (or no declared volumes), with no SD claims or mount.
   The optional read-only serial command `storage` displays status, not a
   mount/format test harness. Use an explicitly selected test application
   calling the public manager APIs on its owner task; do not ship test
   activation in production firmware.
3. **Individual providers.** Test flash, SDSPI and SDMMC on each supported
   processor with an appropriate board/binding. Test SDMMC widths 1 and 4
   where hardware permits, and the applicable native slots. For flash only,
   confirm formatting explicitly on the sacrificial dedicated data partition
   after verifying partitions, then mount. For SD, start with a separately
   preformatted FAT volume. Exercise a missing card, unsupported filesystem
   and blank media; no automatic destructive action is permitted. Check
   logical volume state, cleanup error and resource claims after failure.
4. **Read/write and persistence.** Verify owner and read-only denial; create
   a scratch file; exercise partial and maximum 4096-byte transfers, seek,
   directory listing/stat, rename without replacement, remove, four handles
   and refused fifth open. Close before unmount; remount/reboot and verify
   contents on both processor targets. Test EGP1 record schema, CRC, exact
   length, explicit replacement and a deliberately corrupted scratch
   record. Confirm the existing NVS settings are unchanged.
5. **Multi-volume isolation.** Where wiring supports it, test each allowed
   pair of providers with independent physical media. Exercise both volumes
   simultaneously, interleave I/O on the owner task, retire one owner,
   unmount one volume, and verify the other's contents and readiness.
   Inject a safe simulated provider fault or use a sacrificial card; check
   fault latch, independent volume operation and reverse-order shutdown.
   A quarantined provider must not be retried or release uncertain claims
   until reset. Unmount before normal physical removal.
6. **Memory and throughput.** Record internal free/min/largest heap and
   optional PSRAM snapshots before storage init, after mount, with four
   handles, during maximum transfers and persistence, after close and after
   unmount. Record the owner task's stack high water using an explicit test
   harness and actual read/write throughput. Repeat mount/unmount and
   create/read/close/unmount cycles (e.g. 100) with no monotonic resource,
   handle or heap loss after warm-up. Native allocations vary by chip/card/
   clock; there is no measured mounted-heap or latency limit yet. Do not
   raise firmware budgets to compensate for a runtime leak.
7. **Interrupted-operation tests (sacrificial media only).** After a clean
   baseline and backup, test controlled power interruption during writes,
   close/flush and format only on the dedicated flash test partition.
   Recover externally if necessary, never automatically format, and verify
   errors/CRC/quarantine behavior. Do not promise recovery or transactional
   replacement; FAT is not a journaled database.

Record PASS/FAIL/NOT TESTED for every applicable case, with commit, board,
provider, width/slot, heap and stack measurements, operation/cleanup error,
and observed media state. No physical results are claimed at Stage 2 closure.

## Known limits and dependency assumptions

- Logical ready indicates a mounted volume, not physical card presence or
  successful current I/O. A native disk/structural/ownership fault latches
  and normal accesses fail until confirmed detach/remount; close still
  attempts cleanup. Events report logical terminal states and can be
  dropped if the core queue is full. No polling/hotplug, media identity
  detection, CD/WP, eMMC, SDIO, UHS, 1.8 V switching or rail control.
- Native FatFs single cache, transient long-filename work area, WL safe
  sectors and DMA alignment/bounce allocations are separate from the
  manager's static registry. The SDK v5.5.2 diskio registration function
  allocates a small descriptor and asserts on allocation failure without
  returning an error. Application-visible allocation failures are handled
  where the SDK reports them, but this SDK-internal fatal OOM path cannot
  be converted to a clean rollback using its public API. Maintain heap
  margin and qualify low-memory operation on sacrificial media.
- Flash read-only mount blocks application mutation but native
  wear-levelling may initialize/recover metadata. SD read-only access also
  rejects writes at its diskio boundary. No guarantee of physical write
  protection, card authenticity, endurance, safe removal while mounted,
  encryption or power-loss durability.
- Persistence CRC-32 detects accidental corruption; explicit replacement
  is destructive/non-atomic. Caller manages backups and recovery; no
  automatic migration, retry, formatting or repair.
- Ownership IDs are cooperative trusted labels, not authentication or
  task identity; no parallel/ISR storage access is supported. The runtime
  assumes no foreign native registration or manipulation outside the
  resource manager. No VFS paths, USB mass storage, network sharing or
  filesystem UI are introduced here.
