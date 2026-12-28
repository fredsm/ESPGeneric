# Stage 5 - Display, touch and input abstraction

## 5A-5C: Independent manager foundations

- **5A:** Optional feature `display` on S3/P4 in either build mode.
  One caller-owned manager with an immutable optional provider descriptor.
  Explicit start/stop, read-only status, and checked synchronous region
  writes. No provider means no hardware, no readiness and no framebuffer.
  Width, height, coordinates and rectangle extents are 16-bit unsigned;
  validated without addition overflow. A tightly packed buffer is checked
  against its exact byte count (including size_t overflow); RGB565 uses
  little-endian values, RGB888 uses R/G/B bytes, monochrome uses MSB-first
  row packing. Providers adapt to native panel ordering and alignment.
  The manager never retains caller pixels. Providers must use their own
  storage for any pending/timeout transfer. There is no implicit clipping,
  splitting, conversion, rotation or allocation.
- **5B:** Optional feature `touch` independent of display. One primary
  contact, 16-bit logical dimensions/coordinates, explicit start/poll/stop.
  Provider handles native coordinate transformations; the manager checks
  pressed coordinates against bounds, normalizes releases to zero, and
  exposes only the latest valid observation. No gesture detection, polling
  loop, hardware IRQ, multi-touch array or automatic connection to input.
- **5C:** Optional feature `input` independent of both other features.
  Eight 8-byte normalized events in a caller-owned ring, with explicit
  submit/consume and read-only status. Key press/release, signed encoder
  steps, touch down/move/up are represented independently of hardware.
  Only adjacent moves from the same source may coalesce. Full queues
  reject new events, never evict edges; saturating rejected counter
  distinguishes overload. Producers must handle backpressure. No event
  is posted to the existing eight-entry core event bus. No task, handler,
  sampling or application behavior is installed.

Single-owner-task contract; no mutation during core event dispatch or
provider callback reentry. Display/touch start failure attempts one cleanup;
cleanup failure or failed I/O retains a fault state and clears readiness.
Explicit stop can retry recovery; lifecycle shutdown does not silently
retry faulted providers. Provider stop success must mean its board-approved
claims and hardware are quiescent; no manager bypasses the resource registry.
Status is read-only and never calls hardware.

All three features are independently selectable; none are in existing
presets. Optional manager init occurs only on normal/degraded boot, never
safe boot. Display and touch have no bound provider in this group. Their
ready bits remain clear; input readiness means the software queue is
available. Existing manager IDs and fixed 16-owner and 32-claim capacities
are unchanged. Compile-time budgets: display <=32 B, touch <=40 B and input
<=80 B (32-bit targets; queue included). No malloc, native panel dependency,
framebuffer, new task, timer, PSRAM assumption, settings change or UI
framework. No change to an existing firmware preset's allocation.

The Stage 4 explicit-sleep allowlist intentionally excludes these new
uncoordinated modules until 5T. Existing power combinations retain their
policy, and the mixed presentation+power builds verify native PM without
explicit sleep entry. No automatic input-to-power activity bridge yet.

### Transport and geometry strategy

The interface does not assume SPI, QSPI, I2C, RGB or MIPI DSI, nor the
presence of a framebuffer. Future opt-in QSPI is included in the transport
roadmap alongside regular SPI; common providers must preserve existing bus
ownership. 800x480 and larger 16-bit geometries are valid without allocating
a whole screen, as exercised by host mock tests. Advanced RGB/DSI panels
that require scanout buffers will have explicit provider-specific memory
requirements. An actual 7-inch Waveshare S3 panel needs the exact model,
revision, panel/touch controller, timing and routing verified before a
physical profile or hardware provider is claimed. No assumed pin map.

### CI and provisional size gates

