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

## 11M - Session casing and semantic activation

- Persistent casing starts lowercase in each session, toggles explicitly,
  never auto-capitalizes, and survives page/mode changes. Only semantic
  alphabet activation applies casing; direct ASCII editor insert remains
  literal. Two packed bytes (mode, uppercase, remembered data page and
  current page) fit in the existing 40-byte target session fence.
- Owner-task/token-checked mode view and key activation resolve an index
  from the current geometry/mode/page, then delegate actual text edits to
  the existing bounded editor. Backspace and forward Delete are distinct;
  cursor movement is bounded, Enter confirms, Cancel cancels, Clear wipes.
  Reuse the original validation, sensitive workspace cleanup and stale
  token rules; no new lifecycle entry or event handler.
- NEXT/PREVIOUS wrap within the current data or edit page group. MORE
  remembers and restores the data page within that mode. Explicit mode
  changes return to the first data page while preserving case. The future
  UI calls reset-page after a viewport change and resets focus. No
  retained geometry or raw input integration at this stage.

## 11N - Adaptive numeric and symbol modes

- A conventional 7-8-9 / 4-5-6 / 1-2-3 numeric keypad is preferred, with a
  zero key and frequent editing/mode controls where the measured region
  fits. Smaller regions use two or three column paged numeric keys.
- All 32 printable ASCII punctuation characters are reachable through
  geometry-driven symbol pages (2-10 columns, 1-4 content rows and a
  navigation row). Wider symbol pages retain Backspace, Enter, ABC and
  numeric shortcuts where they fit; all modes have secondary edit pages.
  Space is a distinct semantic action. Every page uses the same existing
  minimum size and label-fit checks; no unsafe shrinking.
- The caller may request an initial numeric or symbols mode or opt into
  digits-only input for PIN-like text. Default zero is the original
  unrestricted alphabet mode. Digits-only omits alphabet, symbol and Space
  actions, rejects non-digit initial text before buffer mutation and
  rejects non-digit direct insertion as well as semantic activation.
  Leading zeros are preserved; sensitive masking remains presentation work.

## 11O - Label contract and regression gates

- A bounded caller-owned six-byte ASCII label helper emits case-aware
  characters, Aa/AA, 123, #+=, ABC, BS, DEL, cursor < and >, page [ and ],
  Space/SP, ENT, CLR, X and +. Existing font cells and geometry are reused;
  the renderer can later draw distinct control icons (including a true
  Backspace glyph, not a trash icon) without changing semantic actions.
- Mode-aware page metadata/count/lookup/hit APIs retain the previous
  alphabet-only wrappers, 16-byte geometry and 14-byte key limits; no
  per-key table, new resident buffer, heap, task, queue or timer.
- Host tests cover all digits and punctuation, labels, every geometry
  strategy, tiny page group navigation, casing, direct vs semantic
  insertion, digits-only constraints, stale tokens, validation failure,
  cancellation and cleanup. Native link gates cover the new APIs, retain
  the 265-case matrix and existing memory limits. Hardware usability,
  real touch/physical routing and actual rendering are not yet verified.

## 11P - Touch integration

- Reuse the existing UI input queue, owner-task pump, touch edge latches
  and classified UP+TAP contract. A keyboard tap must begin and end on
  the same key and source, with no intervening cancellation or move
  outside the key. Margins, gaps, raw taps, duplicates, holds and swipes
  do not edit, repeat, navigate the parent or launch a tool.
- Touch is enabled only when requested for the selected geometry. A
  physical-only layout never accepts tiny-key touch selection. Actual
  gesture provider output is covered by host tests, with no new hardware
  claims, polling, input queue, task or timer.

## 11Q - Physical focus and activation

- Reuse the configured existing input keymap and separate source latches
  for button, encoder and virtual select/previous/next. Rotary steps
  move row-major focus with bounded modular arithmetic, including
  INT16_MIN/MAX. Focus wraps only within the current page; activating
  explicit page/mode controls reuses the semantic editor and resets focus.
- Short select activates on a matched release; long select consumes the
  short release without repetition. Back/Home (including long press)
  cancel the modal only. Unknown keys and global gestures are consumed
  while modal ownership is active. Hybrid input supports both methods;
  touch-only does not move/select using physical focus. No implicit
  single-button mapping; boards supply the existing select/movement
  actions or a rotary input when physical selection is needed.
