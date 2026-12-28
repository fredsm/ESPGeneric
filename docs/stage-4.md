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
  (compile-time assertion). Two owner masks (expanded to 32 bits in Stage 6), one uptime timestamp,
  existing capability registry and event-bus references; no owner table,
  reference counters, periodic polling or per-request allocations.
- `eg_power_set_saving(manager, bool)` is the only setting API. The preference
  is volatile at this stage. Persistence and user interface are deferred to
  the planned configuration group; no modification to the core settings schema.
- `eg_power_request` and `eg_power_release` add or remove one or both
  requirements by owner ID 0..23 (expanded from 0..15 in Stage 6). Duplicate operations are idempotent.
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

## 4D-4F: Native governor, DFS and shared PM locks

Selecting the same `power` feature now enables `CONFIG_PM_ENABLE` explicitly;
all unselected compositions retain the previous SDK settings. No automatic DFS
startup, PM profiling, tracing or automatic light sleep. Safe boot skips
the manager, so the CPU stays at the SDK startup configuration. An existing
4A-4C build directory with stale PM-disabled sdkconfig must be recreated
rather than silently accepting a policy-only firmware.

- One explicit `esp_pm_configure` at successful initialization. The upper
  bound is `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ`, not an assumed maximum or
  an overclock. The S3 floor is 80 MHz, the P4 floor 40 MHz (XTAL; valid
  with both P4 PLL revision families in IDF 5.5.2). Normal and Power Saving
  share the native DFS envelope: active work may use the configured maximum,
  idle work may scale down. Power Saving's additional sleep behavior comes
  later. Neither profile introduces a frequency cap on demanding tools.
- Two native locks per manager, CPU_MAX for aggregate Performance owners and
  NO_LIGHT_SLEEP for independent explicit NO_SLEEP owners. CPU_MAX itself
  inhibits SDK automatic light sleep. SDK drivers retain their own locks;
  the manager never releases or bypasses a driver lock. Native acquisition
  is at the first owner and release at the last owner; duplicate operations
  cannot inflate native refcounts. Both lock allocations occur once in the
  SDK during init, never per tool or transition. No new task/timer/queue,
  no application heap allocation. Context <=40 bytes on 32-bit targets.
- Native calls precede logical mask changes; an error rolls back to the
  previously committed aggregate. If rollback also fails, observed native
  bits differ from the policy and status reports `native_ready=false` and
  denies sleep eligibility; later requests can reconcile the native state.
  Initialization failure releases unheld locks and does not advertise
  capability. Shutdown with no holds restores the fixed SDK default CPU
  frequency, disables automatic sleep and deletes only our own handles.
  A failed cleanup retains capability until explicit cleanup succeeds.
- Status contains configured bounds (not live frequency), native held bits
  and readiness. No changes to the ON/OFF user preference, event contract,
  settings schema or public owner limits. Native PM locks intentionally
  control SDK automatic sleep only; they cannot enforce a raw sleep call.
  Explicit sleep admission and manager coordination remain later stages.
- CI checks SDK config and linked SDK lock/configure APIs with the feature,
  and checks native PM remains disabled without it. Standalone S3/P4 power
  builds plus S3 native Wi-Fi and P4 native Ethernet mixed compositions
  enforce provisional separate budget gates against Stage 4A-4C run 42
  (24 KiB image/bin and 8 KiB DIRAM allowance for SDK PM integration).
  Existing non-power budgets are unchanged. Host tests exercise both P4
  revision-family max values, S3, refcounts and injected allocation,
  configure, lock and cleanup errors. Runtime power and sleep behavior
  still require physical testing.

