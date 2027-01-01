# Phase 13 — Generic hardware definitions and adaptive resource management

**Plan finalized 2026-12-31.** The [13A resource audit](stage-13a.md) records the baseline at Phase 12 commit `f274088`. This plan covers ESP32-S3 and ESP32-P4. [Guition hardware qualification](stage-12.md) remains separate.

## Decisions

- **One physical variant per board file.** Identify the vendor, model, hardware revision, processor, installed memory, buses, pins, peripherals, supplies and conflicts. Record unknown or unverified details explicitly. Shared definitions may reduce duplication. Each resolved physical profile must describe one exact configuration. Keep generic development templates and synthetic test fixtures distinct.
- **One firmware configuration owns the settings.** Select the board, features, drivers, enabled hardware and resource parameters for categories and individual tools. No separate resource policy files or manual power presets. Disabling installed PSRAM for a diagnostic build leaves the board identity intact.
- **Runtime decisions.** Build tools validate inputs and embed compact settings for selected modules. The runtime manager calculates targets and grants from validated usable resources. Technical requirements belong to the implementation, such as a frame's dimensions, alignment or DMA capability. Firmware settings cannot override a physical constraint.
- **Adapt where useful.** Apply sizes or counts to divisible resources, scheduling and deadlines to time, and ownership and conflict checks to exclusive devices. Retain justified fixed sizes. Plan flash partition boundaries before deployment. Adapt storage consumption within those boundaries at runtime.
- **Keep minimal builds small.** Reuse existing memory, resource, lifecycle and power managers. Measure incremental overhead and exclude unused mechanisms. Live editing and persistent overrides are outside the initial scope.

## Runtime budget contract

Each adjustable category and tool has an absolute active minimum, a preferred percentage and an absolute maximum in the relevant units. A category maximum covers all its children and any direct category use. Each allocation is charged once against the physical pool and reflected in its ancestors.

```text
target = min(maximum, max(minimum, floor(base × preferred_percent / 100)))
```

Use checked arithmetic and valid allocation units. Reject invalid ranges and impossible alignment. A zero minimum permits optional use. A zero percentage targets the minimum. A maximum of zero disables an optional resource.

1. Establish the usable pool after initialization and protected reserves. Exclude unavailable capacity and avoid subtracting already-accounted costs twice. Track current availability separately.
2. Calculate the category target from that stable pool. Use the category target as the normal percentage base for its children. Recalculate when capacity genuinely changes, such as a storage remount. Starting another tool does not change the percentage base.
3. Allocate on demand. Admit mandatory work first. Protect all active minima. A new tool must fit its own minimum and the category's combined commitments. If necessary, reclaim optional capacity cooperatively. Defer or reject a request that still cannot fit. Roll back partial grants.
4. Grow towards preferred targets as demand increases. Permit useful expansion above preferred up to every applicable maximum when spare capacity exists. Reclaim borrowed capacity before reducing ordinary grants. Never reclaim an in-use buffer without owner coordination.
5. Support simultaneous tools without promising that all preferred targets will fit. Define deterministic priority and fair sharing for equal-priority demand in 13I. Release unused grants when work ends.

### Worked example

The arithmetic example uses KiB as whole test units and illustrative tool names. In [firmware configurations](stage-13g-i.md), convert KiB to bytes, use `min_bytes` and `max_bytes` and reference selected module IDs. The runtime test below uses a quantum of one KiB.

```json
{
  "resources": {
    "psram": {
      "tools": {
        "min_kib": 512,
        "preferred_percent": 50,
        "max_kib": 8192,
        "members": {
          "image-viewer": { "min_kib": 512, "preferred_percent": 25, "max_kib": 2048 },
          "file-manager": { "min_kib": 128, "preferred_percent": 10, "max_kib": 512 }
        }
      }
    }
  }
}
```

| Usable PSRAM after reserves | Tools target | Image viewer target | File manager target |
| ---: | ---: | ---: | ---: |
| 2 MiB | 1,024 KiB | 512 KiB | 128 KiB |
| 8 MiB | 4,096 KiB | 1,024 KiB | 409 KiB |
| 32 MiB | 8,192 KiB | 2,048 KiB | 512 KiB |

If both tools need to start, their combined minimum is 640 KiB. With only 600 KiB available after reclamation, both cannot be admitted together. An already active tool retains its minimum. With no PSRAM, use only an explicitly supported alternative or report the unmet requirement.

## Delivery plan

Each row gives the work and the evidence required to close it. The [13A audit](stage-13a.md) and [13B common contracts](stage-13b.md) are complete offline. [13C–13F physical profiles and firmware enablement](stage-13c-f.md) are complete offline. [13G–13I firmware settings and arbitration](stage-13g-i.md) are implemented offline. [13J–13L capacity validation and memory lifecycle](stage-13j-l.md) are implemented offline. [13M–13O flash, storage and scheduling](stage-13m-o.md) are implemented offline. [13P–13R UI, networking and individual tool grants](stage-13p-r.md) are implemented offline. [13S–13U power, pressure recovery and diagnostics](stage-13s-u.md) are implemented offline. [13V–13X cross-board validation and release review](stage-13v-x.md) covers local results and the outstanding release gates.

