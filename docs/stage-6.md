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
