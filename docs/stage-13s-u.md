# Phase 13S–13U | Power, pressure recovery and diagnostics

Both [workload demos](stage-13p-r.md) enable the monitor through their existing runtime budgets. Configurations without runtime budgets or pressure settings keep the monitor disabled. Flash layout settings alone do not enable it.

## 13S | Power coordination

The existing power manager owns the SDK locks. It publishes the effective saving state and the performance and no-sleep owner masks directly to the monitor. A full event queue cannot lose the current policy. Failed lock transitions leave logical ownership unchanged. A performance hold overrides saving until its last owner releases it. A no-sleep hold remains independent.

Power saving uses the refresh minimum and limits a configured cooperative event batch to one event. It leaves cached file data available for reuse. Memory pressure still takes priority over performance requests. Active transfers, display geometry, accepted work, wake guards and verification requirements retain their existing contracts.

A display-owner build with power and a refresh rule can request a temporary performance hold for the first paint. It skips the boost while saving or under pressure. The owner checks after each render step and releases on completion, pressure, a 250 ms elapsed window or session failure. A slow callback can exceed the window. Cleanup retries a failed release and reports a retained hold. The serial-console demos compile the managers. They do not run a physical display session.

## 13T | Pressure and recovery

Optional firmware settings under `resources.pressure` use these defaults.

```json
{
  "free_percent": 13,
  "recover_free_percent": 20,
  "largest_percent": 25,
  "recover_largest_percent": 35,
  "recovery_ms": 1000
}
```

Supply all five integer fields when overriding the defaults. Recovery thresholds must exceed entry thresholds. Delay must be 1–60,000 ms. These are firmware settings. Decisions use runtime byte-addressable internal heap measurements.

- Enter immediately below the free percentage of total heap, at or below the internal protected reserve, or below the largest-block percentage of free space. Invalid readings, backwards time and cache allocation failure also trigger a reduction.
- Sample at service boundaries. The first healthy sample starts the recovery window. A reading below either recovery threshold interrupts it. Recovery requires another healthy sample after the delay. No polling task or timer is added.
- Configured providers reduce new admissions and work batches. The fixed-media read cache releases its allocation on a subsequent read under pressure. It can refill after recovery. Pending work retains ownership. A caller must retry a refused operation according to its own lifecycle.
- PSRAM and DMA still have independent capacity, reserve and contiguous allocation checks. PSRAM usage is reported separately. Low PSRAM alone does not throttle unrelated internal services.

## 13U | Inspecting resources

Use the serial `resources` command or management operation 23 (`resources`) when system diagnostics and runtime monitoring are selected. The operation requires system read access through the existing management authorization path. HTTPS still requires authenticated requests and an admitted exchange. If pressure prevents new remote requests, the local console remains independent.

Send one page byte. Each successful response contains 16 little-endian unsigned 32-bit words, exactly 64 payload bytes. Words 0 and 1 are version 1 and the requested page. Unused fields are zero. Owner masks use lifecycle owner IDs. Counters are boot-local. Reading a page does not allocate, invoke providers, change pressure or wake an idle owner.

| Page | Words | Meaning in order |
| --- | --- | --- |
| 0 internal, 1 PSRAM | 2–8 | Registered bytes, configured reserve, usable capacity, free bytes, largest block, used bytes, peak used from heap low watermark |
| 0 internal, 1 PSRAM | 9–11 | Committed arena bytes, peak committed bytes, grant owner mask |
| 0 internal | 12–15 | Latched cause mask, pressure entries, recoveries, recovery window active |
| 2 activity | 2–7 | Effective saving, performance owners, no-sleep owners, current tool slots, peak slots, tool owners |
| 2 activity | 8–15 | Refusal count, last reason, cache bytes, peak cache bytes, pressure-reclaimed bytes, two-slot tool target, recovery delay in ms, pressure mask |
| 3 service targets | 2–7 | Limited, saving, raster bytes, refresh packets, input batch, network interfaces |
| 3 service targets | 8–15 | HTTPS exchanges, request read bytes, OTA chunk bytes, automation rules, file handles, cache bytes, FAT transfer bytes, events |

Page 3 shows configured targets before caller-specific limits. Zero can mean an absent or disabled rule. Heap use includes SDK allocations. Arena and cache charges can overlap heap usage, so do not sum them. A cleanup failure keeps the relevant owner visible. No paths, payloads, credentials, pointers or tool arguments are returned.

Pressure bits are 1 low space, 2 fragmentation, 4 invalid heap, 8 clock regression and 16 failed cache allocation. The mask accumulates causes until recovery. Refusal codes are defined in [eg_pressure.h](../components/eg_events/include/eg_pressure.h). They describe instrumented admission and cleanup failures. They are separate from application errors and event drops.

## Offline validation

Run the workload, storage, lifecycle, power and Guition service suites with a host C compiler and the project test dependencies. [Recovery tests](../tests/adaptive/recovery.c) use injected time and heap measurements. [Service tests](../tests/test_guition_services.py) use simulated TLS and ephemeral credentials. Native verification uses ESP-IDF v5.5.2 with both workload configurations. Physical power consumption, wake behavior, heap fragmentation and UI latency remain open hardware checks.