- Existing Home focus is hidden during the modal; keyboard focus has a
  separate read-only accessor, available to the future renderer.

## 11R - Modal ownership and parent restoration

- Feature-gated generic modal adapter in the existing UI input router,
  enabled by the resolved keyboard component selection. The public ABI
  define is propagated to dependent components. Without the feature,
  modal fields, functions and keyboard dependencies are absent. The
  48-byte target router fence remains unchanged.
- Caller-owned keyboard modal context (48 target bytes at 11R; 52 after presentation metadata in
  11S-11U, no global instance) contains the selected 16-byte geometry, token,
  adapter binding, cached mode/page/count and recoverable error/result.
  No per-key array. The 40-byte editor and original text ownership are
  unchanged. The adapter checks current session ownership and readiness
  on every input boundary, with derived page data cached between edits.
- Explicit open on an already active router/display, either on the UI
  owner task or within the current tool view sink; validate viewport and
  mode before opening text. No provider starts, tool launch, or parent
  route mutation. Enter/Cancel retain the original history and restore
  prior Home focus. Back/Home cancel rather than navigating parent.
  External parent revision changes cancel without restoring an obsolete
  route. Read result and last_error separately; buffer-full and rejected
  confirmation do not terminate the modal or the UI pump.
- Open, close, mode/page/case changes and relayout clear held edges and
  discard the pending queue snapshot across pump budgets. Relayout
  preserves text/mode/case, resets page/focus and requires unchanged
  input method flags. Display/input/readiness loss, router stop/shutdown
  and stale tokens cancel the old ownership without replaying events
  or touching any newer session. A display loss does not consume the
  pending queue. All cancel paths retain the destination and use the
  editor's secure workspace cleanup.
- Host tests exercise modal input via real gesture events, mapped buttons
  and rotary, small physical and touch layouts, source mismatches,
  validation/reentry, focus restoration, stale queues and lifecycle loss.
  Existing router regression runs with modal support both off and on.
  Native symbols are gated by ui-keyboard; no changes to the 265-case
  catalog or memory budgets. Actual visible keyboard rendering and the
  reference tool integration remain deferred; no invisible keyboard is
  opened automatically by existing firmware.

## 11S - Bounded keyboard rendering

- Optional keyboard presenter wraps the existing parent renderer on the
  same owner task. Reuse the 512-byte scanout scratch and 16-packet step
  limit with the existing RGB565, RGB888 and MONO1 raster path. No full
  framebuffer, additional display provider, heap, task, queue or timer.
  Draw one region packet at a time, using a 64-bit dirty mask rather
  than retained key geometry or a widget tree.
- Feature-gated exact ASCII glyphs (lowercase and all punctuation) plus
  a reserved left-pointing Backspace glyph. The ordinary uppercase
  label/text renderer behaves as before, including in keyboard-enabled
  builds. Key labels scale within their actual rectangles; touch and
  physical focus remain visually distinct. No font or presenter code
  linked when ui-keyboard is absent.
- Initial open/relayout clears the full display incrementally. Subsequent
  page/mode changes clear only the keyboard region and repaint keys;
  casing changes repaint key labels, text edits repaint the preview,
  and rotary focus changes repaint only the old and new key. No idle
  writes. The caller-owned render progress is capped at 56 target bytes.

## 11T - Adaptive preview and sensitive input

- Reserve an adaptive strip at the top of the requested available region
  (including the preview) and select the existing keyboard layout for
  the remainder. Try the preferred strip then the actual font minimum;
  never reduce minimum key sizes. Reject regions that cannot fit a
  readable preview and usable keyboard. The preview follows the
  cursor with horizontal scrolling and a visible caret; error indication
  is a separate '!' cell and color where available.
- Sensitive sessions always display masking glyphs, including after errors
  and during scrolling. Pass no sensitive text pointer to the raster
  path; the mask is generated from length/cursor only. No reveal control,
  logging, copied text buffer or plaintext pixel representation.
  Non-sensitive text is read directly from the bounded editor slice.
- A two-byte owner-task activation generation (wrap-safe for bounded
  pump/render cadence) and presentation method/label state occupy four
  additional bytes in the caller-owned modal context (52-byte fence).
  This detects even same-length/same-cursor replacement without a hash
  or copy of text. The 40-byte editor and 48-byte router fences remain.

## 11U - Presentation lifecycle and regression gates