Independently build display, touch, input, combined presentation, and
presentation+power on both S3 and P4, with no PSRAM. Verify absence of native
LCD/touch/UI dependencies and all optional API symbols; preserve existing
headless and unrelated compositions. New ceilings use measured green stage
4 run 53 minimal and power references, with 4 KiB image/bin for individual
managers, 8 KiB for combined cases, and 1 KiB DIRAM headroom. Combined power
is compared against the previous power baseline (which includes the
explicit backend); the non-power combined case separately gates manager
overhead. Existing ceilings are unchanged. Host mocks exercise large
coordinates, exact lengths, malformed input, lifecycle, safe boot, reentrant
callbacks, partial-start failures, retained cleanup, queue saturation and
motion coalescing. CI is not hardware qualification.

## 5D-5F: Native SPI / QSPI and RGB565 panel providers

- **5D:** Optional driver `lcd-spi` selects `display` and a dedicated
  native SPI controller. A verified v2 `lcd_spi` board record declares
  controller, rate, panel, geometry, offsets, MADCTL, inversion, pins and
  up to 32 bounded panel-specific init commands. SPI uses MOSI, clock,
  CS, D/C and active-low reset; QSPI uses four output data lines, clock,
  CS and reset. The host denies overlapping pins, generic SPI interfaces
  and SPI Ethernet controllers; runtime atomically claims the controller
  and pins in the existing registry. The original 64-byte non-DMA SPI
  path is unchanged. Sharing a live SPI bus with the DMA LCD is explicitly
  not supported in this group (no competing controller installation).
- **5E:** Basic ST7789 RGB565 SPI panel, explicit reset, sleep-out, orientation,
  color mode, invert and display-on; panel-specific register settings must
  be verified in the board init table. No assumed pin map, backlight or
  automatic start.
- **5F:** ST7735 (16-bit pixel mode 0x05) and ILI9341 (0x55) SPI providers
  share the existing code. QSPI DCS supports 8-bit single-line opcode
  0x02 for commands, 0x32 for quad pixel data and 24-bit address containing
  DCS command shifted by eight. Only boards explicitly verified for this
  protocol and with their own nonempty initialization table may select
  it; it is not a claim that any particular watch/AMOLED controller works.
  Other QSPI protocols require their own provider. Board profile dimensions
  are independent of physical bus, including 800x480 QSPI geometry.

Each active provider uses exactly one 1024-byte DMA-capable internal tile
and one persistent transaction descriptor, no framebuffer or application
task. RGB565 bytes are converted to panel big-endian ordering inside the
tile; each tile has its own addressed rectangle (no RAM write continuation
across CS gaps). Full-row tiles when possible, split a wide row otherwise.
SDK may allocate its own native bus/device/DMA structures only at start.
The caller buffer is never passed to native DMA. Queue size is one; a
250 ms result wait timeout retains descriptor and tile until explicitly
drained, never resubmits a pending transfer. Uncertain completion or
registration quarantines the resource claim. Stop asserts reset before
teardown and releases only after confirmed cleanup. A board must ensure
safe external reset/CS bias and independent backlight control.
Callers should submit small regions to limit blocking; no application
refresh scheduler or asynchronous flush engine is introduced.

CI adds native generic LCD builds and synthetic QSPI binding compile
fixtures on both targets. Fixtures are explicitly nonphysical and installed
into the registry only inside their CI builds, not shipped as board
profiles, and their firmware artifacts are not uploaded. Size ceilings reference green run 54 display-only builds plus
48 KiB flash/image and 8 KiB static DIRAM for native SPI/DMA integration;
runtime heap is separate. Host mocks test all three conventional controllers,
QSPI opcode/address/data flags, 800x480 wide-row tiles, byte order,
collision, allocation failure, timeout/cleanup retention. Physical panel
qualification, exact watch/Waveshare profiles and actual transfer rates
remain pending.

## 5G-5I: Partial rendering and monochrome OLED

- **5G:** Independently selectable `render-basic` feature adds checked
  strided region writes, with a contiguous fast path and no staging
  allocation. Caller owns pixels; each row has the manager's existing format.
  Exact source length excludes padding after the final row. Calls preflight
  bounds and size arithmetic before the first transfer. No clipping.
