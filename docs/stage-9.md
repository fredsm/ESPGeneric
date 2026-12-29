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
| 9G–9I | Tool Manager bridge, admission, timeout/cancellation and results | Implemented |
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
readiness, add-on policy, and resource ownership. The 9A-9C scheduler alone never executes tools.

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
production boot/restore and main-loop integration follow in 9M-9R; there is
no live unattended dispatch at boot yet.
Safe boot and global-OFF defaults remain unchanged. The original 9A-9C
budgets stay enforced, not increased for trigger support.

## Tool bridge (9G-9I)

The optional manager's owner-task service function pumps trigger state and
either reconciles a previously admitted run or attempts one pending occurrence.
It reuses the Tool Manager's existing reserved background slot and resource
admission/retirement hooks. Eligible descriptors must explicitly opt in to
background execution. The Tool Manager remains the only executor and validates
typed arguments, add-on policy, capability availability, resource ownership,
slot availability and same-tool exclusion. A foreground tool is never
preempted. Unavailable/denied/busy occurrences are skipped once with a recorded
error; an interval waits its normal period instead of repeatedly retrying.

There is no alternate execution engine, resource lease, task, timer or queue.
The future owner dispatcher calls the automation service before the existing
Tool Manager pump (to enforce timeout/cancellation) and again afterwards
(to harvest terminal status before background slot reuse). It combines their
next deadlines; the bridge itself never pumps either tool slot. Each service
call admits at most one occurrence. No existing main-loop behavior changes.

A rule's timeout is 30 seconds by default (0 in the definition), or a finite
configured 1-600 seconds. It starts at admission, covers a waiting tool even
if the tool has no step deadline, and is cooperative: it cannot interrupt a
blocking provider callback. A global/per-rule disable latches cancellation of
the exact owned token even if re-enabled before service. An explicit cancel
uses the automation occurrence token. The bridge requests cancellation using
the associated Tool Manager run token only. An external foreground run or
foreign/reused background token is never cancelled. Shutdown cancels only
its own live run. If private stop or shared lease retirement fails, the
existing Tool Manager retains the slot/resources; automation quarantines
itself, disarms pending work, drops readiness and refuses restart/shutdown.
No implicit cleanup retry or unsafe owner release.

Per rule, one last outcome survives subsequent scheduling until edit/removal:
success with optional scalar result, failed, skipped, cancelled, timeout,
cleanup failure, or lost/replaced token. The record holds the occurrence
token, primary error and separate cleanup error. A partial result on failure
is not published as success. The active status carries the exact tool run
token and monotonic timeout. It is not a history buffer or persistent log.

## Validation and budgets

Host tests exercise configuration/schema rejection, full catalog and sparse
enumeration, global/per-rule gates, monotonic deadline errors, coalescing,
claim ownership, stale tokens, disabled and unavailable states, shutdown and
token exhaustion; no tool callback or resource admission may run. Trigger
tests cover startup grace, disabled/late boot rules, initial delays, long
interval execution, reactivation, UTC acquisition/loss, weekday/midnight
rollover, clock jumps/backward corrections, missed minutes and overflow.
Bridge tests use real Tool Manager callbacks: typed inputs and scalar results,
foreground coexistence, background/same-tool contention, denied admission,
add-on denial, failed start, timeout with no tool deadline, exact cancellation,
gate toggles, readiness loss, foreign slot reuse, event guards, shutdown and
cleanup quarantine. The 9A-9C resident/image regression ceilings remain fixed.

Four appended native CI cases build the isolated and local-management coexist
compositions on both targets, with no PSRAM requirement. Independent reference
measurements are from successful Stage 8 full CI run 52475809614. Per-case
incremental ceilings: +8 KiB binary/image and +1.5 KiB linked DIRAM, with
compile-time resident manager size limited to 1536 bytes on 32-bit targets.
These are regression limits, not measured runtime heap consumption. Existing
203 native matrix cases are preserved; Fast CI selects the changed cases along
with the existing smoke baseline. Full regression and physical board tests
remain separate.
