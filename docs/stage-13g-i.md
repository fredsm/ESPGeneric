# Phase 13G–13I — Firmware resource settings and runtime arbitration

## Configuration

Both [generic](../schemas/build-profile-v1.schema.json) and [physical](../schemas/build-profile-v2.schema.json) firmware requests accept an optional [resources object](../schemas/resources-v1.schema.json). Omitted or empty settings keep legacy behavior and composition identity. An omitted pool, category or member has no automatic entitlement. Existing services retain their original allocation paths until their migration. The two opt-in [demo profiles](../profiles/firmware-configurations.json) exercise the same configuration on different boards.

```powershell
python tools/build.py --configuration devkitc-s3-budget-demo --validate
python tools/build.py --configuration guition-p4-budget-demo --validate
```

Example fragment for a firmware configuration with both modules selected and PSRAM enabled

```json
{
  "resources": {
    "psram": {
      "diagnostics": {
        "min_bytes": 4096, "preferred_percent": 5, "max_bytes": 131072,
        "members": {
          "serial-console": {"min_bytes": 1024, "preferred_percent": 25, "max_bytes": 32768},
          "system-info": {"min_bytes": 4096, "preferred_percent": 50, "max_bytes": 98304}
        }
      }
    }
  }
}
```

- Pools `internal`, `psram` and `storage` use bytes. Pools `handles` and `queue` use `min_count` and `max_count` in whole items. Use one independent runtime pool per physical capacity or homogeneous count limit. DMA capability, time windows and exclusive claims remain separate constraints.
- Both levels require an unsigned 64-bit minimum and maximum and an integer preferred percentage from 0 to 100. Zero percent targets the floor. Zero maximum disables an optional rule. A member maximum cannot exceed its category maximum. Optional minima can oversubscribe the parent because they apply on demand.
- Category names are local slugs. Member names must be selected module IDs, including dependencies, unique within the pool. Optional priority ranges from 0 to 255. Larger values win. A member inherits the category priority when absent. The category defaults to zero.
- `mandatory` defaults to false independently at either level and requires a positive minimum when true. Mandatory tools must request service in every admission batch. A mandatory category needs sufficient direct or child demand to cover its floor. Reject impossible mandatory sums at configuration time where capacity is known. Live admission checks actual capacity again. A positive PSRAM budget requires enabled PSRAM.
- The host emits immutable tables in sorted category and member order. Category and member numbers are local to each table. Member zero represents direct work. The native build reads the same firmware request from a generated snapshot and checks it against the selected composition. Settings participate in the build fingerprint. Hardware identity and the existing OTA compatibility fields stay unchanged. A resource tuning change alone is compatible with the same hardware, partition layout and modules.

## Runtime contract

Use [eg_resource_budget.h](../components/eg_resources/include/eg_resource_budget.h) on the single owner task. The [implementation](../components/eg_resources/eg_resource_budget.c) uses caller storage, integer arithmetic and no heap. The generated `eg_budget_config` is linked only for configured profiles. Each present pool has one table. Give each table row a stable, zero-initialized `eg_budget_row_t`. Aggregate simultaneous requests for one configured member before admission. Never split a shared physical pool across independently admitted tables.

1. Set usable capacity after reserves and one quantity quantum per pool. Keep the base stable between real capacity changes. Supply current free availability separately, excluding outstanding commitments. Current free space can constrain grants without changing targets.
2. Set demand, technical minimum, owner and operation generation for each active row. The demand is an upper bound. Inactive rows request zero. The runtime rounds the greater of configured and technical minima up, rounds the hard maximum down, and rejects an empty aligned range. It calculates the percentage using quotient and remainder to avoid overflow, rounds down to a quantum and clamps. Members use the category target as their base.
3. Call `eg_budget_admit` with the complete table and all rows. The operation is all-or-nothing for requested minima. Request mandatory work separately first if optional tools may need to be deferred. Rejection leaves existing tokens and charges intact. A zero-minimum tool may receive an empty grant.
4. Direct work and children count once in the pool. The category minimum covers their aggregate. Each active category first receives its minimum, then ordinary targets compete by priority across the pool, then spare capacity is lent up to demand and both hard limits. Equal-priority requests share incremental quanta equally until a limit binds. Stable table order breaks indivisible ties. This provides deterministic sharing within a batch, without a fairness guarantee across successive batches.
5. A changed live grant returns `EG_GRANT_BUSY` with proposals. No token or backing changes. Coordinate retirement with owners before retrying, returning borrowed amounts first. Pending or uncertain amounts stay charged. Successful admission creates pending grants for new rows. Use the [13B confirmation and cleanup protocol](stage-13b.md) for actual acquisitions, rollback and release. A verified release removes the charge. Replan after the batch changes.

## Offline coverage

[Configuration tests](../tests/test_resource_config.py) cover legacy requests, CLI and native identity, units, references, mandatory sums and both targets. [Runtime tests](../tests/resource_budget_test.c) cover the worked example, alignment, overflow, insufficient capacity, parent limits, both start orders, priority, fair sharing, stale operations and cleanup. [Generated table tests](../tests/resource_generated_test.c) compile firmware settings into the host runtime and exercise admission, confirmation and release.

The full host run passed 247 tests. Additional focused checks covered the generated tables and 1,025 equal-priority capacity cases. ESP-IDF v5.5.2 built both demo profiles with their tables linked. The existing S3 reference PSRAM and Guition rev3 bring-up builds retained their 13F sizes with no budget symbols. All 270 CI cases resolved. The complete native CI matrix remains pending.

[13J–13L](stage-13j-l.md) added startup validation, firmware reserves, allocation and lifecycle integration. The demo console now uses an optional managed heap history. Hardware qualification remains deferred.
