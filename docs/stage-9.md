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
| 9J–9L | Event triggers and bounded conditions | Implemented |
| 9M–9O | Versioned persistent configuration and restore | Implemented |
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
power hook, or UI/API route. No existing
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
The optional owner dispatcher calls the automation service before the existing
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

## Event triggers and conditions (9J-9L)

Rules may now select a single declared Event Manager type: manager state,
boot complete, storage volume, connection state, network interface or power
policy. Source and detail can be exact or wildcard (255); an optional signed
32-bit value comparison supports any, equal, not equal, less/greater and
inclusive bounds. Payload meanings are the existing provider contracts; no
new sensor, display, network or other hardware is required. An event that
occurs before the explicit automation start boundary is not replayed (use
the boot trigger for boot execution).

A rule can require a mask of existing capability readiness bits (all must be
ready). This applies to every trigger at tool admission, and additionally
at event delivery and latch consumption for event rules. An otherwise due
occurrence denied at admission records a skipped result and does not poll
for the condition. Configuration rejects unknown capability bits, unknown
event types/comparisons and non-event rules with event filter fields.

The first configured event rule reserves one of the existing four Event
Manager subscriber slots. Additional rules share it; removal/replacement
of the last releases it, as does normal shutdown. A missing bus or exhausted
subscriber table rejects event configuration without modifying catalog
membership. No subscriber is used in compositions without event rules.
Global/per-rule enablement, explicit start and manager readiness are required
for delivery. The callback inspects at most eight definitions and sets one
bit per matching rule; only its own FIFO-boundary counter and latch mutate.
It never invokes a tool, acquires resources, schedules a timer, changes bus
subscriptions, or posts another event.

The owner pump consumes latched bits and sets the existing monotonic
deadline, with optional initial delay and startup-grace protection. Events
while armed, pending or claimed coalesce/drop rather than queue another
occurrence. After settling an event occurrence, the same slot retains a
cooldown deadline internally (1 second default; configurable in seconds
up to 30 days). A subsequent event consumed before that deadline is dropped,
not retried. Timing uses owner observation, not an event timestamp: the
original bus has no timestamp. Events already queued before rule edit,
enable/start or completion are ignored for that rule via a bounded FIFO
count; disabling discards the latch and unclaimed occurrence. A dropped bus
event remains dropped (the existing Event Manager's overflow counter
continues to report it); no replay or secondary queue is introduced.

The existing Tool Manager's exact ownership, background eligibility,
timeout, availability and resource admission checks remain mandatory.
Event-driven conditions act as admission guards, not permission to start
unavailable providers or to cancel a running tool when a condition changes.
No production dispatch loop change or additional task, timer, queue,
mandatory provider or polling is introduced here.

## Persistent definitions (9M-9O)

Select the independent `automation-persistence` feature to restore/save the
same manager's definitions and global enablement. The RAM-only `automation`
feature and minimal firmware remain unchanged. The existing eg_config
component owns all NVS access through the existing 12 KiB settings partition;
the automation record uses namespace `automation`, key `rules`. No partition
change, filesystem/SD prerequisite, or long-lived NVS handle.

Schema v1 is a canonical, stable-ID-sorted, little-endian variable-length
record: 12-byte header (magic, version, global enablement, count, reserved
bytes and CRC32), then 115 bytes per definition, at most 932 bytes total.
Rules include trigger, initial delay/interval/cooldown, calendar and event
filters, readiness condition, timeout, tool ID, typed arguments, text/name
and enablement. Unused name/text bytes are zeroed; only referenced text is
stored. Native struct padding, pointers, active execution/tokens/results,
pending events, timestamps, deadlines and cooldown runtime never persist.
CRC32 detects accidental corruption, not malicious tampering; NVS is local
configuration, not a secret vault.

Normal boot restore runs after Tool Manager availability, into an empty,
disabled, unstarted manager. Definitions are checked against the current
tool schema and trigger limits; duplicate IDs, invalid canonical fields,
unknown versions, missing tools, unavailable bus slots, wrong NVS type/length
and read/cleanup failures leave automation disabled without modifying flash.
Partial restoration rolls back all definitions/subscriptions. Safe boot
skips optional lifecycle initialization entirely; the store also explicitly
blocks load/save when core settings indicate safe boot or invalid state.
Restoring an enabled flag does not start any schedule, run any tool or
initialize any additional network/sensor provider. Owner dispatch and the
two-second startup grace are integrated in 9P-9R.

Saving is an explicit owner operation, blocked during active execution,
quarantine or unsafe core state. It rereads the saved record, checks loaded
version/size/checksum, compares canonical bytes and writes/commits only when
definitions or enablement differ. Unknown, corrupt or externally changed
records are not overwritten; IO/commit/cleanup failure blocks further writes
until a successful reload at an inert boundary. No implicit migration, erase,
format, retry, save-on-boot, periodic save or per-run write.
Local management configuration and explicit save commands are available in 9S-9U.

