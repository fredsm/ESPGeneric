# Stage 6 — Tool framework and UI

One tool catalog and Tool Manager, independent of the optional UI Manager
(layout, navigation, input routing, presentation) and optional Add-on Manager.
No separate application hierarchy. Both S3 and P4, including no-PSRAM headless
boards, use the same tool contracts.

## 6A–6C — Tool foundation

- `tool-runtime` is independently selected in either build mode. No preset,
  board, console, display, input, radio, storage or PSRAM dependency is added.
- A single boot-enabled optional lifecycle entry (ID 16, existing IDs 0–15
  unchanged) registers the catalog after the capabilities manager. Safe boot
  skips it; shutdown clears only its own readiness bit.
- The fixed owner namespace expands to 24 IDs (0–23) with 32-bit lifecycle,
  connection and power masks; GPIO/controller masks and storage handle IDs are
  unchanged. Storage handles are already byte-sized, owner-scoped and bounded,
  not indexed by a 16-bit mask. Physical claims remain capped at 32.
- The lifecycle arrays grow by 48 bytes on the target; power and connection
  state grow only by their widened masks and alignment. The Tool Manager has a
  compile-time target bound of 12 bytes and immutable descriptors of at most
  12 bytes each. At most 64 descriptors; IDs are nonzero, stable and unique.
  Categories are metadata only. No copied registry, allocation, task, timer,
  queue, or per-tool runtime object.
- The catalog is a caller-owned immutable array. Validation checks the complete
  array before publishing readiness. Empty catalogs are supported: production
  does not yet register any tools (reference tools arrive in 6S–6U).
- `eg_tools_count/at/find` provide deterministic bounded enumeration;
  `eg_tools_availability` checks current capabilities on demand. Reasons in
  order: runtime unavailable, absent tool ID, missing silicon support, missing
  board declaration, missing compiled provider, inactive dependency, ready.
  Ready is not permission to acquire hardware or a guarantee of admission.
  Logical service requirements (e.g. connectivity rather than native Wi-Fi)
  permit portable tools across providers. No capability query enables a service.
- No automatic tool activation. The initial 6A–6C catalog-only contract and
  conservative sleep policy are superseded by the 6D–6F execution contract below.

### Verification

Host tests exercise empty and populated catalogs, malformed/duplicate IDs,
unknown capability bits, dynamic availability, safe boot, shutdown, C++
linkage, high-bit owner claims, lifecycle dependency retention, radio ownership
and power locks. Both targets gain a headless f4r0 CI case with component/ELF
isolation and initial gates relative to the measured Stage 0 minimal baseline:
+16 KiB image/bin, +1 KiB DIRAM. Existing gates remain unchanged; actual native
measurements and any gate calibration must be tracked from CI, not estimated.

## 6D–6F — Cooperative execution and scoped services

- One foreground slot and one optional caller-owned background slot; the
  firmware binds both for tool-enabled builds (owner IDs 16 and 17, with 17
  reserved, not a second lifecycle manager). No per-tool task, event queue,
  timer object or allocation. Context/descriptor/slot target bounds: 80/24/32
  bytes respectively, excluding caller-provided tool state.
- Descriptor callbacks start, step and stop on the existing owner task.
  Launch, cancellation, wake and pump are explicit, guarded against reentry
  and event-dispatch mutation. Completion, cancellation, operational error
  and failed cleanup have distinct statuses. Stop is called once after every
  attempted start; operation and cleanup errors are retained separately.
- Normally every required capability must be ready. Only an explicit
  `may_be_inactive` subset permits a tool to bring up a compiled dependency;
  no implicit peripheral/radio activation. Loss of a required-ready bit
  retires the affected tool at the next pump. Metadata-only entries remain
  valid but non-executable. A tool must explicitly opt into background use.
- Absolute monotonic uptime deadlines; at most one due step per slot per
  pump. An immediate/overdue reschedule is deferred by at least 1 ms;
  overflow and clock regressions fail closed. NO_DEADLINE means explicit
  owner-task wake, not polling. The existing event bus remains authoritative;
  callers pump after relevant events and wait until earliest due or wake.
  Stage 6G supplies invocation/console dispatch; no tool can auto-launch yet,
  so the existing boot-only idle path remains unchanged for idle firmware.
