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

## 11G - Shared geometry and semantic keys

- `eg_keyboard_layout.h`/`.c` is a pure geometry service inside the existing
  optional keyboard component. The caller provides the remaining keyboard
  viewport after reserving the text preview and any parent controls. It
  works in logical pixels without a display or input provider, framebuffer,
  new task, timer, queue, heap allocation or session mutation.
- Immutable four-byte key definitions identify character, casing, numeric,
  special characters, Backspace, forward Delete, cursor left/right, Space,
  Enter, Clear and Cancel. Lowercase alphabetic definitions preserve QWERTY
  order; future mode state controls labels/actions. The label-cell contract
  reserves enough space for ASCII fallback labels, without changing fonts.
- A caller-owned layout result is capped at 16 bytes (key result 14 bytes).
  There is no per-key table or resident geometry context. Row-major lookup
  and hit testing compute from the same immutable definitions and geometry;
  gaps and margins are not hit targets. Reject malformed inputs and unknown
  layouts safely. The 40-byte text session stays unchanged.

## 11H - Adaptive selection

- Select using available viewport, complete font-cell metrics, usable
  minimum key dimensions and input methods, not board or processor ID.
  Default touch minimum 28x28 logical pixels, margin/gap/padding 4/2/2;
  physical-only default 10x10, 1/1/1. Hybrid input prioritizes touch.
  A caller may supply explicit minimum dimensions for actual hardware;
  the font and label constraints are still enforced. These are pixel
  constraints, not proof of physical finger-target usability.
- Default maximum keyboard width is 640 pixels, centred within the caller's
  region; the caller may override it. Height is chosen by the caller's
  available region (docking and preview allocation are later presentation
  work). Use minimum label/target widths plus weighted leftover space, and
  distribute integer remainders so rows exactly fill the inner region.
- Try full QWERTY, then standard QWERTY. Failure to fit triggers
  subsequent compact, split and paged fallback selection (11J-11L);
  ESP_ERR_NOT_SUPPORTED with zeroed output if no usable geometry fits.
  No unsafe key shrinking or fixed mapping to display dimensions.

## 11I - Full and standard QWERTY

- Full five-row layout (47 keys): digits plus Backspace, QWERTY row,
  ASDF row plus forward Delete, casing and ZXCV row plus Enter, and footer
  with separate numeric/symbol launchers, cursor arrows, wide Space,
  Clear and Cancel. Standard four-row layout (37 keys) omits the dedicated
  digit row, keeps Backspace on the third row and Enter in the footer.
  Both include every common logical edit control; no control is a trash
  icon for Backspace. Actions remain semantic until input/render integration.
- Host tests verify every letter once in QWERTY order, optional digits,
  distinct controls, exact row coverage, key minima, odd/extreme geometry,
  unknown or invalid requests, hybrid and physical input, margins/gaps,
  and lookup/hit consistency. The four existing keyboard-enabled native
  cases enforce new symbol inclusion and all disabled builds enforce
  exclusion. Their budgets and the 265-case catalog remain unchanged.

## 11J - Compact four-row QWERTY

- Preserve full and standard layouts first. Compact retains all 26 letters
  in conventional rows, case, Backspace, separate numeric/symbol keys,
  Space and Enter. MORE opens a secondary edit page containing cursor
  movement, forward Delete, Clear and Cancel. MORE returns to alphabet.
- No automatic relaxation of touch minima. For example, a 230x180 usable
  region with 10x8 font and explicitly approved 20x26 touch targets can
  fit compact QWERTY when standard does not. Actual board usability still
  needs device testing.

## 11K - Two-page split QWERTY

- Left page QWERT / ASDFG / ZXCV; right page YUIOP / HJKL / BNM.
  Both retain case, numeric, symbols, Backspace, Space (SP), Enter, next
  page and MORE. Both share the compact secondary edit page.
- Select only if every page fits the same viewport/metrics. At default
  touch thresholds and a 6x8 font, 156x156 can fit split; 128x160 falls
  back to paged. Physical-only selection can retain denser QWERTY.

## 11L - Narrow paged QWERTY

- Choose the largest fitting 2-4 columns and 1-3 character rows, plus a
  navigation row. Alphabet pages follow row-major QWERTY order, without
  changing letter order or losing characters; separate edit pages expose
  all 11 common controls. Every page has NEXT and MORE (PREVIOUS also
  when at least three columns fit). NEXT/PREVIOUS cycle within a page
  group and MORE switches groups; applying those actions is deferred to
  session/mode integration. If even two columns and two rows cannot fit
  at the chosen minima and label metrics, report unsupported.
- Explicit page-indexed count, lookup and hit APIs; original APIs continue
  to read page zero. Page metadata is derived, not retained. Geometry uses
  at most five transient row descriptors, referencing flash definitions;
  no per-key array, additional resident state, task, queue or allocation.
  The existing 16-byte layout and 14-byte key limits and 40-byte editor
  context remain unchanged. The keyboard feature stays opt-in.
- Host tests cover all pages, complete alphabet/control coverage, row bounds,
  hit consistency, invalid page indexes, inputs and minimum geometry.
  The four existing keyboard native cases link-check the added APIs;
  no changes to the 265-case matrix or memory budgets.

## Remaining agreed plan
- 11M-11O: persistent session casing toggle (no auto-capitalization),
  numeric and symbol pages, specialized modes, and precise ASCII/control
  glyphs. Preserve casing while switching pages.
- 11P-11R: touch, buttons and rotary, focus navigation, modal ownership
  and parent restoration. 11S-11U: bounded rendering, password handling,
  text preview, presentation/lifecycle. 11V-11X: reference integration,
  verification, documentation and full CI closure.