No second resident ruleset or retained wire buffer: store metadata is at most
16 bytes. Each explicit load/save uses a single temporary <=932-byte record
and bounded per-rule scratch on the owner stack. NVS SDK transient heap/stack
usage is separate from the linked-memory budget and needs physical board
qualification. Four new native cases isolate the persistence feature and
local-management coexistence on both targets; measured 9J-9L CI reference
52566408194 anchors independent +4 KiB firmware/image and +64 bytes linked
DIRAM ceilings. The original automation-only ceilings remain unchanged.

## 9P-9R — power coordination, cooperative dispatch, wake scheduling

Select `automation-dispatch` explicitly to run schedules in the existing
application owner task. It depends on automation only; persistence, power,
clock, display and console are independently optional. Start once after
normal boot, following inert restoration; safe/degraded boot never starts
unattended work. The existing two-second grace and per-rule initial delay
remain in effect. The owner drains bounded event batches, services automation
before pumping due tools (timeout/cancellation wins), reconciles a completed
owned token after pumping, and admits at most one occurrence per cycle.
No additional task, native timer, heap allocation, queue, power lock, or
resident dispatcher context. Foreground and other background tools remain
under the existing Tool Manager rules.

Headless operation blocks on the earliest monotonic tool/automation deadline
or owner notification, indefinitely when there is no work. UI rendering
retains its own redraw/input pacing; serial and panel paths use existing
cooperative wait hooks. Calendar time is sampled from the optional trusted
Time Service during owner cycles; invalid/unavailable UTC does not arm
calendar triggers. Console or UI faults disable unattended dispatch and
settle only its owned run. Serial exit can continue headless execution.

Power Saving remains the single user switch. Only an explicitly coordinated
headless composition may enter automatic light sleep, at the existing idle
threshold and with the earliest scheduler/tool/SDK timer deadline passed to
Power Manager. Existing wake margin, minimum duration, maximum sleep window,
resource/peer guards and error cleanup remain authoritative. Active claims,
tool runs, pending events, quarantine, readiness loss and due work inhibit
sleep. A future armed deadline is allowed only inside the synchronous
automatic idle boundary; explicit light/deep sleep cannot bypass an enabled
automation catalog. No automatic deep sleep. Serial, active UI and other
uncoordinated compositions remain excluded. No sleep retries after a native
error. Physical wake latency and consumption are not proven by linked-size CI.

Eight added native cases exercise dispatch with persisted headless rules,
local management/tool console, power, and fixture UI on S3 and P4. Previous
cases and budgets are unchanged. Independent prior CI measurements bound
dispatcher-only linked growth to +6 KiB flash/image and +128 bytes DIRAM;
combined power and UI cases allow the additional selected modules, anchored
to measured power or UI baselines. These limits do not measure stack high-water
or actual sleep current. Full regression retains every historical case.

## 9S-9U - local management and reference automations

Select `automation-management` for the existing management catalog and owner
dispatcher. No storage, display, serial console, network, PSRAM or reference
tool dependency. A separate `automation-reference` selection adds three
reviewed wait-tool templates (manual, boot and 60-second interval), each
installed individually **disabled**, with a caller-selected nonzero ID.
Existing definitions cannot be overwritten by a template. No auto-install,
auto-enable, auto-save or tool side effect occurs during installation.
A boot template configured during a running boot can fire only on the next
normal boot if explicitly enabled and persisted.

The local-only automation group is read-enabled by default. Trusted owner
callers must explicitly grant its write group. The physical serial adapter
temporarily grants it for one synchronous request and restores prior policy;
the stored remote credential group mask remains 0xff, so neither the HTTP
API nor panel can acquire automation privileges. Do not expose unattended
automation control through existing remote tool/config grants. There is no
new network endpoint or graphical editor; future UI frontends may call the
same typed local interface. Safe/degraded boot cannot mutate automation via
these handlers because the dispatcher has not started. Quarantined read
status remains available for diagnostics.

| Operation ID | Request | Response |
| --- | --- | --- |
| 14 automation-read | selector u8, ID u16 LE | list, metadata, text or status |
| 15 automation-put | 64-byte metadata | empty on success |
| 16 automation-text | ID u16 LE, 49-byte text buffer | empty on success |
| 17 automation-command | action u8, ID u16 LE, value u32 LE | empty on success |
| 18 automation-save | empty; only with persistence selected | save result u8 |
| 19 automation-reference | ID u16 LE, template u8 (0 manual, 1 boot, 2 interval) | empty on success |