- Distinct scoped owner tags reuse existing power requests, connection
  requests and file/directory handles. The composition-local adapter checks
  for stale leases before admission, then after confirmed private stop closes
  that owner's storage handles, releases that owner's connections and finally
  releases that owner's power locks. No unmount, global radio mode change,
  forced claim release, or unrelated owner revocation. Private drivers must
  release their physical claims themselves. A failed cleanup quarantines
  the slot without implicit retry or owner reuse, and retains dependencies.
- Optional lifecycle peers order and protect selected power, connectivity,
  network and storage managers during cleanup, without blocking the Tool
  Manager because an unrelated peer failed initialization. Existing
  required-dependency behavior is unchanged.
- No active or quarantined tools may enter explicit sleep or automatic light
  sleep. Empty or fully retired runtime restores the original Power Saving
  ON/OFF policy (and existing independent peer guards). Actual accepted tool
  steps and terminal transitions mark existing power activity without polling.
  No implicit deep
  sleep, no new setting. Future sleep-qualified in-flight tools require a
  separately reviewed policy; no unknown asynchronous work is assumed idle.
- Native no-PSRAM headless CI on both targets adds a combined tool + storage +
  connectivity + power composition. Its initial gate references the measured
  standalone native power composition (image/bin +16 KiB, DIRAM +1 KiB).
  The 6A–6C headless measurements from green run 66 are recorded, and the
  existing headless gate stays unchanged.

## 6G-6I - Headless invocation, serial adapter and results

- Any trusted owner-task frontend uses the same typed request API, independent
  of display/serial. Up to two positional arguments (bool, signed/unsigned
  32-bit integer, printable text up to 48 bytes); the immutable callback
  schema declares exact types. Argument memory is borrowed only during start.
  Existing zero-argument ID entry point remains available.
- Every accepted run receives a nonzero monotonic boot-local token, even when
  start or cleanup fails. Query/cancel/wake by token cannot accidentally target
  a subsequent run of the same tool; exhaustion fails closed. Each slot retains
  only its latest run and scalar result (bool/i32/u32), plus independent
  operational/cleanup errors. An omitted result preserves the last valid result;
  invalid results fail the tool. No result history, allocation, JSON or copied
  strings. Tokens survive runtime shutdown/reinitialization but not reboot.
- Optional `tool-console` depends on `serial-console` and `tool-runtime`.
  It uses the existing 64-byte line parser and primary SDK UART/USB Serial/JTAG
  transport. No extra RX buffer, worker task, timer, display or PSRAM.
  Commands: `tools`, `tool start <id> [args]`, `tool bg <id> [args]`,
  `tool status [run]`, `tool cancel <run>`, `tool wake <run>`.
  Decimal scalar arguments are checked for overflow; bool is 0/1, text is one
  printable token without spaces (programmatic requests may include spaces).
  Availability, state and result type use the public enum values; status is
  on demand. The console does not retain or print argument text.
- Cooperative transport pumps at owner-task read boundaries, even during
  continuous RX, and waits until the next deadline (rounded up to an RTOS tick).
  No deadline means indefinite blocking; explicit serial wake is supported.
  Future asynchronous frontends must supply an owner-task wake mechanism.
  Exit/RX error cancels only runs launched by this session; failed cleanup
  remains quarantined. Safe boot retains the original recovery console with
  tools unavailable. Without tool-console the native console stays unchanged.
- Production catalog remains intentionally empty until reference tools.
  Headless integrations without serial call invoke/pump/query directly; there
  is no auto-launch or implicit hardware activation.
- Target runtime/descriptor/slot bounds now 96/24/40 bytes, with at most 2 slots.
  Optional console adds only two run tokens and existing owner-task stack
  locals. Native f4r0 S3/P4 tool-console gates reference the measured Stage 0
  configurable composition (+16 KiB image/bin, +2 KiB DIRAM). Earlier gates
  remain unchanged. Host tests cover overflow, stale tokens, argument validation,
  deadline waits, result errors, reuse and session-scoped cancellation.

