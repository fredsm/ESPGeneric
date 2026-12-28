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

## Planned groups

| Group | Scope |
| --- | --- |
| 6A–6C | Tool Manager, immutable catalog, availability |
| 6D–6F | Implemented: tool execution, cooperative lifecycle, scoped service leases and power coordination |
| 6G–6I | Typed invocation, headless console and result reporting |
| 6J–6L | Optional UI Manager, navigation and layout |
| 6M–6O | Unified input, physical controls and gestures |
| 6P–6R | Lightweight UI components, responsive layout and redraw |
| 6S–6U | Add-on Manager, preferences, reference tools and diagnostics |
| 6V–6X | Edge cases, resource budgets and closure |

No physical hardware qualification is claimed.