- **5H:** Solid rectangle fill, rectangle outline and opaque fixed 6x8
  bitmap text work on RGB565, RGB888 and MONO1. Caller supplies scratch:
  a fill needs one pixel (up to 3 bytes); text needs one glyph cell (up to
  144 bytes). Fills use full-row strips when possible and split wide rows
  otherwise. Text is intentionally basic: uppercase, digits, limited
  punctuation, lowercase folded to uppercase, unsupported bytes become
  '?' (no UTF-8 shaping, font engine, scaling or layout). No font library,
  heap allocation, tasks, refresh scheduler, full-screen canvas or widget
  framework. Callers should use bounded regions and distinct scratch/text
  buffers. Hardware errors can leave a partial update, requiring manager
  recovery; invalid requests do not write any pixels.
- **5I:** Optional `oled-ssd1306` driver selects display and the existing
  native I2C manager. One verified I2C device binding declares driver ID
  `oled-ssd1306` at address 0x3c or 0x3d on a dedicated interface. This
  provider is specifically for standard 128x64 SSD1306 modules with
  internal charge pump, independently managed hardware reset, external
  I2C pull-ups, and the specified segment/COM orientation. No probing,
  alternate OLED controller, auto-start or implicit GPIO routing.
  This group has one display provider per firmware: OLED and LCD-SPI
  are mutually exclusive module selections. Generic boards remain unbound.

The OLED owns a 1024-byte page shadow only while started so arbitrary
MONO1 row-packed regions can preserve neighboring pixels across page
boundaries. Each changed page writes just the addressed columns, with
one 129-byte stack packet (including I2C control byte) and 100 ms native
transaction timeout. Startup clears panel RAM before display-on. Stop
disables display/charge pump before closing the device and bus. Failed
transfers fault the display manager; failed power-off retains resources
for explicit retry. A native driver cleanup failure follows the existing
permanent quarantine contract. No extra task, PSRAM, native LCD library,
dynamic framebuffer sizing or new power policy. The OLED shadow is the
only provider-owned framebuffer; it is fixed and independent of RGB
display sizes. Physical OLED qualification is pending.

CI adds independent render builds plus synthetic OLED + render fixtures
for S3 and P4, without uploading fixture firmware. Provisional ceilings
reference green run 56 display-only (+8 KiB image/bin, +1 KiB DIRAM)
and I2C-only (+12 KiB image/bin, +2 KiB DIRAM) measurements. Existing
gates and presets are unchanged. Host tests check all pixel formats,
wide-row tiling, strided sizes/overflow, text/outline, page boundaries,
neighbor preservation, bus contention, fault and stop recovery.

## 5J-5L: Continuous scanout, RGB parallel and P4 MIPI DSI

- **5J:** Opt-in `display-scanout` contract checks explicit RGB565 geometry,
  pixel clock, blanking intervals, one framebuffer byte ceiling and selected
  PSRAM variant. It rejects oversize/overflowing regions, overlapping source
  and framebuffer ranges, insufficient contiguous DMA-capable PSRAM or less
  than 256 KiB remaining PSRAM. No allocation occurs in this contract.
  Both native providers use one SDK-owned PSRAM framebuffer and copy only
  the requested rows/columns, then explicitly write back the affected rows
  to memory. No asynchronous copy or caller buffer retention. Single buffer
  means tearing is possible; no VSync waiter, queue, second framebuffer,
  bounce buffers, extra application task, or full-screen UI canvas.
- **5K:** `lcd-rgb` on S3/P4 uses the native RGB LCD peripheral with 16
  RGB565 data pins, PCLK, HSYNC, VSYNC, DE and optional display enable.
  Verified v2 `lcd_rgb` records specify all pins, signal polarities,
  resolution, timing and framebuffer budget. The raw RGB panel must
  already be electrically configured for parallel RGB (no SPI command
  initialization or backlight control here). Conservative RGB geometry
  up to 1024 pixels per axis, 40 MHz PCLK, and 10-bit vertical total;
  actual timing and EDMA throughput depend on board/PSRAM speed.
  Runtime claims the dedicated RGB controller and all output pins
  atomically (up to 22 of 32 registry claims); if capacity/conflict
  prevents this, no hardware is started. Externally biased display-enable
  must be safe during boot/cleanup.
