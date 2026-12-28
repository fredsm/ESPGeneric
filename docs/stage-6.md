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
- No dispatcher or tool activation yet. The pre-existing power sleep
  composition allowlist remains fail-closed when the new runtime is selected;
  execution-aware coordination is added in 6D–6F. Existing compositions keep
  their prior sleep policy.

### Verification

Host tests exercise empty and populated catalogs, malformed/duplicate IDs,
unknown capability bits, dynamic availability, safe boot, shutdown, C++
linkage, high-bit owner claims, lifecycle dependency retention, radio ownership
and power locks. Both targets gain a headless f4r0 CI case with component/ELF
isolation and initial gates relative to the measured Stage 0 minimal baseline:
+16 KiB image/bin, +1 KiB DIRAM. Existing gates remain unchanged; actual native
measurements and any gate calibration must be tracked from CI, not estimated.

## Planned groups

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
