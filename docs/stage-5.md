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

## Implementation status

| Group | Scope |
| --- | --- |
| 5A-5C | Complete: independent display, touch and input contracts |
| 5D-5F | Complete: dedicated SPI/QSPI DCS transport, ST7789/ST7735/ILI9341 and verified-routing contract; physical qualification pending |
| 5G-5I | Complete: partial rendering, optional basic primitives/text, SSD1306 I2C OLED; physical qualification pending |
| 5J-5L | Complete: PSRAM scanout contract, S3/P4 native RGB and P4 native DSI; physical qualification pending |
| 5M-5O | Capacitive and optional resistive touch, orientation/calibration |
| 5P-5R | Physical buttons, rotary/directional inputs, gestures |
| 5S-5U | Backlight, display sleep, safe power coordination, diagnostics/settings |
| 5V-5X | Regression, memory budgets and physical qualification checklist |

Stage 6 owns applications, navigation, screens, widgets and tool dispatch.
No physical panel or touch has been validated in 5A-5C.