- **5L:** `lcd-dsi` requires P4, PSRAM and a verified `lcd_dsi` record.
  Fixed native DSI host 0, one/two lanes, 100-1000 Mbps/lane, virtual channel
  0, RGB565 video and up to 32 bounded board-specific 8-bit DCS commands
  (16 bytes/200 ms per entry). The board supplies a verified active-low
  reset with safe external bias, fixed 2.5 V PHY supply (external, or
  dedicated native LDO3), and physical lane routing. No assumed controller
  script, panel probing or generic LDO configuration. Explicitly require
  exact integer MHz divisors of the SDK default 240 MHz DPI clock from
  10-80 MHz, and conservative 20% lane headroom. Native PHY clock lock and
  DBI command waits in ESP-IDF v5.5.2 do not expose a hard timeout; startup
  on a faulty/unqualified physical panel cannot be guaranteed bounded.
  Do not enable until board routing, power and init script are verified.
  Stop asserts reset, deletes DPI, DBI, DSI then releases the LDO and GPIO;
  failure retains unreleased claims for explicit cleanup. No DCS traffic on stop.

The provider selection remains singular per firmware: RGB/DSI conflict with
SPI/QSPI LCD and SSD1306. Native providers require configured PSRAM;
unbound generic PSRAM builds do not activate any hardware. Explicit
sleep admission remains excluded until coordination in 5T. An 800x480
RGB565 scanout needs exactly 768000 bytes (750 KiB) of PSRAM, in addition
to SDK objects/DMA descriptors. This is allocated only on explicit
activation, never in a headless build. The board ceiling is capped at
4 MiB. No implicit framebuffer fallback to internal RAM. Display writes
must run at the existing owner-task boundary and not alongside flash
operations. Continuous LCD scanout may be affected by competing flash/
PSRAM traffic; hardware validation is required before claiming performance
or tear-free operations.

CI adds S3 and P4 native RGB and P4 native DSI synthetic fixtures with
PSRAM. Fixture pins/scripts are nonphysical; firmware is not uploaded.
Provisional incremental flash/image (+64 KiB) and DIRAM (+12 KiB)
ceilings reference the green run 57 PSRAM diagnostics builds, not an
identical composition. Existing limits remain unchanged. Host SDK mocks
check full frame admission, 800x480 region copying, cache sync failures,
conflicts, startup unwind, retained delete failure and retry. Actual
native runtime allocation, transfer reliability, signal timing and panel
bring-up must be measured on the intended board.

## 5M-5O: Native touch and coordinate calibration

- **5M:** Optional `touch-capacitive` reuses the native I2C wrapper for
  FT6x36 (FT6206/FT6236/FT6336-compatible IDs 06/36/64, address 0x38)
  and GT911 (address 0x14 or 0x5d, read-only identity check).
  Explicit activation checks controller identity without scanning, reset
  toggling, writing firmware configuration, or modifying other peripherals.
  One primary record; FT reports the first point, GT911 consumes the ready
  frame and acknowledges it, keeping the last sample when no new frame is
  ready. No additional task, timer, interrupt or multi-contact array.
  No-ready is not a liveness proof: GT911 may retain a last contact until a
  new ready report arrives; physical reporting cadence requires qualification.
- **5N:** Optional `touch-xpt2046` reuses the bounded non-DMA SPI wrapper
  (full duplex, active-low CS, mode 0, 100 kHz-2 MHz). Checks differential
  pressure before and after three X/Y readings, median filters each axis,
  and returns release when pressure falls below board threshold. Each
  conversion requests power-down afterward. At most ten 3-byte SPI
  transactions per poll; one 20 ms wait per transaction, with SDK tick
  granularity; never a strict wall-clock deadline. No separate DMA buffer.
  An outstanding timeout is drained explicitly before teardown. Uncertain
  native destruction keeps existing driver quarantine and resource claims.