### 13A–13F — Hardware identity and compatibility

| Stage | Work | Completion check |
| --- | --- | --- |
| 13A | Audit S3 and P4 board assumptions, fixed buffers, resource claims, tasks, queues and storage layouts. | Record owners, units, lifetimes, technical constraints, opportunities to adapt and baseline build sizes. |
| 13B | Define contracts for capacity, counts, timing and exclusive claims. | Map each audited resource to an owner and document admission, release, failure and fallback behavior. |
| 13C | Define the exact physical board schema. | Validate a single hardware identity per file. Reject ambiguous memory choices and unverified pin activation. |
| 13D | Support shared hardware definitions with deterministic resolution. | Reject cycles, missing references and conflicting claims. Fingerprint the resolved hardware. |
| 13E | Migrate physical boards and move enabled hardware choices into firmware configurations together. | Map existing IDs and variants to explicit replacements. Preserve builds and isolate fixtures. Unconfirmed variants remain provisional. |
| 13F | Verify separation across the resolver, CLI, build paths, CI and OTA compatibility checks. | Disabling PSRAM changes firmware identity without changing hardware identity. Reject stale or incompatible artifacts. |

### 13G–13L — Runtime resource management

| Stage | Work | Completion check |
| --- | --- | --- |
| 13G | Add category and individual tool parameters to firmware configurations. | Validate units, ranges, references and mandatory minima. Define omitted-field behavior and migrate legacy configurations. |
| 13H | Implement the common runtime target calculation. | Test clamping, rounding, zero capacity, alignment, overflow and the worked example. |
| 13I | Implement hierarchical accounting, admission and sharing. | Test competing tools in both start orders, aggregate cutoffs, fair sharing, priority and controlled borrowing. |
| 13J | Validate declared, enabled and detected resources at startup. | Simulate capacity mismatches, absent PSRAM and failed providers. Report actual usable capacity and safe fallback. |
| 13K | Integrate internal RAM, PSRAM and DMA requirements. | Respect contiguous block limits and capability overlap. Test allocation failure, fragmentation and protected reserves. |
| 13L | Integrate acquisition, growth, shrinking, reclamation and release with owner lifecycles. | Inject partial startup, cancellation and cleanup failures. Verify accounting returns to baseline after successful teardown. |

### 13M–13R — Adaptive workloads

| Stage | Work | Completion check |
| --- | --- | --- |
| 13M | Plan flash layouts from physical capacity and selected firmware requirements. | Check alignment, application growth, OTA slots and recovery space. Reject impossible layouts and flag incompatible upgrades. |
| 13N | Adapt storage quotas, transfer chunks, caches and retention. | Exercise low space, missing or replaced media, remounts and SD/C6 coexistence without data loss. |
| 13O | Adapt CPU time, work batches, queues and concurrency. | Measure responsiveness, deadlines and starvation under load. Preserve watchdog and task safety margins. |
| 13P | Adapt rendering, frame buffers, input handling and refresh. | Verify portrait and landscape output, mandatory buffer sizes and reduced-memory rendering paths. |
| 13Q | Adapt network, HTTPS and update resources. | Test session limits, backpressure and transfer failures. Preserve authentication, complete verification and rollback. |
| 13R | Migrate tools, automation and background work to category and member grants. | Run simultaneous foreground and background operations, cancellation and retries without vendor-specific sizing in tools. |

### 13S–13X — Power, resilience and validation

| Stage | Work | Completion check |
| --- | --- | --- |
| 13S | Coordinate adaptive demand with the existing dynamic power manager. | Verify performance and no-sleep holds, idle transitions and recovery. Retain useful caches when recomputation is costlier. |
| 13T | Implement pressure detection, graceful degradation and recovery. | Test thresholds and recovery delays, protect critical services and prevent repeated allocation and release cycles. |
| 13U | Expose diagnostics through selected management interfaces. | Show capacity, reserve, target, current and peak use, ownership, refusal reasons and reclamation without exposing secrets. |
| 13V | Run cross-board and cross-capacity regression tests. | Cover both targets, supported zero/small/large PSRAM cases, varied flash layouts and simulated 8/32 MiB comparisons. Keep unsupported combinations synthetic. |
| 13W | Stress concurrent workloads and measure overhead. | Compare minimal and full builds with 13A baselines. Record peak use, latency, cleanup, starvation and recovery under sustained demand. |
| 13X | Complete integration, migration guidance and release review. | Verify artifacts, compatibility, budgets, host suite and full native CI. Record outstanding hardware gates separately before deployment. |

## Next step

Run full native CI on the candidate commit, including the matched S3 and P4 service builds. Keep Phase 12 hardware work paused until separately resumed.