- Visible sessions use the explicit render-open/relayout API. While
  painting the initial, changed page/mode/case or relayout, temporarily
  disable modal touch/physical selection and movement (Back/Home can
  still cancel). Once all packets are painted, refresh existing router
  edges and stale-queue boundary, restore configured methods and the
  already-painted focus. No invisible key activation or stale input
  replay. Ordinary text/focus updates do not block continued editing.
- Parent renderer is invalid throughout the modal; no overlapping parent
  writes or enabled Run action. On terminal result, invalidate and
  repaint the unchanged parent. Display/route/readiness or raster fault
  cancels/wipes the keyboard; no input queue consumption by the presenter.
  Parent owner loop and explicit reference invocation are Stage 11V-11X.
- Host tests exercise exact glyphs, masked packet equivalence across
  different secrets, preview scrolling/error/focus, same-length edits,
  bounded packets, small/large and all three formats, partial-frame
  input exclusion, cancellation/restore and display failures. Original
  parent renderer regressions run both with and without keyboard
  glyph support. Native matrix and flash/RAM budgets remain unchanged.

## 11V - Existing UI owner integration

- Opt-in owner-local render progress and modal share the already allocated
  512-byte packet scratch and existing input/tool/event loop. No new task,
  queue, framebuffer, persistent allocation or background polling.
- The current view may request a modal after a fully painted action; input
  boundaries and terminal result handling stay on the same owner task.
  Close before owner-local buffers expire. No keyboard opens at boot.
- Existing reference Uptime/Free heap actions and headless tool frontends
  remain unchanged. A keyboard-enabled display composition with
  reference-tools can opt the existing Wait milliseconds tool into its
  typed action only when the active input methods and geometry can fit the
  preview and keys. Prefer touch/hybrid; physical-only fallback requires
  select plus a navigation button or encoder.

## 11W - Reference caller and regression

- Open Wait milliseconds and select INPUT. A digits-only modal
  accepts 1..60000 milliseconds (five characters maximum). Its caller
  owns two six-byte buffers; invalid confirmation stays in the editor.
  Enter confirms, then the same typed U32 tool launch path is executed
  once. Back/Home/Cancel never start a wait. No keyboard tool, new
  descriptor, preference, automation rule or stored text is introduced.
- For future text fields use eg_keyboard_render_open with the caller's
  own workspace, destination, limits, optional validator and desired
  initial mode; use the modal terminal result, not a raw text pointer,
  to apply confirmed values. The same adaptive QWERTY, split, paged,
  numeric and symbol layouts are available. Sensitive fields use
  sensitive=true and clear the destination when finished consuming it.
- Host tests include typed Run opt-in (unavailable beforehand), invalid
  confirmation, real touch input through the modal and renderer, exactly
  one typed invocation, cancel with destination preserved, and geometry
  preflight. Prior keyboard and keyboard-disabled regressions remain.

## 11X - Verification and delivery

Keyboard remains absent from default/named bare-board compositions.
Select ui-keyboard in the firmware configuration/build profile features
array, not the board JSON. Include a verified board display and a
compatible touch or physical input path for on-device presentation.
For the optional demonstration select reference-tools as well, and use
the display owner firmware (no serial-console feature). The CI
providerless and synthetic display fixtures are compile-time checks,
not claims of physical hardware validation.

Stage 11S-11U native Fast CI measured these values before final owner
integration; the same memory gates must pass again in Stage 11X:

| Target / keyboard case | Binary bytes / limit | Static DIRAM bytes / limit |
| --- | ---: | ---: |
| S3 providerless | 193984 / 196208 | 49279 / 51159 |
| S3 display fixture | 286464 / 289104 | 59663 / 61623 |
| P4 providerless | 205728 / 206128 | 66988 / 68868 |
| P4 display fixture | 318448 / 319344 | 85122 / 87082 |

Final closure requires Fast CI and the independent Full CI matrix to
pass for both targets, including disabled-feature isolation and all
unchanged memory budgets. Hardware display/input testing is a separate
follow-up; synthetic fixtures cannot establish hardware behavior.

## Closure

The independent Full CI matrix passed on `339fdd1` ([run 52800690966](https://github.com/fredsm/ESPGeneric/actions/runs/52800690966)), including the fast representative cases and their unchanged image/flash/DIRAM gates. The separately dispatched fast run was cancelled, not a second successful run. Stage 11 implementation and CI validation are closed; physical testing moves to Stage 12.