- **5O:** Immutable `touch` v2 board record references exactly one typed
  device. Inclusive 0-4095 raw axis endpoints, logical width/height 1-4096,
  swap axes then logical X/Y inversion, integer nearest rounding. Cap
  coordinates outside the verified range are errors; resistive calibration
  clamps within the 12-bit ADC range. Touch logical geometry must match the
  selected display when both are bound. No NVS schema or calibration UI,
  no floating point, no dynamic allocation in the provider logic.

Only one touch provider can be selected. Board-supplied reset/address strap,
power and polling readiness must be verified externally; no GPIO reset/IRQ
control, wake-on-touch, CST816-specific support or automatic power policy in
this group. Each provider owns a dedicated declared interface, preserving
the current transport lifecycle; shared-bus manager support is deferred.
Generic unbound builds have no provider or ready bit, and existing presets
are unchanged. No PSRAM requirement. Provider context ceiling 160 bytes
(capacitive) or 384 bytes (resistive), including existing transport objects;
native SDK allocations are separate. GT911 uses 9 stack bytes per report,
XPT2046 uses six raw 16-bit axis readings and 3-byte transaction buffers.
Polling remains explicit and owner-task only. Input-event bridging is 5P-5R.

CI adds standalone no-PSRAM touch builds on both targets and mixed S3 RGB /
P4 DSI + capacitive touch on PSRAM variants. Synthetic bindings are not
flashable-board qualifications and artifacts are not uploaded. New gates
reference green run 58: standalone +12 KiB binary/image and +2 KiB DIRAM
relative to existing I2C/SPI cases; combined +48 KiB binary/image and +4 KiB
DIRAM relative to the matching scanout fixture. Host mocks exercise transport
ownership, bad identity, malformed contacts, GT911 acknowledge/no-ready,
calibration endpoints, SPI pressure release, timeout drain and fault retention.
Physical touch accuracy, controller power-up, noise, bus speed, and sampling
latency must be measured on intended boards before deployment.

## 5P-5R: Physical input and touch gestures

- **5P:** Optional `input-buttons` uses existing verified GPIO input
  device bindings and their active-low/pull policy. One to four buttons,
  unique positive 16-bit key codes (1-32767), 5-100 ms board debounce,
  and optional one-shot 300-5000 ms hold event (zero disables it).
  Held-at-start is a normal debounced press. Directional controls are
  ordinary distinct key codes, not tool/navigation hardcoding. No repeats,
  double-click, ISR or native task. A held press has one release, including
  explicit stop. Startup preflights registry capacity and ownership,
  sequential opens roll back on failure; cleanup quarantine retains only
  failed GPIO claims. No assumptions about active level or pin assignment.
- **5Q:** Optional `input-rotary` supports one board-verified A/B logical
  GPIO pair, two or four Gray-code transitions per detent, optional
  direction inversion. Single-bit transitions accumulate signed steps;
  bounce/reversal cancels partial movement; two-bit jumps discard it.
  Initial phase is sampled at start. One signed step event per completed
  detent. No hardware PCNT, interrupt, acceleration or repeat. Requires
  caller polling quickly enough to observe transitions; fast or missed
  edges cannot be reconstructed. The encoder switch can be a button.
- **5R:** Optional `input-gestures` binds existing Touch Manager to Input
  Manager. Calls touch poll at the owner-task boundary, emits DOWN,
  changed-position MOVE and UP (last valid position), or CANCEL on a
  fault/stopped provider. Invoke cancel before intentional touch restart.
  Tap <=250 ms and hold >=600 ms on release if excursion stays within
  max(2, shorter-axis/32) pixels. Swipe <=1000 ms and net movement at
  least max(4, shorter-axis/8) pixels with 2:1 axis dominance. Diagonal
  ambiguity, drag-back, missed sampling (>250 ms gap) or backpressure
  during an active contact suppress semantic gestures, preserving raw
  edges. GT911 no-ready liveness limitation still applies. No multi-touch,
  pinch, double-tap or navigation policy. Gesture plus UP is an atomic pair
  in the existing queue; neither is published if fewer than two slots are
  available. Consumers must drain at least two slots to resume.