Read selectors 0 list (ID=0), 1 metadata, 2 referenced text, 3 status.
List: global enable, started, quarantine, count, then LE16 IDs.
Metadata offsets: ID 0, tool ID 2, timeout seconds 4, UTC minute 6,
trigger 8, enable 9, argument count 10, weekdays 11, event type/source/detail/op
12-15, initial delay 16, interval 20, readiness mask 24, signed event value
28, two LE32 argument values/offsets 32 and 36, NUL-terminated name 40-63.
Argument types derive from the selected background-eligible tool schema.
Put requires enable byte zero and an existing disabled rule (if any); text
updates also require a disabled rule. Both use existing transactional rule
validation. No partial write can start an occurrence. For text rules,
configure valid offsets (zero/empty initially), update the shared text buffer,
then deliberately enable. Command actions: 0 global gate (ID=0, value 0/1),
1 rule gate (ID, value 0/1), 2 remove (ID, value 0), 3 manual arm (ID,
delay seconds), 4 cancel (ID=0, exact automation token). Status offsets:
state/gates/quarantine 0-3, due 4, token 12, error 16, tool token 20,
timeout 24, last outcome/type/value 32/33/34, last token/error/cleanup 38/42/46.
All multibyte fields are little-endian. No runtime checkpoint saves.

Physical serial commands (only when serial console is selected):
`auto help`, `auto list`, `auto status ID`, `auto rule ID`, `auto text ID`,
`auto on/off` (use `auto on` or `auto off`), `auto enable ID`,
`auto disable ID`, `auto run ID`, `auto cancel TOKEN`, `auto remove ID`,
`auto save` (optional persistence), `auto ref ID TYPE` (optional reference),
`auto add ID TOOL TRIGGER DELAY PERIOD [ARG0] [ARG1]` for numeric
manual/boot/delayed/interval definitions (triggers 0-3 respectively).
The full typed local metadata API covers UTC/calendar, event conditions, and
text arguments. Console reads return bounded hexadecimal payloads.

CI 52575494946 found only the two dispatch UI cases over their linked DIRAM
limits (16 bytes S3, 128 bytes P4). Removing redundant slot token/error
fields and reordering existing fields reduces the 32-bit Automation Manager
resident ceiling from 1536 to 1360 bytes with unchanged configuration wire,
terminal result and exact-token semantics. The original UI limits remain
unchanged and both cases are explicitly selected for retest. New cases
exercise the management-only, serial-only, tool-console coexistence and
display UI compositions on both targets. All existing native tests remain.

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
cleanup quarantine. Event tests exercise subscriber saturation and release,
filter/condition validation, signed comparison, wildcard matching, startup
gate, FIFO boundaries, overflow, burst coalescing, grace/delay/cooldown,
disabling/editing, running-tool feedback suppression and condition loss
before admission. Persistence tests exercise full catalog round-trip,
canonical byte encoding, no boot execution or runtime serialization, safe
boot, unsupported schemas, corruption, duplicate/missing tools, subscriber
saturation, wrong type/length, read/init/deinit/commit failures, stale record
protection, unchanged saves and explicit empty record. The 9A-9C resident/image
regression ceilings remain fixed.

Four appended native CI cases build the isolated and local-management coexist
compositions on both targets, with no PSRAM requirement. Independent reference
measurements are from successful Stage 8 full CI run 52475809614. Per-case
incremental ceilings: +8 KiB binary/image and +1.5 KiB linked DIRAM, with
compile-time resident manager size limited to 1536 bytes on 32-bit targets.
These are regression limits, not measured runtime heap consumption. Existing
203 native matrix cases are preserved; Fast CI selects the changed cases along
with the existing smoke baseline. Full regression and physical board tests
remain separate.


## Closure (9V-9X)

- **9V — Edge cases:** trusted local manual arms wait until normal-boot
  startup grace has elapsed, then apply their requested delay. Direct
  foundation-only scheduling retains its explicit-deadline contract.
  Retained rules zero unused text bytes, preserving validated argument
  offsets and NUL terminators. Rejected edits leave the existing rule
  unchanged. Remote automation permission remains unavailable.
- **9W — Memory and optional composition:** no new resident manager,
  task, timer, queue, PSRAM requirement or persistence format. The 32-bit
  Automation Manager ceiling stays at 1360 bytes. Stage 9 adds independent
  measured fences of +2048 bytes binary/image and +128 bytes linked DIRAM
  to 22 successful S3/P4 measurements, intersected with every original
  case limit. Per-case run IDs are recorded in the budget catalog;
  measurements originate from runs 52566408194, 52572484596, 52575494946
  and 52579041462. The two management-serial cases retain their existing
  independent limits pending their first successful size verification.
- **9X — CI and compatibility:** run 52579041462 passed board validation
  and 24 of 26 selected native builds. The two management-serial builds
  failed ELF verification because the automation owner legitimately links
  the cooperative serial console without tool-console or web-panel.
  Correct only that symbol expectation; physical panel-specific symbols
  still require the panel. The exact verifier change and measured fence
  select affected automation cases in Fast CI, while arbitrary verifier
  edits still require full CI. All 227 native cases and the ten standard
  Fast CI smoke cases are retained. No native hardware claim is made:
  runtime heap/stack high-water marks, physical wake and onboard
  peripherals require board qualification.

No automation runs by default. Optional features remain independently
selectable on supported headless and display boards; network, serial, UI,
persistence, clock and sleep providers are not made mandatory. Existing
power-coordination exclusions for serial, network and display compositions
remain conservative. Full native regression remains available separately
for release qualification.