## 6J-6L - Optional UI Manager, navigation and layout

- Select `ui-manager` only if needed; it requires `display` and
  `tool-runtime` and no input, renderer, serial, PSRAM or concrete provider.
  No preset changes. Headless tool-only builds contain no UI code or context.
  An explicitly selected UI on a board with no display provider registers
  inertly without setting EG_CAP_UI; tools and recovery console remain usable.
- One optional lifecycle manager (ID 18), depending on display and tools and
  ordered after presentation-power when selected. Safe boot skips it. Its
  readiness bit means logical UI availability, independent of the display's
  active bit. No display/touch/backlight startup, pixel writes, timer, queue,
  task, resource claim or framebuffer. Shutdown clears only UI state.
- Home is the immutable tool catalog (including unavailable/metadata-only
  tools); a logical tool view is identified by its stable tool ID. The fixed
  six-entry back stack retains previous tool views, drops only the oldest on
  overflow, pops to an existing route instead of duplicating it, and falls
  back to Home. Home/back/open never launch, cancel or preempt tools. Home
  preserves the current catalog page; no catalog or descriptor copy.
- Adaptive row-major grids use provider-reported logical dimensions, not
  display transport, physical inches, orientation assumptions or PSRAM.
  Adaptive tiles target 80x64 pixels (up to 4x4, 6 columns on >=640-pixel-wide
  panels); explicit 1..6 rows/columns include the Callisto-style 2x2, 3x2,
  3x3, 4x3 and 4x4 choices. A four-pixel margin/gap is used when both axes are
  at least 24 pixels, otherwise no padding. Invalid/degenerate geometries
  fail without changing state. Remainders are distributed across cells;
  bounds and hit tests reject gaps and off-screen coordinates. Pages derive
  from the catalog count; changing grid preserves the old page's first item.
  Empty catalogs expose one empty Home page.
- Explicit UI launch uses the existing typed invocation contract and only
  targets the selected foreground tool while the display is active. The
  latest matching foreground result can be queried without copying payloads;
  background execution and other frontends remain independent. Tool/provider
  callbacks and event dispatch cannot mutate navigation or launch a tool.
  Navigation can be prepared while the panel is suspended; launch cannot.
- The entire UI context has a 32-byte target bound. No copied layout arrays,
  tool-specific UI state or result buffers. Existing supported coordinated
  sleep compositions remain eligible: this logical UI owns no active hardware
  or scheduled work (actual tool and presentation guards remain authoritative).
  Rendering, physical input routing, refresh scheduling and persisted layout
  preferences arrive in later groups; no boot-time UI drawing yet.
- Native S3/P4 CI adds both f4r0 inert UI and f4r0 synthetic QSPI LCD UI
  compositions. Initial gates use measured Stage 5 display/QSPI reference
  builds (+12 KiB image/bin, +1 KiB DIRAM); all prior gates stay unchanged.
  Host tests cover tiny, portrait, landscape, 800x480, and UINT16_MAX geometry,
  gaps, pagination, history overflow, safe boot, typed launch, reentry,
  inactive/no-display operation and independent cleanup.

## 6M-6O - Unified optional UI input routing

- Select `ui-input` only for UI routing. It depends on `ui-manager` and
  `input`; independently select existing `input-buttons`, `input-rotary`
  and/or `input-gestures` plus a board-appropriate touch controller as needed.
  No preset, driver, hardware ownership, task, timer or event queue changes.
  Router registration belongs to the UI Manager (not a new lifecycle manager),
  ordered after input when selected. If input initialization fails, logical
  UI remains usable. Safe boot skips optional routing. Without UI/input routing
  selected, headless execution and the original normalized input queue are unchanged.