The fixed eight 8-byte input events, original event kind values, source
values, existing move coalescing and saturation diagnostics are unchanged.
New event kinds are appended. Providers retain one blocked event (and
one optional semantic gesture kind); retry before sampling again. No
unbounded queues or replay of unobserved hardware transitions. Explicit
physical stop flushes queued edges/releases before closing; entire input
service shutdown discards pending edges because the manager discards the
queue, and retains quarantined hardware claims on failed close. Poll
timestamps use monotonic uint32_t milliseconds, wrap-safe with less than
2^31 ms between polls; gesture elapsed time saturates. Call only from the
owner task, outside event dispatch. No automatic polling or hardware
start at boot; Stage 6 will supply cooperative scheduling/consumers.
Unbound generic builds stay inactive. No new task, timer, heap allocation,
PSRAM requirement, capability bit, settings schema, or manager ID.

Compile-time context ceilings (32-bit): buttons <=272 bytes including
four GPIO handles, rotary <=112 bytes including two handles, gestures
<=40 bytes. Native GPIO runtime is the existing wrapper. New features
independently selectable; no changes to existing presets or sleep allowlist.
CI builds GPIO-only and complete native capacitive + physical + gestures
fixtures without PSRAM on both targets. Existing budgets unchanged; new
gates compare run 59 GPIO reference (+12 KiB binary/image, +2 KiB DIRAM)
and touch-capacitive reference (+24 KiB binary/image, +2 KiB DIRAM).
Fixtures are synthetic, no flashable artifact uploaded. Host tests cover
polarity, timer wrap, bounce, hold, queue-full retry, collisions, partial
startup cleanup, quadrature reversal/jumps/inversion, raw/gesture pair
ordering, delayed observation, touch fault cancellation and retained
shutdown failure. Physical switch/encoder timing and gesture accuracy
remain qualification tasks.

## 5S-5U: Presentation power and persistent preferences

- **5S:** Optional `backlight-pwm` uses native LEDC low-speed timer 0 /
  channel 0, 5 kHz, 10-bit, XTAL clock on S3 and P4. Exact linear logical
  brightness 0-100%, including both endpoints. Board v2 must declare a
  unique GPIO device named `backlight`, driver `backlight-pwm`, direction
  output, no internal pull, and initial physical OFF (0 active-high,
  1 active-low); an external bias must keep the lamp off whenever the
  output is disabled. Reserve that timer/channel exclusively. No fade
  engine, periodic task or software PWM. Explicit open/close owns the
  GPIO through the existing driver registry; ambiguous cleanup retains
  its claims and inhibits sleep. Unbound or headless builds do not open
  any device.
- **5T:** Opt-in `presentation-power` coordinates existing display and
  touch managers with the Power Manager and optional lamp. Resume first
  acquires one dedicated NO_SLEEP hold, ensures lamp OFF, starts display
  then touch. Redraw before explicit reveal; brightness zero remains off.
  Suspend stops lamp, touch then display, releases the hold only after
  successful cleanup. Failed cleanup is visible and explicit recovery is
  required; native quarantined handles remain quarantined. The coordinator
  is the only caller of provider lifecycle operations when selected.
  Stage 6 must cancel gestures/drain pending work before suspension and
  call activity on user interaction. A cooperative idle step optionally
  suspends a visible session only in Power Saving, after the configured
  timeout, with no other power holds or unresolved touch contact. No
  implicit wake, auto-resume or full-frame allocation. On OLED or a panel
  without a lamp, reveal is a logical state; there is no brightness
  modulation. All pre-existing compositions remain unchanged.
  The Power Manager sleep guard checks the actual stopped/idle presentation
  state and ownership, including a directly started peer. Explicit and
  idle timer light sleep may be admitted for coordinated non-PSRAM
  display/touch/SPI/QSPI/OLED compositions when all existing gates allow
  it. Input-enabled, PSRAM scanout, unknown or otherwise uncoordinated
  compositions still fail closed. No new wake source; touch wake requires
  board-specific qualification and is not implied by stopping touch.
