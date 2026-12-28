# Stage 4 - Power, sleep and battery management

## 4A-4C: Central Power Manager foundation

One optional, board-independent `power` feature, `eg_power` manager and
software capability bit 18. It works on S3/P4 with or without battery, radio,
storage, display or PSRAM. The manager registers during optional boot; safe
boot does not initialize it. Readiness means the policy service is available,
not that CPU scaling, sleep or a battery is available. No hardware pin,
resource claim, native PM governor, sleep API, application task, new timer,
heap allocation or NVS write is introduced here.

### Single user preference

The **Power Saving** setting is a single boolean, OFF by default. OFF means
Normal; ON means Power Saving. Performance is a temporary tool-owned
requirement, never a persistent user-selectable profile.

| Power Saving switch | Performance held | Effective profile |
| --- | --- | --- |
| OFF | No | Normal |
| ON | No | Power Saving |
| OFF | Yes | Performance |
| ON | Yes | Performance |

Changing the switch while a performance request is held changes the
configured preference, not the effective profile. Releasing the last
performance request restores the current preference, not an older profile.
Independent no-sleep requests inhibit light sleep without forcing Performance.
The manager never disconnects a radio or silently releases another owner's
resources.

### Contract and resource limits

- One zero-initialized boot-local context, <=32 bytes on the 32-bit target
  (compile-time assertion). Two 16-bit owner masks, one uptime timestamp,
  existing capability registry and event-bus references; no owner table,
  reference counters, periodic polling or per-request allocations.
- `eg_power_set_saving(manager, bool)` is the only setting API. The preference
  is volatile at this stage. Persistence and user interface are deferred to
  the planned configuration group; no modification to the core settings schema.
- `eg_power_request` and `eg_power_release` add or remove one or both
  requirements by owner ID 0..15. Duplicate operations are idempotent.
  Performance implies a no-light-sleep condition without modifying the explicit
  NO_SLEEP mask. Owner IDs are cooperative labels, not authorization or task
  identity. Multiple operations within one owner must coordinate that owner's
  hold. No automatic timeout/revocation; the owning tool releases promptly.
- The existing monotonic system uptime timestamps explicit activity and real
  changes to settings or requirements. Query computes idle age on demand.
  Duplicate requests/settings and plain status reads do not reset activity.
  Clock regression reports invalid time, zero idle age and denies local sleep
  policy; holds can still be released.
- `eg_power_status` is authoritative: preference, effective profile, owner
  masks, running, activity and idle age, clock-valid flag and
  `policy_allows_light_sleep`. The latter is **only a local policy gate**:
  running, valid clock, effective Power Saving, no explicit no-sleep hold.
  It is NOT a sleep-admission decision, a hardware readiness claim, or a
  trigger to enter sleep. Future stages check idle timing, other managers,
  wake sources and native SDK constraints. No automatic light/deep sleep yet.
- Same single owner task as other core managers. SDK/ISR callbacks and reads
  from foreign tasks are unsupported. No mutation from event dispatch; read
  access during dispatch is allowed. Changes post best-effort
  `EG_EVENT_POWER_POLICY` on the existing bounded bus; source identifies
  setting/requirements/stop, detail is effective profile, value is configured
  boolean. Event loss does not lose state. Activity generates no event flood.
- Shutdown refuses active holds, retaining capability and context. After
  coordinated release, explicit shutdown is terminal for this boot; repeated
  shutdown is idempotent. Lifecycle failures retain dependencies and do not
  retry implicitly. No hidden activation or forced shutdown of peer services.

### Build and validation

```sh
python tools/build.py --board generic-esp32s3 --feature power
python tools/build.py --board generic-esp32p4 --feature power
```

Both targets have standalone composition CI cases. Manifest/ELF checks keep
power policy out of every unselected build and require it when selected.
Policy-only CI rejects SDK PM governor activation. No hardware or IP provider
is selected by the feature. Selection tests cover independent coexistence
with networking/storage. Host tests cover switch/override order, overlapping
holds, independent no-sleep, invalid IDs/flags, activity, clock regression,
event overflow/reentrancy, safe boot and shutdown retention. C++ linkage is
checked alongside other core APIs.

Initial ceilings use the measured minimal S3/P4 binaries and DIRAM from
[Stage 3 closure CI run 41](https://github.com/fredsm/ESPGeneric/actions/runs/52189369528)
(commit `c7a75b9`) plus 4 KiB image/binary and 512 B static DIRAM. These are
reference-based gates, not measured active power usage. Existing budgets and
partition layout are unchanged. No physical power savings are claimed.

## Remaining implementation plan

| Group | Scope |
| --- | --- |
| 4D-4F | Explicit native ESP-IDF PM configuration, target-specific CPU frequency scaling and native PM locks; Normal vs temporary Performance |
| 4G-4I | Explicit guarded light/deep sleep, timer and verified GPIO wake sources, wake reason and resume contracts |
| 4J-4L | Connection and resource coordination: native S3 Wi-Fi/BLE, Ethernet/P4 Hosted, storage/bus safety; no forced eviction |
| 4M-4O | Optional board-declared battery/power-source monitoring, calibrated ADC/provider, unknown states and board-specific thresholds |
| 4P-4R | Event-driven idle policy and Power Saving-enabled automatic light sleep only when eligible; no automatic deep sleep |
| 4S-4U | Power diagnostics, inhibitors and wake reporting, explicit setting persistence/UI |
| 4V-4X | Lifecycle, coexistence, measured budgets and physical qualification/closure |

Native frequency scaling, automatic light sleep and battery monitoring are
deliberately not implemented in 4A-4C. Physical validation must prove driver
constraints, sleep/wake behavior, heap/stack use and measured current for each
board/variant, not merely a successful firmware build.
