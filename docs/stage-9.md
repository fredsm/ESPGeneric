# Stage 9 — Automation and scheduling

Automation is an independently selected feature for ESP32-S3 and ESP32-P4. It
requires only the existing tool runtime, not a display, console, network,
storage, sensor, PSRAM or a new FreeRTOS task. The minimum/default composition
is unchanged. The manager follows the existing owner-task/lifecycle contract;
safe boot skips optional initialization.

| Increment | Scope | Status |
| --- | --- | --- |
| 9A–9C | Fixed rule catalog, lifecycle and cooperative occurrence scheduler | Implemented |
| 9D–9F | Boot, initial delay, interval and calendar trigger policies | Implemented |
| 9G–9I | Tool Manager bridge, admission, timeout/cancellation and results | Planned |
| 9J–9L | Event triggers and bounded conditions | Planned |
| 9M–9O | Versioned persistent configuration and restore | Planned |
| 9P–9R | Owner dispatch, idle/wake and power coordination | Planned |
| 9S–9U | Optional local management, UI/API and reference automations | Planned |
| 9V–9X | Edge-case, resource-budget and compatibility closure | Planned |

## Foundation (9A–9C)

Select the feature `automation` explicitly. The Automation Manager depends on
the existing Tool Manager, and is initialized only after its binding is ready.
It owns at most eight definitions and one claimed occurrence; the software
capability reports manager readiness, not global enablement. Global enablement
defaults OFF; each definition also requires explicit enablement.

Definitions have nonzero stable IDs, bounded printable names, an existing
executable tool ID, and up to two typed arguments. Text is copied into a
bounded inline store (no retained borrowed pointers). The catalog accepts
foreground-only executable descriptors for configuration at this stage; future
unattended admission must explicitly check the Tool Manager's background flag,
readiness, add-on policy, and resource ownership. This stage never runs tools.

The scheduler accepts explicit absolute monotonic microsecond deadlines. A
caller's pump promotes due occurrences; claims are round-robin, at most one
at a time. Duplicate arms coalesce without changing an existing deadline.
Edits discard unclaimed occurrences; a claimed rule cannot be edited or
removed. Disabling either gate discards unclaimed work without releasing an
active claim. Only its exact boot-local token can finish it. Tokens do not
wrap or alias after shutdown/reinit. Capability loss discards unclaimed work
at the next pump. Re-enabling does not automatically replay anything.

At 9A-9C there was no trigger adapter. There is still no autonomous dispatch,
persistent storage, power hook, or UI/API route. No existing
main-loop pacing, sleep behavior or tool invocation path changes. Future
deadline-aware integration must respect the existing user-selectable power
saving policy and safe boot. All mutations belong to the owner task, not
interrupts, tool callbacks or event dispatch.

## Trigger policies (9D-9F)

The same fixed manager adds five mutually exclusive trigger types. No new
feature dependency is required. Seconds are bounded to 30 days; elapsed-time
triggers use monotonic microseconds and are independent of UTC corrections.

- **Manual:** the existing explicit absolute-deadline arm API, unchanged.
- **Boot:** the owner calls the one-time start boundary after configuration
  restore; eligible rules are armed for that boundary + two-second startup
  grace + their initial delay. A disabled, removed or edited boot rule does
  not replay later in that boot.
- **Delayed:** one occurrence per enabled activation, with a positive initial
  delay. Activation is at the start boundary or first enabled pump, never
  before the startup grace ends. Disable/re-enable begins a fresh activation.
- **Interval:** same initial scheduling, then one full configured period
  (minimum one second) after the owner observes completion/failure at its
  next pump. No overlap, catch-up burst or queued repeats.
- **Calendar:** one UTC minute of day and a seven-bit weekday mask (Sunday bit
  zero). Only a trusted contemporaneous UTC observation in 2000-2099 can
  establish scheduling. The owner can use the optional Stage 8 Time Service
  status; absent/invalid time leaves calendar rules dormant. No automatic NTP,
  RTC/GNSS, timezone, DST or network dependency.

Calendar evaluates only the newly observed matching minute, and an unclaimed
occurrence expires when that minute ends. Initial acquisition, loss of time,
or corrections outside two-second clock-continuity tolerance discard unclaimed
calendar work; acquisition/correction never triggers the current minute.
A boot-local high-water UTC minute suppresses repeated minutes after clock
rollback (even across rule edits), intentionally skipping until time advances
past that high-water mark. Next matching deadlines are calculated with at most
eight bounded day candidates. No wall-clock alarm or polling task is created.
The owner must supply a fresh time observation at its dispatch boundary;
the monotonic-only pump treats UTC as unavailable. Deadline overflow fails
closed without wraparound or a busy-loop.

The existing explicit owner-task APIs remain the only entry points. The
production boot/restore and main-loop integration follow in 9M-9R; this
increment adds testable trigger policies, not live unattended execution.
Safe boot and global-OFF defaults remain unchanged. The original 9A-9C
budgets stay enforced, not increased for trigger support.

## Validation and budgets

Host tests exercise configuration/schema rejection, full catalog and sparse
enumeration, global/per-rule gates, monotonic deadline errors, coalescing,
claim ownership, stale tokens, disabled and unavailable states, shutdown and
token exhaustion; no tool callback or resource admission may run. Trigger
tests cover startup grace, disabled/late boot rules, initial delays, long
interval execution, reactivation, UTC acquisition/loss, weekday/midnight
rollover, clock jumps/backward corrections, missed minutes and overflow.

Four appended native CI cases build the isolated and local-management coexist
compositions on both targets, with no PSRAM requirement. Independent reference
measurements are from successful Stage 8 full CI run 52475809614. Per-case
incremental ceilings: +8 KiB binary/image and +1.5 KiB linked DIRAM, with
compile-time resident manager size limited to 1536 bytes on 32-bit targets.
These are regression limits, not measured runtime heap consumption. Existing
203 native matrix cases are preserved; Fast CI selects the changed cases along
with the existing smoke baseline. Full regression and physical board tests
remain separate.
