# Stage 11 - Firmware configuration and universal keyboard framework

## 11A-11C - Named firmware configuration catalog

- `profiles/firmware-configurations.json` is a nonempty array of exact
  standalone build profile objects. Each entry has a unique slug `id`;
  the existing v1 profile accepts the optional ID, retaining compatibility
  with every older unnamed profile. The catalog schema references the
  shared object schema, and the same Python resolver verifies each entry.
- The board profile remains exclusively a hardware definition. No new
  board properties, SDK defaults, native dependencies or runtime state.
  The initial catalog contains minimal and diagnostics examples for both
  targets, using existing public generic profiles (unverified routing).
- `--list-configurations` and `--configuration ID` select named profiles.
  The interactive menu offers custom (default) or catalog selection.
  Ambiguous mixed selection and unknown IDs fail; standalone builds remain
  independent of catalog validity.
- Saved and generated named build-profile.json preserve the exact JSON object
  and array ordering, including ID. Formatting/object key order may differ;
  legacy unnamed profiles retain their previous canonical sorting.
  The ID is metadata, excluded from composition fingerprints, native
  arguments and OTA compatibility. No conversion or duplicate resolver.
- Host regressions exercise invalid catalogs, exact copy/reload, both
  processors, old profiles, and unchanged resolved identities. The existing
  minimal native CI cases additionally build through the named catalog,
  compare against the independent CI input and verify the generated object.
  All native cases and memory limits remain unchanged; exact reviewed
  frontend changes retain fast selection, unrelated changes fall back full.

## 11D - Optional framework service

- `ui-keyboard` selects `eg_keyboard` and the existing logical UI, input and
  rendering framework. No concrete provider, PSRAM, network, storage, tool
  entry, hardware claim or new task/timer/queue. The board JSON and initial
  firmware catalog are unchanged; select this feature only when desired.
- `EG_CAP_KEYBOARD` occupies software bit 29 without expanding the capability
  registry. Its compiled bit follows feature selection; runtime readiness
  means the editor foundation is registered with a ready logical UI, not
  that a keyboard is displayed. Providerless UI registration remains inert.
  Initialization and teardown reuse the existing UI lifecycle entry; safe
  boot skips it, no new manager/owner ID or automatic session.
- CMake and manifest link gates enforce presence only when selected. A
  40-byte target context fence excludes caller storage; ordinary UI and
  minimal builds retain their original context and no keyboard component.

## 11E - Bounded text editor

- Caller-owned, separate workspace and destination spans, each at least
  `maximum + 1` bytes, where maximum is a nonzero uint16_t. No allocations,
  copied request descriptor, retained initial pointer, default text buffer
  or framebuffer. Initial text has explicit length, can borrow destination,
  must not overlap workspace, and is validated before any mutation.
- Single-byte printable ASCII contract for this first editor: insert at
  cursor, absolute cursor positioning, backspace, forward delete and clear.
  No truncation, control bytes, implicit repeat, key mapping, screen geometry
  or renderer. Overflow/invalid cursor fails without modification; deleting
  at an edge is a harmless no-op. Text is always NUL terminated. Multi-line,
  Unicode, layout strategy and keyboard modes are deferred until reviewed.

## 11F - Modal session contract

- Explicit owner-task open on the one UI-owned service returns a nonzero
  boot-local token. Every edit/view/confirm/cancel checks it; one active
  session, no token reuse across shutdown/reinit, wrap fails closed. No
  event-dispatch mutation, no validator reentry. Session activation is a
  logical contract only; no UI navigation or input interception yet.
- Confirm optionally calls a caller-supplied nonblocking read-only validator;
  validation failure or disallowed empty input retains the session and leaves
  destination untouched. Successful confirmation clears the declared output
  span, copies the edited NUL-terminated value, and closes. Cancel never
  writes destination. Cancel and lifecycle shutdown securely clear the whole
  used workspace even after readiness loss; deletion clears released bytes.
  A borrowed view is available only to the trusted owner for a matching
  session; the sensitive flag is carried for future masking, not exposed by
  logs or diagnostics. Caller owns persistence and buffer lifetimes.
- Four native cases (providerless and existing full UI synthetic fixture
  per processor) append to the independent catalog and budget fences.
  Initial gates reference measured Stage 6 UI renderer/scanout baselines
  (+16 KiB image/bin, +2 KiB linked DIRAM, including dependency closure).
  All 261 earlier cases and limits are retained; automatic Fast CI includes
  all four affected compositions plus the ten existing representatives.
  Host tests verify exclusion, closure, editor invariants, stale tokens,
  validation/reentry, cancellation, sensitive cleanup and readiness loss.
  Actual native measurements are pending CI, not claimed from host tests.

**Pause before 11G.** No keyboard layouts, sizing rules, touch routing,
font additions, screen transitions, or keyboard rendering are implemented.
Review the universal presentation design with the user before continuing.
