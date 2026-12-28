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

## Remaining stage groups

| Group | Scope |
| --- | --- |
| 5A-5C | Complete: independent display, touch and input contracts |
| 5D-5F | Bounded SPI and optional QSPI transport, ST7789/ST7735/ILI9341 and verified board binding |
| 5G-5I | Partial rendering, optional basic primitives and text, monochrome OLED |
| 5J-5L | Advanced panel timing/resource contracts, native RGB, P4 MIPI DSI |
| 5M-5O | Capacitive and optional resistive touch, orientation/calibration |
| 5P-5R | Physical buttons, rotary/directional inputs, gestures |
| 5S-5U | Backlight, display sleep, safe power coordination, diagnostics/settings |
| 5V-5X | Regression, memory budgets and physical qualification checklist |

Stage 6 owns applications, navigation, screens, widgets and tool dispatch.
No physical panel or touch has been validated in 5A-5C.
