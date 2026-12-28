# Stage 7 - Common peripheral and sensor drivers

Optional native drivers for both S3 and P4, including headless f4r0 boards.
One Peripheral Manager for general-purpose peripherals and measurements;
existing board, resource, native driver, power and tool contracts remain
authoritative. No automatic hardware discovery or activation.

## 7A-7C - Peripheral Manager foundation

- Select the independent feature `peripheral-manager` in either build mode.
  Minimal presets remain unchanged. No GPIO, I2C, SPI, UART, display, UI,
  serial, connectivity, tool manager or PSRAM dependency is selected.
- Version 2 board device records optionally set `"peripheral": true` for
  GPIO/I2C/SPI/UART bindings. Omitted/false preserves all existing behavior.
  Bindings remain subject to exact schema, verified routing, known driver,
  compatible target/transport and pin/address collision checks. No arbitrary
  pins, address scanning, new board table or runtime JSON. The marker occupies
  existing padding in the 20-byte 32-bit device record.
- The manager enumerates only marked board records by their logical ID,
  matching immutable, explicitly supplied provider descriptors by exact
  driver ID and binding kind. Missing providers are reported, not opened.
  Production provider catalog is empty in this group. Existing drivers are
  not automatically converted to providers. A new provider must use the
  existing native driver/resource API and explicitly opt in.
- Software capability bit 25 denotes readiness of the manager, not hardware
  presence, provider availability or measurement validity. Existing capability
  masks remain 16 bytes. Manager ID 19 fits the existing 24-owner capacity;
  the physical claim registry stays capped at 32. Optional tools depend on
  the peripheral manager for teardown order when both are selected.
- Borrow the caller's immutable provider table (maximum 32 provider bindings).
  The manager stores only occupied and quarantined board-device bitmaps and
  references. Target assertions cap manager context at 32 bytes, session
  context and provider descriptor at 24 bytes each; there is no per-device
  RAM catalog. Each explicit session is caller-owned, noncopyable while live,
  tied to a board identity and owner tag. Independent devices can be open
  simultaneously, but duplicate device sessions are refused. Provider-specific
  contexts remain caller-owned and must not be shared between live sessions.
- Open/close uses explicit provider callbacks wrapping existing hardware
  ownership. Failed open invokes one unwind callback; failed unwind or close
  retains the logical reservation and the provider's hardware quarantine.
  No automatic retry, forced release, or power admission while active or
  quarantined. Shutdown refuses live sessions. Safe boot skips optional init.
- Typed scalar fixed-point samples distinguish valid zero from missing data.
  Temperature millidegrees C, humidity milli-percent, pressure Pa, light
  millilux, voltage mV, current mA, power mW, acceleration mg, angular velocity
  millidegrees/s, coordinates degrees * 10^7, distance mm, speed mm/s, heading
  millidegrees and frequency Hz. A synchronous callback may return a valid
  observation or a strictly future cooperative conversion deadline. The
  caller owns scheduling and supplies monotonic uptime; the manager stamps
  successful results and suppresses partial/stale output on error. The manager
  introduces no cache, timer, queue, continuous polling, task, or heap.
- The existing Power Manager blocks sleep on live/retained sessions using
  the existing resource diagnostic bit; manager-only selection is allowed
  in otherwise coordinated sleep builds. Future hardware modules remain
  excluded from sleep by default until individually coordinated.
- Host tests use real generated board records for both target definitions,
  mock hardware through the existing native driver lifecycle and check
  missing/unsupported providers, duplicate and copied handles, resource
  conflicts, pending/invalid results, readiness revocation, dispatch guards,
  clean unwind, failure quarantine and independent sessions.
- Four new native CI cases cover generic f4r0 manager-only and synthetic
  declared-device plus connectivity/storage/power/tool-runtime compositions.
  Initial ceilings relative to measured CI run 52365820903 are +8 KiB image/bin
  and +512 bytes static DIRAM for manager-only, +12 KiB image/bin and +1 KiB
  DIRAM for integration. Existing gates are unchanged. Synthetic fixtures
  are not flashable board recommendations and cannot activate a provider.

## 7D-7F - Native ADC, PWM and pulse measurement

- Independently select `adc-native`, `pwm-native` and `pulse-native` with the
  peripheral manager on S3 or P4. No new default selections. Only explicitly
  marked, validated GPIO board records can be opened.
- ADC1: four calibrated one-shot readings, averaged in integer millivolts
  within the conservative 150-2450 mV input range at 12 dB attenuation.
  No scaling for external dividers, ADC2, or continuous acquisition. Hold the
  logical pin for the session but lease ADC1 only during each read; release
  SDK handles and the lease before another reading. The existing battery ADC
  uses the same exclusive ADC1 key and retains its original sampling policy.
- PWM: caller-controlled duty 0-1000 permille, fixed 10-bit resolution,
  board-defined 50-20000 Hz frequency and explicit slots 1-3. Each owns
  both a GPIO and paired timer/channel. Slot 0 remains exclusive to the
  existing backlight. Starts off; stop isolates the pin.
- Pulse: native PCNT rising-edge counts or integer Hz over a board-defined
  10-1000 ms gate with external bias. The caller revisits the cooperative
  deadline; actual elapsed time determines frequency. Reject clock reversal,
  mismatched pending measurements, overflow/negative counts and gates over
  two seconds. No application polling task or software edge ISR. SDK
  handles and interrupt resources exist only while the session is open.
- No new global catalog, worker, queue or sample buffer. Caller-owned
  32-bit context ceilings: ADC 80, PWM 64 and pulse 88 bytes. Board record
  and existing resource registry capacity are unchanged. Failed cleanup
  retains ownership rather than risking interference. Native providers
  remain excluded from automatic sleep until individually coordinated.
- Host tests exercise both target board definitions, resource exclusivity,
  invalid readings, gate timing and failure cleanup, including concurrent
  existing battery ADC/backlight PWM. Four native CI jobs cover headless
  selection and synthetic coexistence builds, with initial ceilings relative
  to run 52373368300 of +64 KiB image/bin, +8 KiB static DIRAM headless
  or +12 KiB coexistence. Older gates stay unchanged; fixtures are not
  flashable hardware recommendations.

## Remaining groups

| Group | Scope |
| --- | --- |
| 7A-7C | Complete: manager, board catalog, measurement/lifecycle contract |
| 7D-7F | Complete: native ADC, PWM and pulse measurement |
| 7G-7I | Environmental sensors |
| 7J-7L | Motion and orientation |
| 7M-7O | Electrical monitoring and expansion |
| 7P-7R | External RTC and GNSS |
| 7S-7U | Power coordination, diagnostics and reference tools |
| 7V-7X | Validation and closure |

Physical hardware qualification, additional sensor drivers and reference tools remain later work.