- **5U:** Independent 8-byte versioned `presentation` NVS record alongside
  core settings, not a new partition or core schema revision. Defaults:
  brightness 100%, timeout 0 (disabled); 5-3600 seconds accepted otherwise.
  Read invalid/unsupported/missing records using safe defaults; invalid or
  unknown records and invalid core configurations block writes. Explicit
  saving only, no write-on-boot or write on unchanged values, no erasure.
  Status exposes state, backlight availability, applied brightness,
  redraw requirement, hold/quiescence and operation/cleanup errors.
  Persistent preferences are loaded only in the optional composition;
  actual hardware stays dormant at boot. Power Saving remains one ON/OFF
  switch and Performance remains temporary.

Context ceilings (32-bit): coordinator <=40 bytes; native PWM <=64 bytes
including existing driver handle; configuration record 8 bytes. No new
task, application heap, software timer, framebuffer or PSRAM requirement.
SDK LEDC bookkeeping is separate. CI adds both targets' unbound coordinated
and synthetic 800x480 QSPI + capacitive touch + PWM fixtures with dedicated
budget gates, referenced to green run 60. The standalone gate allows +16 KiB
image/bin and +2 KiB DIRAM over native power. Combined QSPI/touch/PWM
gates allow +72 KiB (S3) / +76 KiB (P4) image/bin and +16 KiB DIRAM over
QSPI alone; P4 measured 297026 image bytes on run 61. Fixtures are not flashable board
qualifications. Native timing, brightness polarity, wake behavior, external
bias and panel-specific sleep/display-on commands require physical validation.
RGB/DSI panel stop/restart remains explicit; MCU sleep with PSRAM is unchanged.

## 5V-5X: Regression, memory gates and software closure

- **5V:** A display-write or touch-poll failure during a dark/visible
  presentation session is immediately reflected in read-only diagnostics.
  Later reveal, configure, automatic standby and shutdown cannot silently
  retry a faulted peer. Explicit suspend remains the recovery boundary,
  with the dedicated NO_SLEEP hold retained until cleanup succeeds.
  Lost or unexpectedly occupied coordinator ownership fails closed.
  Mutating calls reject busy display/touch operations, sleep transactions,
  and dispatch from any participating event bus before modifying hardware.
  Explicit successful gesture cancellation resets the sampling epoch:
  a long standby or clock wrap cannot strand the next contact. Full queues
  still preserve cancellation edges and require retry before restart.
- **5W:** Capture all 35 green Stage 5 composition measurements from
  run 63, commit `a851b6d`, in the existing size catalog. Retain every
  existing image, binary and DIRAM ceiling. Coordinator-only measured cost
  versus standalone power is 3536/4142 B image and 104/104 B DIRAM
  (S3/P4). Closure changes add no runtime context fields, tasks, queue
  entries, framebuffers, SDK locks or storage records. Native SDK
  allocation and dynamic DMA/PSRAM usage remain separate from ELF sizes.
  Existing no-PSRAM power, input, transport, storage and connectivity
  regressions are preserved; a host gate checks coordinated display/touch
  versus uncoordinated input/ready-peer sleep admission on both targets.
