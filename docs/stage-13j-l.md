# Phase 13J–13L — Runtime capacity, allocation and ownership

## Startup

The required resource manager runs after board validation and before optional managers. [The IDF adapter](../components/eg_memory/eg_capacity_idf.c) reads physical flash size, initialized PSRAM size and the byte-addressable heap snapshot. [The validator](../components/eg_memory/eg_capacity.c) separates these measurements from the profile and SDK settings. The capability manager marks PSRAM ready only after successful validation.

| Observed condition | Behavior |
|---|---|
| Flash probe fails, capacity is smaller than configured or exact v3 size differs | Fail the required manager and enter safe boot. A generic template can use a smaller configured flash extent. |
| Internal heap is missing, inconsistent or has no space after the reserve | Fail the required manager. |
| PSRAM is installed but disabled | Skip the PSRAM size query and expose zero usable PSRAM. A registered external heap would conflict with this selection. |
| Enabled size differs from the installed declaration, detected size differs, or an initialized provider lacks a valid heap | Reject the inconsistent capacity. |
| Optional PSRAM is absent and there is no external heap | Keep internal services available. Record the absence and leave PSRAM readiness clear. |
| A required memory floor cannot fit | Refuse startup of the configured memory service. |

The boot report prints detected byte counts, installed and enabled PSRAM in MiB, usable byte bases and the fault mask. Installed `-1` means unknown. Bits 1, 2, 4, 8 and 16 identify flash, internal heap, PSRAM inconsistency, missing PSRAM and insufficient reserve respectively. A failure before application startup cannot be recovered by this manager.

ESP-IDF normally stops startup on missing PSRAM. A PSRAM budget with no mandatory external rule and no selected module requiring PSRAM opts into `CONFIG_SPIRAM_IGNORE_NOTFOUND` through generated SDK defaults. This choice participates in composition identity. The SDK may adjust Wi-Fi defaults for such builds. Existing unbudgeted builds retain their SDK behavior. Display providers that require external memory retain hard requirements. No fallback silently redirects PSRAM or DMA requests to another heap.

## Firmware configuration

Each RAM pool may include an optional `reserve_bytes` alongside its categories. It defaults to zero and protects remaining free bytes from managed requests. For example, these settings reserve 16 KiB in internal RAM and define a direct category with an optional workspace.

```json
{
  "resources": {
    "internal": {
      "reserve_bytes": 16384,
      "diagnostics": {"min_bytes": 0, "preferred_percent": 10, "max_bytes": 32768}
    }
  }
}
```

The stable base is the free byte-addressable heap at resource startup minus the configured reserve. Existing boot costs are already reflected in free memory. Live headroom uses fresh free bytes minus the same reserve, with logical commitments checked against the stable base. SDK and unconverted service allocations can change this headroom independently. Reserves govern the managed allocator only.

## Owner protocol

[The arena interface](../components/eg_memory/include/eg_memory_arena.h) extends [13G–13I admission](stage-13g-i.md). The service binds a single table per configured physical heap. Row storage is static and sized from the selected firmware settings. Inactive members allocate no backing. The caller runs on the owner task and keeps the arena, rows and blocks at stable addresses.

1. Select the appropriate arena and configured row. Set owner, nonzero operation generation, technical requirement and desired bytes. Set alignment and DMA capability before acquisition. Alignment is a power of two at least the pointer size. Zero uses the natural pointer alignment. Keep requirements and capabilities fixed while live.
2. Call `eg_memory_apply` with the complete pool demand. The provider checks native free bytes and contiguous blocks. DMA narrows the same internal or PSRAM request with `MALLOC_CAP_DMA`. It has no separate capacity ledger. A smaller contiguous block can reduce an optional grant. A fixed-size request must set its technical floor.
3. Use only confirmed bytes and copy the grant token by value. A zero-minimum tool can receive no grant. When needs change, update demand. A redistribution that touches a live block returns busy until affected owners prove quiescence through `eg_memory_quiesce` with saved tokens.
4. Replacement uses staged aligned allocations and preserves the shared data prefix. Old and new blocks must coexist temporarily. Allocation failure, fragmentation or allocator overhead that consumes the reserve rolls back the staged batch. Keep the original pointer and token on failure. Renew consent for a retry. If temporary space is unavailable, an owner may explicitly discard releasable work before requesting a new grant.
5. On success refresh all changed pointers and tokens. Stop readers and DMA before calling `eg_memory_release`. If completion is uncertain, pass false. The allocation remains charged and admission is frozen until the owner verifies completion with the same token. Stale completions cannot free replacements.
6. Cancel and release each acquired resource on failed startup or teardown. The existing lifecycle stops dependents first. An unresolved owner retains its dependencies. The memory service refuses shutdown with live commitments, clears canceled requests after successful shutdown and retains the issue sequence across restarts.

The two opt-in budget demos use the `serial-console` member to keep a bounded ring of heap snapshots on the main task. The `memory` command reports recent internal free and largest-block lows. The ring holds memory counters only. Console shutdown releases the grant. Missing workspace leaves ordinary console diagnostics available. Only an explicitly configured internal console member permits an internal alternative. No existing storage, display or network buffer has been migrated in this stage.

## Verification scope

[Host scenarios](../tests/memory_lifecycle_test.c) use simulated heaps and real admission, lifecycle and grant code. They exercise absent and inconsistent providers, oversubscription, protected reserves, fragmentation, DMA overlap, allocation failure during a batch, growth, cooperative shrink, stale tokens, canceled starts, uncertain cleanup and shutdown. Native builds verify compilation and linkage. The ESP-IDF v5.5.2 S3 and P4 demo images linked capacity probing, budget arbitration, allocation and release. The S3 reference PSRAM and P4 rev3 bring-up configurations compiled without managed allocator symbols and each added 16 bytes of static RAM compared with 13I.

| Offline build | Binary bytes | DIRAM bytes |
|---|---:|---:|
| S3 reference PSRAM | 176,016 | 52,019 |
| Guition rev3 bring-up | 190,544 | 71,214 |

A separate temporary host harness ran the same 10,000 pressure cycles on each generated demo configuration. Each run admitted 2,260 batches and declined 7,740 under injected constraints. All failed batches preserved live pointers and charges. Each run finished with zero bytes outstanding. A second temporary harness exercised simultaneous internal and PSRAM tables, partial startup rollback and foreign tokens over 32 rounds per target.

Physical memory detection, timing, DMA transfers, heap behavior and boot stability remain unverified.