- An explicit active UI session owns the existing eight-event queue's consumer
  role. Start requires an active display and empty queue. Registration does not
  power up providers, sample hardware or start the session. The existing owner
  task calls bounded pump with a budget; events created by a callback are deferred
  to the next call. Stop before display suspend/session handoff. A detected inactive
  display deactivates routing without consuming queued input. Headless/no-provider
  compositions never drain the queue. The rendering/owner-loop integration in
  6P-6R will explicitly start/poll/stop selected providers and the router.
- Default immutable logical keymap: code 1 Select, 2 Back, 3 Home, 4 Previous,
  5 Next; a composition can supply different unique positive codes or zero
  to disable a mapping. Unselected builds retain arbitrary raw board codes.
  Short actions execute on matching release, independent per button/encoder/
  virtual source; long Back or Home goes directly Home, suppressing the later
  short release. No new debounce, repeat or hold timers. Encoder steps and
  Previous/Next move clamped focus across populated catalog cells/pages.
  Select opens the focused tool view, never invokes execution implicitly.
- Touch uses the existing normalized coordinates and gesture classifier.
  A tap on Home opens only when the contact began and ended in the same
  populated cell. Gaps, empty cells, canceled contacts and unmatched gesture
  edges never activate tools. Home swipes left/right page forward/back;
  swipe up is global Home. Tool views receive other completed gestures,
  rotation, unclaimed raw keys and mapped Select/Previous/Next short or long
  completions via one optional owner-task view sink. No partial touch edges
  are delivered before a global gesture is recognized. Back/Home remain global.
  No tool-specific input buffer or callback array; rendering and actual
  view-specific controls arrive in later groups.
- UI route/page/layout revision invalidates pending contact and key latches;
  external changes conservatively discard the queue snapshot already pending
  at the next routing boundary (within the requested budget), rather than
  applying stale actions to a new view. Explicit session handoff leaves the
  raw queue untouched and requires it to be drained before a new session.
  Sink error is reported without replaying consumed commands; other pending
  events remain available. No callback can reenter mutating router APIs.
- UI context remains bounded at 32 bytes; the optional routing context is
  bounded at 48 bytes on target, with no copied event queue or heap. No
  automatic tool launch, panel activation, provider polling, or settings
  schema change. Existing conservative sleep selection for input compositions
  is unchanged; tool execution and hardware lifecycle remain independent.
- Native S3/P4 f4r0 CI adds providerless routing and a synthetic 800x480 QSPI
  LCD + capacitive touch + four buttons + encoder composition. Synthetic
  routing is never packaged as flashable firmware. Providerless gates reference
  the measured 6J-6L UI builds (+8 KiB image/bin, +1 KiB DIRAM); full fixtures
  reference measured Stage 5 combined-input builds, allowing the existing QSPI
  display/tool/UI stack separately (+48/60 KiB image/bin and +4/6 KiB DIRAM for
  S3/P4). Prior gates are unchanged. Tests cover focus extremes, long/short
  arbitration, real gesture provider output, global-vs-view dispatch, stale
  queue, no-provider/suspended display, reentry, sink failures and custom maps.

## 6P-6R - Responsive UI rendering and redraw

- Select `ui-render` explicitly. It requires the existing UI Manager and
  basic renderer; no display hardware, input, PSRAM, networking or settings
  dependency is selected automatically. No provider means no session or writes.
  Existing presets and headless tool-only builds remain unchanged.
- A shared opaque panel/label primitive paints RGB565, RGB888 or row-packed
  MONO1 with centered bitmap text, integer 1-4x scale, and whole-character
  clipping. Home uses the exact existing adaptive grid/hit geometry, including
  80x160 and 800x480. Tool views display the name, readiness/run state and
  scalar completion result; empty catalogs show NO TOOLS. Focus is visually
  distinct. Navigation never implicitly executes or cancels tools. Tool-specific
  actions and concrete reference tools remain for subsequent groups.