- **5X:** Add two synthetic 800x480 full-presentation compilation gates:
  S3 native RGB with octal PSRAM and P4 native MIPI DSI with hex PSRAM,
  plus native capacitive touch, gesture input, partial rendering,
  PWM backlight and Power Manager. Use run 63 matching touch+scanout
  measured references, with +48 KiB image/bin and +6 KiB DIRAM
  for the added services. Actual firmware must remain under these
  ceilings; do not upload fixture binaries for flashing. Both still omit
  the explicit MCU sleep backend (PSRAM/gesture input composition);
  explicit panel standby/restart is supported at the owner-task boundary.
  No change to existing presets, power-saving switch, boot activation,
  native provider timing, or board routing assumptions.

### Physical qualification checklist (pending for each real board)

CI establishes compile/link, software behavior and static memory gates,
not electrical operation. Before enabling a physical profile:

- Identify exact board revision, panel controller/interface, logical size,
  display/touch orientation, power rail sequencing, reset timing and
  verified pin reservations from its schematic. For a 7-inch Waveshare S3
  board, do not assume RGB, QSPI, a particular touch IC or resolution
  without identifying the exact product. Qualify 800x480 where applicable.
- Boot minimal, full and safe modes. Verify no implicit panel/backlight
  or touch activation; confirm display/touch capabilities only become
  ready after successful initialization. Check startup dark, correct
  color/order, all edges and odd partial rectangles, orientation and
  repeated full redraw after restart. Check all brightness endpoints,
  polarity and electrical OFF bias before and after stop.
- Verify native SPI/QSPI DCS framing and timeout recovery on actual
  wiring, OLED page alignment/shadow and RGB/DSI clock, blanking,
  lane/PHY supply and DMA coherency. No device qualification is implied
  by synthetic fixtures. For 800x480 RGB565, verify one 768000-byte
  PSRAM frame plus the 256 KiB free PSRAM reserve; log largest DMA-capable
  block, internal heap, main-task stack high-water and repeated
  open/stop reclamation while connectivity/storage are in use.
- Validate capacitive report/acknowledge and calibration endpoints,
  touch release/invalid samples, resistive pressure/noise, switch
  bounce/held-at-start, rotary detents/missed transitions, gesture
  cancellation, saturation and the consumer's queue-drain policy.
- Exercise normal mode, Power Saving ON/OFF, temporary Performance
  and competing NO_SLEEP ownership. Verify cancel and drain before
  display standby, dark resume and full redraw before reveal,
  persistent brightness/timeout defaults and explicit saves,
  physical standby current, wake timing and failed-cleanup quarantine.
  Touch wake is not advertised; MCU sleep remains blocked for
  input-enabled and PSRAM scanout builds until a later qualified policy.
- Test interactions with Wi-Fi/BLE/companion/Ethernet, storage, battery
  and peripheral ownership; verify unrelated managers continue normally
  and no forced teardown occurs. Record hardware results separately
  from the software closure.

## Implementation status

| Group | Scope |
| --- | --- |
| 5A-5C | Complete: independent display, touch and input contracts |
| 5D-5F | Complete: dedicated SPI/QSPI DCS transport, ST7789/ST7735/ILI9341 and verified-routing contract; physical qualification pending |
| 5G-5I | Complete: partial rendering, optional basic primitives/text, SSD1306 I2C OLED; physical qualification pending |
| 5J-5L | Complete: PSRAM scanout contract, S3/P4 native RGB and P4 native DSI; physical qualification pending |
| 5M-5O | Complete: native FT6x36/GT911, XPT2046, integer orientation/calibration; physical qualification pending |
| 5P-5R | Complete: cooperative physical buttons, rotary/directional inputs, touch gestures; physical qualification pending |
| 5S-5U | Complete: optional PWM, explicit standby/reveal, safe power coordination and independent preferences; physical qualification pending |
| 5V-5X | Complete: lifecycle/gesture edge-case hardening, measured reference and full-presentation composition gates; physical qualification pending |

Stage 6 owns applications, navigation, screens, widgets and tool dispatch.
Stage 5 software closure does not certify a physical panel, touch controller or wake path. Stage 6 supplies the application dispatcher, cooperative polling and redraw boundaries. All 16 current lifecycle/owner IDs are allocated; review the fixed-capacity registry policy before allocating additional managers.