Pinned SDK references: [PM implementation](https://github.com/espressif/esp-idf/blob/v5.5.2/components/esp_pm/pm_impl.c),
[P4 supported clock frequencies](https://github.com/espressif/esp-idf/blob/v5.5.2/components/esp_hw_support/port/esp32p4/rtc_clk.c),
[SDK lock implementation](https://github.com/espressif/esp-idf/blob/v5.5.2/components/esp_pm/pm_locks.c).

## 4G-4I: Explicit sleep, wake sources and resume

The same `power` feature provides a synchronous owner-task-only sleep
transaction. No boot, idle-loop, console, or tool path invokes it implicitly.
SDK automatic light sleep remains disabled in every power profile. Boot only
binds the existing resource registry and records the SDK boot wake cause;
safe boot skips both the governor and binding.

- 4G: `eg_power_sleep` validates mode, timer and policy before touching SDK
  wake configuration. Light sleep requires Power Saving ON; explicitly
  requested deep sleep may also be used from Normal. Performance, NO_SLEEP,
  native lock mismatch, invalid time, unresolved cleanup, event dispatch,
  unbound manager and any resource claim deny both. Until 4J-4L implements
  peer coordination, **only a power-only composition with no other compiled
  or ready capability** (including PSRAM) can enter explicit sleep. Nothing
  is disconnected, flushed, evicted or shut down by the sleep service.
  This deliberately denies mixed compositions even when peers appear idle.
  Compile out the heavy raw sleep-entry backend for such builds (and PSRAM
  builds); their public API fails closed, and status reports
  `sleep_entry_available=false`. The boot wake snapshot remains available.
  Feature selection, not application code, controls this gate.
- 4H: every request includes a timer from 100 ms to 24 h (conservative
  initial limits); optionally one board-declared, externally biased,
  unused GPIO input with no configured internal pull and board active level.
  Its ID must resolve to a GPIO input, the board routing must permit it,
  the SDK must verify RTC wake capability, and the resource registry must
  grant the pin. No raw arbitrary pin, no unverified generic-board GPIO,
  no output or bus pin, and no global GPIO/wake reset. Both targets use
  EXT1; the generic boards support timer-only until routing is verified.
  A timer always provides fallback. The actual circuit, bias and polarity
  require hardware validation; a declared input is not physical discovery.
- 4I: use `esp_light_sleep_start` (returns to same owner task) and
  `esp_deep_sleep_try_to_start` (success never returns; rejection returns an
  error). On returning, remove only our timer and EXT1 source, release RTC
  hold and restore the unused pin's digital mux, then release its claim.
  The service exclusively owns these SDK wake settings; raw SDK sleep/wake
  calls or concurrent external configuration are outside the contract.
  Failed cleanup is retained and explicitly retryable; a pin with unresolved
  trigger/mux/hold remains claimed and additional sleep/shutdown is blocked.
  SDK owner callbacks must not reenter the transaction. Entry and cleanup
  errors are separate; successful light sleep reports SDK primary wake reason,
  single GPIO if identifiable, elapsed uptime and resumed=true, then resets
  idle age. Multiple simultaneous sources are not represented as a complete
  bitmap by the primary-cause API. Deep wake is a fresh boot, with captured
  boot wake reason/GPIO in power status; no RTC-retained tool state, no
  persistent setting change and no automatic deep sleep. Successful sleep
  may interrupt physical debug/serial links; this is not a transparent
  peripheral-resume guarantee.
- Memory: one existing resource-registry reference and small transaction/
  wake fields, <=48-byte total 32-bit manager context. No extra manager,
  timer object, task, queue, heap allocation or wake-source table. Existing
  SDK wake machinery and fixed-size resource claims are reused. Basic light
  sleep leaves optional CPU/peripheral power-down retention disabled rather
  than enabling deeper light sleep at the cost of extra RAM. This may reduce
  the energy savings versus retention-enabled light sleep; deep sleep is
  unaffected. Do not change SDK cache-off/IRAM safety placement.
  First integration run 44 measured P4 standalone 201216 B image binary /
  77388 B DIRAM and P4 reference 201760 B / 77388 B, exceeding the previous
  DIRAM cap. Mixed builds cannot sleep yet, so remove the unused entry
  machinery instead of widening mixed-case gates. Only standalone power DIRAM
  ceilings are adjusted to the measured S3 reference 57067 B / P4 77388 B
  plus 1024 B of headroom; all
  non-power and mixed-case limits stay unchanged. Two reference-board cases
  are measured against reference-minimal run 43.
  Host tests exercise both targets, timer and RTC GPIO paths, invalid
  profiles/pins/modes, logical/native blockers, entry rejection, failure
  unwinding and retained cleanup. Actual wake/reset and current must be
  tested on physical S3/P4 boards before enabling idle sleep.

Pinned SDK: [sleep public API](https://github.com/espressif/esp-idf/blob/v5.5.2/components/esp_hw_support/include/esp_sleep.h),
[wake configuration and sleep implementation](https://github.com/espressif/esp-idf/blob/v5.5.2/components/esp_hw_support/sleep_modes.c).

## 4J-4L: Connectivity, storage and peripheral power coordination

- **4J – connectivity/network:** Raw light and deep sleep are blocked by
  any occupied provider, READY link, active lease, ON mode, transition,
  quarantined cleanup, attached netif, pending interface state or retained
  route. A failed start which completely unwound and has no demand is
  eligible again; an uncertain failure is not. OFF or idle AUTO are eligible
  only after the manager confirms teardown. Covers STA/AP, BLE, native/SPI
  Ethernet and P4 Hosted through the existing provider contracts. The
  retained, successfully initialized ESP-NETIF/event-loop infrastructure
  can remain without any interfaces; partial global stack init blocks sleep.
  Neither sleep mode changes radio policy or attempts to resume a connection.
- **4K – storage:** A mounted volume (even read-only or with no open files),
  any retained file/directory handle, mount/unmount/format transition, or
  quarantine blocks sleep. Fully unmounted, cleanly released providers
  permit admission. No implicit flush, unmount, format, remount or NVS write.
- **4L – peripherals:** The existing resource registry is the sole
  controller/pin ownership authority. Any claim blocks raw sleep, including
  idle but open GPIO, I2C, SPI, UART or SD bus devices and retained cleanup.
  Only the existing verified RTC wake-pin transaction may claim a pin after
  admission. The board owner must explicitly close resources before entry;
  there is no driver power-down hook, automatic reset, or resume replay.
- The normal boot lifecycle must be complete and selected managers active.
  A single read-only composition guard is registered once at power init;
  no per-manager allocation or periodic polling. A 16-bit blocker mask is
  obtained through eg_power_sleep_blockers, and the entry API evaluates the
  same check immediately before configuring wake sources. It does not reserve
  eligibility or bypass SDK intrinsic sleep conditions. Independent holds,
  local policy, clock, resource claims, capability readiness and pending
  wake cleanup still veto entry. The owner task must exclusively use these
  services; raw SDK calls or unmanaged peripheral users are unsupported.
- A build-time module allowlist enables the raw SDK sleep backend only for
  known coordinated modules without PSRAM. Console, diagnostics, future
  unknown modules and PSRAM remain fail-closed. No new task, timer, queue,
  heap allocation, manager dependency or configuration-schema change. At most
  one pointer added to the power context (<=56 B alignment-inclusive on
  32-bit); peers grow by zero bytes. No automatic sleep is introduced.
- CI adds a power + flash storage build for each target and preserves the
  S3 Wi-Fi/P4 Ethernet mixed cases. Existing non-power budgets unchanged.
  Mixed DIRAM ceilings account for the raw sleep machinery observed in
  run 44 (S3 92119 B and P4 86490 B plus 1 KiB); P4 reference power
  image/binary receives 2 KiB headroom over run 45. New storage builds
  have provisional measured Stage 2 storage-flash baseline plus 32 KiB
  image/bin and 12 KiB S3 / 14 KiB P4 DIRAM for SDK PM+sleep. These are
  build gates, not measured battery savings. Actual wake, re-opening
  services, companion hardware current and physical GPIO/bus behavior
  remain to be qualified on boards; host tests and CI are not physical
  sleep validation.

## 4M-4O: Optional battery and power-source monitoring

- **4M:** The optional `battery` feature depends on `power` but does not
  select a hardware driver. A single boot-local provider is optional.
  It may report measured millivolts, power source (battery, external,
  unknown), battery presence (present, absent, unknown) and charge state
  (idle, charging, full, unknown), independently. An absent provider is a
  normal supported state; an unsuccessful or entirely unknown sample is not
  advertised as valid. Status returns a snapshot and age from the existing
  monotonic clock; clock regression denies validity. Capability bit 19
  denotes a successful observation, not a live peripheral or a battery
  hardware declaration. No guessed percentages or inferred charger state.
- **4N:** The separately selectable `battery-adc` driver uses native ADC1
  oneshot and eFuse curve-fitting calibration (12 dB, default bit width,
  four calibrated samples per explicit refresh). No raw fallback. Board
  schema v2 may declare an optional `battery_adc` object; existing generic
  and reference profiles intentionally have none. Inputs must be dedicated,
  assignable input-only GPIOs and must not overlap any interface, device,
  reserved GPIO or Ethernet/companion signal. ADC1 is GPIO1-10 on S3 and
  GPIO16-23 on P4 (pinned SDK map; native mapping also checked). Acquisition
  claims the analog pin and optional externally biased, logic-level source
  sense pin atomically. ADC unit and calibration handles are acquired only
  for the synchronous sample, freed after every attempt, and the dedicated
  pads returned to no-pull, disabled digital inputs. A cleanup failure
  retains claims and blocks sleep/shutdown/refresh until explicit cleanup
  succeeds. No ADC DMA, periodic polling, new task, timer, application heap
  allocation or background activation.
- **4O:** Board-specific integer critical/low voltage thresholds classify
  a valid battery-sense voltage (inclusive boundaries), not state of charge
  or battery chemistry. A provider without thresholds remains unknown.
  There is no automatic profile change, charger control, cutoff, shutdown
  or deep sleep. Explicit policy consumers must use snapshot freshness and
  board electrical qualification; thresholds are advisory, not a battery
  protection circuit. If the optional source input is present, two consistent
  samples report external power when active; inactive means battery only
  when the board explicitly declares that power-path guarantee. Otherwise
  source remains unknown. ADC voltage alone cannot establish presence or
  charging. Native ADC/source observations are atomic: a failed conversion
  invalidates the whole refresh.
- Board schema requires `pin`, `divider_num`, `divider_den`,
  `max_mv`, `low_mv`, `critical_mv`, `external_pin` (null when absent),
  `external_active_low`, and `battery_on_inactive`. The ratio is
  battery_mV / pin_mV; denominator and numerator must be integers
  1..1000 with numerator >= denominator. The critical and maximum voltages
  must map inside the conservative 150..2450 mV calibrated pin envelope.
  Every sample must also fall within that envelope; overrange or failed
  calibration is invalid. Verify divider tolerances, transient input limits,
  filtering/settling, source polarity and thresholds against the actual
  board circuit. No board is qualified by the synthetic host fixture.
- A battery observation does not hold a power lock or prevent raw sleep.
  The composition guard blocks in-flight sampling, pending cleanup and
  uninitialized/failed lifecycle. The standalone power manager grows by
  zero bytes; a selected battery manager has <=48 B static context on
  32-bit targets and the native adapter <=24 B plus its one descriptor.
  SDK handles can allocate temporarily only on refresh; no native allocation
  at boot. Non-battery builds retain existing component selection, settings
  and budget limits.
- CI adds ADC-free battery-policy and battery-ADC compositions on S3/P4.
  New provisional size gates use run 46's standalone power measurements:
  policy +4 KiB image/bin and +256 B DIRAM; native +24 KiB image/bin and
  +4 KiB DIRAM. The native SDK ADC component brings legacy driver dependencies
  at build time; ELF checks reject continuous ADC and unintended storage
  providers. Host tests cover synthetic routing, source transitions,
  thresholds, unavailable/failed readings, resource conflicts, cleanup
  stages and sleep admission. Hardware voltage accuracy, charge status,
  source switch transients and actual sleep remain unqualified.

Pinned SDK documentation: [S3 oneshot](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/api-reference/peripherals/adc_oneshot.html),
[P4 calibration](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32p4/api-reference/peripherals/adc_calibration.html).

## 4P-4R: Cooperative idle policy and wake scheduling

- **4P - idle detection:** The owner task continues to mark real activity
  with `eg_power_activity`; a changed preference or requirement also restarts
  the idle interval. Reads and duplicate requests do not. A single internal
  five-second threshold uses the existing monotonic activity timestamp.
  Pending core events, event dispatch, incomplete lifecycle, an invalid
  clock, active/retained resources and every existing manager inhibitor defer
  automatic sleep. No new activity history, CPU sampler, event subscription,
  task, periodic poll or timer allocation. Owners must hold NO_SLEEP for
  asynchronous work without a known deadline/supported wake path.
- **4Q - automatic light sleep:** At a genuine idle boundary the owner calls
  `eg_power_idle_step`, which automatically chooses whether to invoke the
  existing guarded light-sleep transaction. Normal, Performance, safe boot,
  unsupported compositions and PSRAM builds cannot enter through this path.
  The SDK governor's automatic light-sleep flag stays disabled; this policy
  cannot bypass the existing guards or force any peer teardown. Default
  Power Saving is still OFF. Explicit light/deep sleep behavior is unchanged;
  no automatic deep sleep, no forced battery sampling or radio activation.
- **4R - wake scheduling:** Pass the earliest absolute monotonic deadline
  across all deferred work (including work scheduled by SDK users), or
  `EG_POWER_NO_DEADLINE` only when no deadline exists. No separate deadline
  table or timer service; the owner already knows its work schedule. The
  automatic timer is capped at five seconds, shortened to leave a 20 ms
  best-effort wake margin before a deadline. A due or too-close deadline
  (less than 100 ms sleep plus margin) causes a no-op. Subtraction avoids
  overflow; a clock regression denies entry. Timer-only automatic wake avoids
  claiming a GPIO or assuming an input circuit; deliberate GPIO wake remains
  available via the explicit API. The margin is not a hard real-time bound.
  On return, the caller rechecks runnable work/deadlines before waiting or
  invoking the idle policy again. Successful, early and rejected entry all
  restart idle age, including timer-configuration failure, to prevent
  immediate retries; retained cleanup still requires explicit recovery.
- **Integration boundary:** The current firmware does not retain an application
  dispatcher after boot, and no persisted setting/UI exists yet. The
  cooperative API is linked and tested on both targets, but **no boot path
  invokes it today**. Stage 4S-4U can bind the persisted ON/OFF preference;
  the future owner dispatcher must invoke the idle boundary only after all
  runnable work/events are drained and arrange a normal blocking wait until
  work or the next eligibility/deadline changes. It must not spin on a no-op.
  No artificial main-task loop or new power worker is introduced just to keep
  an idle-only firmware alive. Actual automatic hardware sleep remains a
  board/runtime qualification item rather than a claim based on host tests.
- Memory: zero additional bytes in the power-manager context or peer
  contexts, no additional SDK lock or dynamic allocation, and only bounded
  transient stack locals for each idle call. The existing power composition
  budgets and native sleep backend allowlist remain unchanged. Host tests
  exercise idle boundary, pending events, deadline margins and overflow,
  independent holds/peer guards, early wake, rejected entry, retained cleanup,
  and disabled backend/PSRAM on both targets.

## 4S-4U: Power diagnostics, wake reporting and persistent preference

- **4S:** Optional `eg_power_diagnostics` combines the existing policy
  snapshot, authoritative light/deep blocker masks, automatic-only flags
  (idle age, pending events, deadline proximity), and the candidate timer.
  This shares the automatic timing calculation with idle entry; no query
  changes policy, resets idle age, samples a battery or starts hardware.
  A snapshot is not an admission reservation. Optional console `power`
  prints configured frequency bounds, effective profile, owner masks, sleep
  blockers and wake information; no command can force sleep.
- **4T:** Retain one boot-local sleep result (mode, automatic/explicit,
  elapsed uptime, primary wake reason/GPIO, separate entry/cleanup errors)
  and two saturating 16-bit counters of admitted transactions which returned
  and successful light-sleep resumes. Refused admission does not overwrite
  history. An admitted timer setup failure counts; a cleanup failure after
  successful sleep counts as resumed while exposing pending cleanup separately.
  Deep-sleep success never returns; its next boot is captured by the existing
  independent boot wake snapshot. No log ring, timer, instrumentation,
  periodic update or NVS write; counters reset on boot. Context <=88 B
  on 32-bit targets (previous <=56 B). Nothing grows in non-power builds.
- **4U:** Existing eight-byte config blob, same key/partition and NVS
  transaction. Schema 1 loads unchanged with OFF; schema 2 stores the
  boolean in the first reserved byte. Explicit saves encode schema 1 when
  OFF (downgrade-compatible) and schema 2 when ON. Unknown/corrupt
  versions or failed I/O retain read-only safe-boot behavior; older firmware
  refuses schema 2. No migration write at load, no wire-size/partition expansion,
  no performance preference. Non-power compositions preserve the flag but
  ignore it. Power+console exposes staged `config powersaving on/off`,
  existing save/discard, and read-only diagnostics; like other core settings,
  save applies on next boot. Safe boot never starts power. The console and
  PSRAM raw-sleep exclusions remain unchanged; the console can provision a
  flag for a compatible non-console firmware, preserving the NVS partition.
- **Runtime binding:** On a successful normal boot with Power Saving ON,
  a known coordinated non-console/no-PSRAM composition can reuse the existing
  main task as a temporary idle owner. It drains pending core events, checks
  all guards, and uses a blocking FreeRTOS task delay for the five-second
  idle threshold (not a new timer object or task). Before idle entry it
  supplies the existing SDK ESP Timer's earliest alarm to the guarded
  idle step; the current boot-only firmware has no scheduled application
  work. A close deadline skips sleep; a persistent inhibitor or transaction
  error terminates the loop, without implicit cleanup or busy retries.
  OFF, safe/degraded boot and unavailable backends retain prior return
  behavior. When an application dispatcher is introduced it must replace
  this boot-only loop and supply ALL work deadlines and inhibitors, including
  RTOS/SDK work not covered by ESP Timer. No automatic deep sleep or GPIO
  wake, and no automatic driver/radio/storage start. Physical sleep and
  wake timing remain unqualified; the owner stack is retained only in the
  opt-in eligible idle runtime (no new stack allocation).
- CI adds a power+console case on both targets to verify command inclusion,
  backend exclusion and memory gates; provisional ceilings use the measured
  run 49 standalone power baseline plus 24 KiB image/bin and 8 KiB DIRAM
  for console and diagnostic integration. Run 50 measured S3/P4 battery
  policy DIRAM at 56935/78154 B, P4 generic power image/bin at
  204132/204480 B and P4 reference power at 204674/205008 B. Run 51
  confirmed that substituting the native notification wait did not reduce
  the P4 reference image or DIRAM, so retain the regular blocking delay
  rather than claiming the task notification slot. Adjust only these four
  existing power-specific ceilings: battery-policy DIRAM to measured +256 B,
  P4 power/reference image and bin to measured +512 B. Every non-power
  ceiling, other power ceiling, and original baseline remains unchanged.
  The measured growth includes existing SDK scheduling support linked for
  the safe idle runtime, not an additional background task.
  Tests cover legacy/default/new records, explicit save, failed commit,
  malformed flags, safe mode, non-power console isolation, diagnostic
  semantics, saturated counters and boot-only idle gate.

## 4V-4X: Regression, memory gates and software closure

- **4V:** Preserve lifecycle dependencies if native initialization cannot
  unwind its locks. Optional failures that fully unwind degrade normally;
  retained state blocks event-dispatch cleanup and requires explicit recovery.
  Keep sleep transactions busy through restoration, including retry, and reject
  battery initialization during event dispatch. Existing guard and ownership
  policies are unchanged; no peer is shut down to make sleep possible.
- **4W:** Automatic entry samples the clock after its single peer guard pass,
  checks the deadline again and retains a monotonic pre-entry activity floor.
  A refused idle boundary does not overwrite sleep history. A clock regression
  after resume is reported as an invalid elapsed duration, not invented time.
  Diagnostics use one guard snapshot for both blocker masks. No new fields in
  the 88-byte manager budget (elapsed validity uses existing result padding),
  no new task, native lock, timer, persistent record or heap allocation.
- **4X:** The size catalog records all 14 measured power-enabled compositions
  from green run 52 (commit 8e4f3c1). Its standalone S3/P4 image sizes are
  188559/204132 B; DIRAM 56887/78106 B. Keep all non-power budgets unchanged.
  The P4 ADC-free battery-policy image/bin limits had only 96/80 B remaining;
  reserve closure headroom of 512 B above their run 52 measurements
  (205674/206016 B), retaining the DIRAM ceiling. Add real S3 octal and P4 hex
  PSRAM power builds: measured run 52 PSRAM preset references plus 24 KiB
  image/bin and 8 KiB DIRAM; these are bounded comparison references, not
  measurements of the new composition. Both must link the governor and omit
  the explicit deep-sleep entry backend. The existing console, no-PSRAM,
  Wi-Fi, Ethernet, storage and battery cases retain their composition checks.

### Hardware qualification checklist (pending)

CI covers policy/fault regression, both target compilations, composition and
static size limits. It cannot establish board current or electrical behavior.
Before claiming physical support, verify each real board/memory variant:

- Boot with default OFF, persisted ON and safe mode; verify temporary
  Performance ownership returns to the selected baseline and normal tools
  still operate. Confirm no forced disconnect, unmount or pin reassignment.
- Measure frequency, idle/active/sleep current, minimum free internal heap and
  main-task stack high-water mark; repeat idle cycles and check for leaks.
- Confirm safe timer wake, elapsed reporting, near-deadline refusal and
  independent sleep inhibitors; validate board-declared RTC GPIO electrically.
  Deep sleep is explicit only; verify reboot/wake cause and retained settings.
- Check PSRAM and console builds refuse raw sleep while preserving normal
  operation. Exercise Wi-Fi/BLE/Ethernet/companion, mounted storage and active
  peripheral claims; confirm sleep is refused rather than disrupting them.
- On boards with declared battery hardware, compare calibrated ADC observations
  against known source voltages, verify optional/unknown source state, and
  confirm low/critical reporting never forces destructive shutdown.

## Implementation status

| Group | Scope |
| --- | --- |
| 4D-4F | Complete: explicit native ESP-IDF PM, target-specific DFS and native locks |
| 4G-4I | Complete: explicit guarded light/deep sleep, bounded timer/verified RTC GPIO and resume results |
| 4J-4L | Complete: connection, storage and resource sleep admission; no forced eviction |
| 4M-4O | Complete: optional board-declared battery/source monitoring, calibrated ADC/provider, unknown states and voltage thresholds |
| 4P-4R | Complete: cooperative idle admission, bounded deadline-aware automatic light-sleep service |
| 4S-4U | Complete: compact diagnostics, boot/last wake, persisted ON/OFF preference and boot-only idle runtime |
| 4V-4X | Complete: software lifecycle/edge-case hardening, budget and composition regression; physical qualification pending |

Physical validation must prove driver
constraints, sleep/wake behavior, heap/stack use and measured current for each
board/variant, not merely a successful firmware build.