- No widget tree, frame cache, framebuffer, allocation, new task or timer.
  Target renderer state is capped at 64 bytes; caller scratch is 512 bytes
  (on the existing owner stack). Each step writes at most 16 packets of at
  most 512 bytes. Initial frame, route/page/grid changes and explicit new
  presentation sessions invalidate the screen. Focus changes invalidate only
  old/new tiles; readiness changes affect dependent tiles; foreground state
  changes repaint the status region. Idle calls produce zero writes, and
  tool deadline changes alone do not invalidate the frame. Route changes
  mid-frame restart at the new route. Display errors stop the session;
  explicit invalidate is required after an unobserved stop/start.
- For an explicitly selected UI renderer on a configured board, the existing
  app_main owner starts the display, draws the initial frame, then starts the
  selected input router/providers. Presentation-power compositions use its
  dark resume and reveal only after the first frame. The owner samples
  physical input at cooperative tick boundaries, pumps bounded input/tool
  work and yields between render batches. Fast rotary transitions still depend
  on sampling cadence. Display-only static sessions block until a deadline or
  owner notification. On exit, stop routing, discard only its owned queue
  events, cancel gesture state, close providers and suspend presentation.
  No autonomous screen-timeout/wake policy is added without a defined input
  wake path. Safe boot and existing serial console retain priority; a
  simultaneous serial/UI frontend is not activated by this stage.
- S3/P4 CI includes providerless renderer, synthetic 800x480 QSPI with touch,
  buttons and rotary (no PSRAM), and existing RGB/DSI touch/backlight scanout
  fixtures. Synthetic builds are not packaged. New gates reference measured
  6J-6L UI and 6M-6O full-input/presentation builds (+16 KiB image/bin,
  +1 KiB static DIRAM for providerless/QSPI, +24 KiB/+2 KiB for scanout).
  Existing gates remain unchanged. Host tests cover odd/tiny displays, all
  three formats, empty and providerless catalogs, bounded steps, zero idle
  writes, focus/status-only redraw, route changes mid-frame and display faults.

## 6S-6U - Add-ons, preferences and reference tools

- The independently selectable `addon-manager` requires only the existing
  Tool Manager. Add-ons are compile-time bundles of immutable tool IDs, not a
  plugin loader, dynamic binary, new task, or separate application hierarchy.
  Up to 32 stable add-on IDs (0-31) map to a persistent bitmask. Each tool
  belongs to at most one bundle; ungrouped tools remain independent. The
  manager validates member IDs and duplicate group/member associations once,
  borrows catalog and preferences, and is capped at 16 bytes of target context.
- The optional Tool Manager binding checks add-on policy in the common
  availability/admission path, returning the appended DISABLED availability
  reason (existing enum values unchanged). Both frontends and direct typed
  invocation use the same gate. Disabling an active or cleanup-quarantined
  member is refused; it never preempts, forcibly frees resources or retries
  cleanup. Disabled entries remain in the immutable catalog for diagnostics,
  and the renderer refreshes availability on policy changes. No per-tool
  runtime state or new capability/owner namespace.
- `toolprefs` is a separate 12-byte, versioned record in the existing
  settings partition. It contains a disabled-add-on mask (uncompiled bits
  preserved) and two layout axes (0/0 adaptive or 1..6 each). The core
  configuration schema and presentation settings are unchanged. Defaults
  enable compiled add-ons and use adaptive layout; no boot-time writes.
  Incompatible, invalid or unavailable records are read-only, not erased or
  migrated automatically. Grid preferences that cannot fit a particular
  board fall back to adaptive without rewriting the stored value.
- `reference-tools` selects the add-on manager and supplies three small,
  immutable tools, no per-tool context, hardware claim or allocation:
  Diagnostics (add-on ID 0): Uptime seconds (tool 1, saturating uint32) and
  Free internal heap bytes (tool 2); Utilities (add-on ID 1): Wait
  milliseconds (tool 3, one uint32 argument 1-60000, background-capable,
  cooperative deadline or explicit wake, no blocking delay). All invocation
  remains explicit; no boot-time run, telemetry, automatic connectivity,
  display or PSRAM requirement. Without reference-tools production catalog
  remains empty.
- With `tool-console` selected as well, use `addons`, `addon enable <id>`,
  `addon disable <id>`, `prefs show`, `prefs grid <cols> <rows>`,
  `prefs save`. Toggles apply in RAM immediately; grid applies on next UI
  boot after save; explicit save skips unchanged records. Save failure
  does not silently roll back RAM choices. Existing serial recovery/safe
  boot is preserved; no new RX buffer. Examples:
  `tool start 1`, `tool start 2`, `tool bg 3 1000`.
- With reference-tools plus ui-render and ui-input, eligible zero-argument
  tools show an explicit Run control on the detail view (touch tap or
  mapped Select release). Opening a tile is never execution. Ignore input
  until the current action is fully painted and still eligible; do not
  launch twice before the next status update. Typed argument tools remain
  accessible through headless/typed invocation, with no keyboard added.
  Disabled and busy/quarantined tools cannot launch. The action is optional
  and preserves the two-region layout and input behavior of other builds.
- Native S3/P4 f4r0 CI includes reference-tools without serial/display, reference
  console and reference UI on the existing synthetic 800x480 QSPI/input board.
  New measured-baseline gates allow +16 KiB image/bin and +1 KiB static DIRAM;
  previous gates are unchanged. Host tests cover ID/membership validation,
  disabled admission, active and quarantined refusal, unknown mask bits,
  NVS missing/corrupt/future records, commit failure/unchanged writes,
  console overflow/trailing input, scalar results, cooperative wait,
  action eligibility and policy redraw.

## 6V-6X � Validation and closure

- Revoked mandatory readiness or admission policy makes a waiting run immediately
  due for error cleanup, even without a scheduled deadline. Other runs remain
  independent; cleanup faults retain quarantine. Background storage must be
  logically zeroed before binding.
- View transitions discard already queued input belonging to the old view
  across pump budgets. UI-session teardown releases controls it actually
  started, including providers that became inactive on a sample failure.
  It cancels only its own still-running reference invocation. Gesture fault
  cancellation drains pending queue pressure before teardown.
- Narrow displays preserve the scalar result digits when the completion prefix
  cannot fit. Disabled action labels follow the same policy as admission.
- All 26 existing Stage 6 native configurations retain their original budgets
  and gain a measured regression fence: at most 4096 additional image/bin bytes
  and 512 static DIRAM bytes versus CI run 52359818365 (commit
  d11bbb751767f1547f6d15604adde5e399d7eb1f), or the previous limit if tighter.
  The four new integration builds combine reference tools and headless serial
  with shared services (f4r0, no PSRAM), or reference tools and touch UI with
  native scanout/presentation power (S3 RGB, P4 DSI). Their initial ceilings
  are derived from the closest measured service/scanout compositions, allowing
  40 KiB flash and 6 KiB static DIRAM or 8 KiB flash and 1 KiB DIRAM respectively.
  These are static linked measurements, not runtime free-heap measurements.
- No additional task, periodic background work, framework heap allocation or
  full UI framebuffer is introduced. Existing bounded context assertions,
  owner slots, queue sizes and packet scratch remain in force. Native RGB/DSI
  scanout retains its existing PSRAM policy. Headless builds do not select UI
  or display drivers. Serial retains explicit precedence when selected.
- Scope ends at static compiled add-ons and explicit invocation. Remote
  invocation, automation, dynamic loading and typed UI input remain future
  work. Physical board tests (including real panel timing, wake behavior and
  runtime heap high-water marks) are separate from native compilation and
  host regression tests.

## Completed groups

| Group | Scope |
| --- | --- |
| 6A–6C | Tool Manager, immutable catalog, availability |
| 6D–6F | Tool execution, cooperative lifecycle, scoped service leases and power coordination |
| 6G–6I | Typed invocation, headless console and result reporting |
| 6J–6L | Optional UI Manager, navigation and layout |
| 6M–6O | Unified input, physical controls and gestures |
| 6P–6R | Lightweight UI components, responsive layout and redraw |
| 6S–6U | Add-on Manager, preferences, reference tools and diagnostics |
| 6V–6X | Edge cases, resource budgets and closure |

No physical hardware qualification is claimed.
