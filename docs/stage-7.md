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

## 7G-7I - Environmental sensors

- Separately selectable I2C drivers: `sensor-sht31` (7G temperature and
  humidity), `sensor-bme280` (7H temperature, humidity and absolute
  atmospheric pressure), `sensor-bh1750` (7I ambient light). Requires only
  `peripheral-manager` and `i2c`, no display, radio, storage or PSRAM.
  Each device must have a verified, explicitly marked I2C board binding
  with its supported address (SHT31 0x44/0x45, BME280 0x76/0x77, BH1750
  0x23/0x5c). No automatic bus scan or sensor activation.
- A caller owns the already-open I2C bus; each sensor borrows that bus and
  attaches its own native device handle through the existing transport.
  Multiple sessions can coexist and an unmarked raw I2C client is unaffected.
  A session cannot close or reconfigure another client's parent bus.
- Single-shot high-repeatability SHT31 with CRC-8 on both data words
  (status CRC at admission), BME280 x1 forced mode with chip-ID, trim and
  status validation and local fixed-point compensation, BH1750 one-time
  high-resolution mode at nominal MTreg 69. The sensors return to idle
  autonomously after conversions; no background acquisition or blocking
  conversion waits. Cooperative deadlines include I2C transfer margin:
  40 ms, 35 ms, 205 ms respectively; transfers have 20 ms SDK timeouts.
- Results are scalar millidegrees C, milli-percent RH, Pa or millilux.
  Validate sensor-specific ranges, saturated light, invalid raw data,
  malformed calibration, clock reversal, wrong pending kind and over-late
  completion (>1 s). No stale cache; even a valid zero is explicit.
  Each requested scalar initiates a fresh conversion, including separate
  temperature/humidity/pressure requests on the same device.
- Caller-owned context ceilings on 32-bit targets: SHT31/BH1750 96 bytes
  each and BME280 136 bytes including its own factory trim. No new global
  data, heap allocation by framework, queue or task. SDK device resources
  are allocated only while a session is open. Failures unwind through the
  existing bus/driver contract; failed removal retains the quarantine.
  Automatic sleep remains conservatively excluded until Stage 7S-7U.
- Two headless native CI cases (one per processor) compile all three
  sensors on one synthetic board bus. Host tests exercise generated
  board configurations, real driver ownership, valid and erroneous sensor
  responses, shared raw I2C, concurrent pending conversions and cleanup.
  New size ceilings are measured I2C baseline +16 KiB image/bin and
  +1 KiB static DIRAM, from verified run 52383033490. Existing gates are
  unchanged. No fixture represents a flashable physical board.

## 7J-7L - Motion and orientation

- 7J extends the measurement payload with coherent, signed XYZ acceleration
  (mg) and angular velocity (millidegrees/s) in the sensor's own axes.
  Measurement-kind IDs, scalar source API, manager, session and provider
  layouts remain unchanged. The caller-owned reading increases to at most
  32 bytes (+8); it is not a global cache. Explicit vector validity and
  range checks prevent a malformed or partial result becoming valid.
- 7K optionally selects `sensor-lis3dh` on marked, verified I2C bindings
  at 0x18/0x19. Check identity, configure 100 Hz normal 10-bit mode,
  +/-2g, BDU, 4 mg/LSB. Drain old data before wake; check configuration
  and data-ready, then burst-read three axes after a 40 ms cooperative
  deadline. Power down before publishing the observation.
- 7L optionally selects `sensor-mpu6050` as the first six-axis IMU at
  0x68/0x69. Verify identity, 50 Hz filtered sampling, +/-2g acceleration
  and +/-250 degrees/s angular rate; no DMP/FIFO/interrupts. After a
  120 ms cooperative wake/settling deadline, validate power/configuration
  and read the coherent 14-byte data frame, returning the requested
  three-axis vector using integer conversion. Then enter sleep.
  Separate vector requests create separate fresh measurements.
- Both providers borrow the explicitly opened native I2C bus and retain
  no sample history. Caller-owned driver context ceiling 96 bytes each.
  No tasks, application heap, background sampling, float, sensor fusion,
  board-axis remapping or automatic wake interrupt. Unlike autonomous
  single-shot environmental sensors, the motion sensors remain awake
  until the caller completes or closes the session; callers MUST revisit
  the deadline or close. Late (>1 s) reads and transfer errors attempt
  standby, and uncertain standby prevents new activation. Failed close
  retains the device reservation and handles. A wrong pending kind or
  reversed clock leaves the pending request intact for correct completion.
- `eg_motion_delta` compares two caller-provided valid acceleration
  observations of the same device/frame with threshold and elapsed-time
  guards. It returns an axis mask and peak delta, not inferred orientation,
  velocity, hardware wake or automatically queued events. No global
  history, interrupts or periodic motion processing. Wake policy remains
  with Power Manager; automatic sleep for these providers is deferred.
- Two f4r0 native synthetic cases compile motion and all three existing
  environmental drivers on one bus; no larger matrix than necessary.
  Initial size gates: measured 7G-7I coexistence baseline plus 12 KiB
  image/bin and 1 KiB static DIRAM (run 52384865917). Existing gates stay
  unchanged. Host tests cover shared raw I2C, coherent signed vectors,
  delta threshold, clipping, wrong kind/time, readback, standby, late
  completion, cleanup quarantine and invalid vector shape/range.

## 7M-7O - Electrical monitoring and expansion

- 7M: optional `sensor-ina219` at 0x40-0x4f. Explicit board
  `shunt_milliohms` (integer 1-1000) is mandatory; resistor sizing and
  hardware limits remain a board responsibility. Triggered single-shot
  shunt and bus conversion, 25 ms cooperative deadline, signed current
  (mA), bus voltage (mV) and signed bus power (mW). Readiness, overflow,
  config, range and late-result checks; no calibration-register writes
  or battery-manager replacement. Each scalar request is a fresh
  conversion. Return to checked power-down on completion or close.
- 7N: optional `gpio-mcp23017` at 0x20-0x27. The verified board provides
  explicit 16-bit `input_mask`, `output_mask` and `initial_mask`;
  direction masks must be disjoint, nonempty together, and initial high
  bits must belong to outputs. Require a dedicated expander in known
  reset BANK=0 sequential register mode, all pins input, no inversion,
  pull-ups or interrupts. No writes on open. Local pins 0-15 are NOT
  native GPIO IDs; individual task-owned leases authorize reads/writes.
  Preload board-approved latch level before enabling an output, preserve
  other pin bits and check readback; release/close returns outputs to
  high impedance. External bias must establish any required inactive
  state. No automatic reset, pin scan, interrupts or output restoration.
- 7O: optional `onewire-native` standard-speed transport plus
  `sensor-ds18b20` temperature provider. Use a dedicated, verified
  output-capable GPIO with direction=output, initial=1, pull=none and
  active_low=false (implemented only as open drain, never push-pull).
  External pull-up to appropriate GPIO voltage and a separately powered
  single DS18B20 are required; no parasite power, strong pull-up,
  multidrop search, overdrive or automatic enumeration. Check ROM
  family/CRC and external power on open, use addressed conversion,
  observe busy and ready, then validate scratchpad CRC and signed
  temperature in millidegrees C. Deadline 800 ms, expiry 1 s. Bounded
  software slots, short critical sections under 80 us nominal; no
  RMT allocation or background polling. Hardware waveform, clock
  scaling compatibility and electrical qualification remain pending.
- INA219 and MCP23017 borrow the existing opened I2C bus; DS18B20 owns
  only its dedicated GPIO. No persistent settings, global sample cache,
  application heap, task, queue, PSRAM, display or network dependency.
  Caller-owned 32-bit context limits: INA219 96, MCP23017 120, raw
  1-Wire 72 and DS18B20 104 bytes (includes its raw transport).
  Board record size and existing manager layout are unchanged. Failed
  cleanup retains uncertain hardware ownership. Conservative automatic
  sleep exclusion remains until 7S-7U.
- Two headless synthetic f4r0 CI jobs cover all eight environmental,
  motion and electrical providers together. Limits use verified
  environmental baseline (run 52384865917) plus 24 KiB image/bin and
  2 KiB static DIRAM, including the 7J-7L group. Prior gates unchanged.
  Host tests exercise both generated target boards, shared raw I2C,
  signed measurements, invalid conversion status, pin authorization,
  latch order, high-Z cleanup, simulated 1-Wire slots and CRC errors.
  Fixtures are compile/test descriptions, never flashable boards.

## 7P-7R - External RTC and GNSS

- 7P adds the common `eg_utc_t` calendar and optional `rtc-ds3231`
  provider at address 0x68, on an explicitly marked verified I2C
  binding. Borrow the existing open bus, with no scanning, alarm,
  oscillator or register-data writes. One coherent calendar burst and
  status/control read validate BCD, 12/24-hour mode, leap dates, the
  oscillator-stop flag and disabled backup oscillator. Time is valid
  only for a provisioned RTC in UTC, years 2000-2099; do not clear an
  invalid oscillator flag or automatically set system time. The board
  must avoid address conflicts (MPU6050 can use 0x69, or a separate bus).
- 7Q adds optional `gnss-nmea`, dedicated verified RX-only native UART
  at board-selected 4800-115200 baud. Standard 8N1, no receiver commands,
  scanning, configuration, worker or application queue. Caller drives
  nonblocking polls, max 128 bytes per call, one 96-byte incremental
  line, XOR checksum and strict fixed-point parsing of RMC and GGA.
  Noise, truncated frames, malformed fields and oversized lines cannot
  publish a new observation. Poll at least every 250 ms and more often
  at higher traffic rates; a full read or poll gap discards backlog and
  invalidates observations until the ring catches up. Existing native
  UART driver allocates its 256-byte RX ring only while open.
- 7R exposes caller-owned coherent position/time snapshots with explicit
  validity, receipt timestamp, signed degrees E7 coordinates, optional
  mm/s speed, millidegree heading, mm altitude and satellite count/fix
  quality. Only valid RMC supplies date/time and position; matching valid
  GGA (same millisecond, compatible coordinates and bounded arrival age)
  adds altitude/quality/satellites. Missing fields stay unavailable;
  zero remains valid. Reject invalid/no-fix, estimated/manual/simulated
  solutions, malformed coordinates/dates, duplicate epoch freshness,
  clock reversal, stale data (>2 s) and receiver/UART errors. UTC is
  interpreted as 2000-2099, without leap-second normalization, and is
  never automatically trusted as system time. No maps, tracks, assistance,
  GNSS transmit, large satellite buffers or persistent receiver state.
- RTC and GNSS are explicit peripheral sessions. Native bus/controller
  ownership and cleanup are preserved. Closing GNSS releases the
  UART and clears its fix, not the receiver's physical supply. No
  assumption about enable GPIO, standby protocol or hardware power
  rail; the board remains responsible for physical supply. Automatic
  sleep is conservatively excluded, and broader power coordination
  remains for 7S-7U. Typed calendar and fix APIs avoid extending the
  common scalar/vector record or falsely re-stamping cached data.
- Caller-owned 32-bit context ceilings: DS3231 96 bytes; GNSS 256 bytes
  including parser, snapshot, GGA metadata and UART wrapper. No new
  global buffers or tasks. Two f4r0 native synthetic CI cases include
  the full prior electrical composition and both new drivers. Budget
  reference is the measured 7M-7O electrical build (run 52400584558
  successful target jobs), plus 32 KiB image/bin and 4 KiB static DIRAM
  including native UART and both providers; all earlier gates unchanged.
  Host tests exercise actual driver ownership via SDK stubs, RTC status
  and calendar faults, split NMEA framing, checksums, zero/negative
  coordinates, optional fields, matching timestamps, invalid/stale fixes,
  backlog discard and cleanup quarantine. Hardware qualification remains
  pending; fixtures must not be flashed.

## 7S-7U - Power coordination, diagnostics and reference tools

- 7S adds opt-in `peripheral-power` (requires existing Power and
  Peripheral Managers). The existing Normal/Power Saving setting and
  temporary Performance holds are unchanged. No new locks, tasks, sleep
  scheduler, automatic hardware start/stop or rail assumptions. The
  reviewed provider compositions permit native light/deep sleep only
  after the existing authoritative guard confirms all sessions closed,
  cleanup certain, peer managers quiescent and registry claims absent.
  Pending conversion, active UART, PWM/PCNT or raw 1-Wire ownership and
  quarantined failures all inhibit sleep. No implicit cancellation, no
  wake source changes, no physical receiver power switch. Power Saving
  OFF still blocks automatic light sleep; PSRAM and unreviewed modules
  retain their existing conservative exclusion. Operations can use
  existing caller-scoped Performance holds if actually needed.
- 7T adds independent `peripheral-diagnostics`: read-only caller-owned
  aggregate (configured/provider count, availability counts, active and
  quarantine masks, readiness/quiescence) and per-device (immutable
  descriptor, availability, supported measurement mask). No probing,
  periodic updates, logging, global history or extra error buffer;
  existing session cleanup_error and native driver diagnostics retain
  actual failures. Native GPIO output is not advertised as a readable
  measurement. Masks use generated board device indices.
- 7U adds independent `peripheral-tools` (requires existing reference
  tools and peripheral diagnostics). Preserve existing tool IDs 1-3,
  add-on IDs 0-1, and persisted settings schema. New add-on ID 2
  "Peripherals" has only the supported tools, no mandatory driver
  dependency or startup action. One foreground-only scratch union
  reuses selected driver contexts, <=384 bytes static on 32-bit targets
  when full, status-only uses two pointers; no new stack/task/heap pool.
  Existing native SDK allocations occur only on explicit session open.
  Logical device IDs and typed arguments are validated before hardware
  activation, use existing manager leases and one cooperative deadline,
  unwind on completion/error/cancel and preserve quarantine on failure.
  On an I2C device the tool opens its own verified parent only when free;
  another owner's bus is never borrowed without a handle or closed.
  Raw native GPIO must be explicitly marked and uses a catalog provider
  only when both the GPIO driver and peripheral-tools are selected.
  GPIO direction and MCP23017 authorization masks are not changed.
  No arbitrary pin configuration, persistent calibration writes or
  probing; calibrated ADC values use the existing native ADC provider.
- Headless typed invocation (or existing optional tool console) uses
  the following stable IDs and arguments. Results are scalar and never
  imply a stored stream. The existing display UI can list these tools
  and marks them as requiring arguments; no new argument-editor UI.

| ID | Tool | Arguments and result |
| --- | --- | --- |
| 4 | Peripheral Status | TEXT device ID; returns availability enum (0 unavailable, 1 unconfigured, 2 unsupported, 3 missing provider, 4 idle, 5 active, 6 quarantined). |
| 5 | Sensor Readings | TEXT ID, U32 measurement kind (enum eg_measure_kind_t); for vector axis use kind + 256*axis (axis 0/1/2). Returns signed fixed-point measurement, <=1 s deadline. |
| 6 | GPIO Control | TEXT ID, U32 selector pin*4+operation, local MCP pin 0-15 or native pin selector 0; op 0 read, 1 drive inactive/low, 2 drive active/high. Explicit output operation holds up to the cooperative 100 ms deadline, then returns high-Z; callers MUST pump or cancel promptly. Not a persistent output setting. |
| 7 | Analog Monitor | TEXT ID, U32 measurement kind 5 voltage mV, 6 current mA, 7 power mW; ADC or INA219 as supported. |
| 8 | GNSS Status | TEXT ID, U32 selector 0 fix bool, 1 lat E7, 2 lon E7, 3 altitude mm, 4 speed mm/s, 5 heading mdeg, 6 satellites, 7 quality; cooperative 10 ms polls, at most 5 s acquisition; no continuous sampling. |

- Native target fixtures add these optional services to RTC/GNSS and
  previous I2C/1-Wire providers plus two marked GPIO bindings. Existing
  RTC/GNSS reference run 52403526831 measured both target builds; new
  ceilings include existing native PM/tool runtime and GPIO. Initial +40 KiB
  image/bin and +10 KiB static DIRAM were sufficient on S3; P4 correction
  and measured closure fences are documented below. Earlier gates unchanged.
  Tests cover
  opt-in sleep admission with active/quarantined sessions, missing
  providers, explicit tool invocation, signed scalar selection,
  exclusive bus claims, cancellation and output release, GNSS success
  and timeout, and failed cleanup. No fixture is flashable; physical
  sensor timing/power qualification and further validation remain.

## 7V-7X - Edge cases, measured budgets and closure

- 7V extends the fault and lifecycle regression suite: readiness revoked
  during a pending conversion, error before sampling with an opened I2C
  parent, GNSS scalar timeout and UART read failure. Each clean failure
  releases its own session and claims, does not touch an unrelated
  owner, and permits the next invocation. Failed cleanup continues to
  quarantine and prohibit sleep. Existing cancellation, ADC/battery
  sharing, PWM/backlight separation, resource conflict, stale and invalid
  sample, and parser tests remain in the full host suite.
- 7W pins all 18 Stage 7 native configurations to measured image, binary
  and static DIRAM values from CI run 52413787664, commit
  d6ce9507002b4d5dcfc97235ddf956cdfd012222. All 153 other jobs succeeded;
  the combined P4 peripheral-tools job linked successfully but exceeded
  the initial size budget. Its full optional composition measured 301584
  binary, 301236 image and 80994 DIRAM bytes (44880, 44858 and 11680 bytes
  above RTC/GNSS respectively). The aggregate includes native PM sleep
  code, existing Tool/Add-on runtime and GPIO in addition to peripheral
  coordination and reference tools. S3 measured 272192 binary,
  272063 image and 59459 DIRAM bytes and met its original ceiling.
  Only the P4 combined case is corrected to +46 KiB image/bin and
  +12 KiB DIRAM versus RTC/GNSS. The closure verifier further caps each
  of the 18 cases at measured +4096 image/bin and +512 DIRAM bytes or
  its existing limit, whichever is lower. No other previous gate is relaxed.
  These are linked static section measurements (DIRAM includes code),
  not runtime heap high-water or physical power measurements.
- 7X adds two additional f4r0 configurations per target: status-only
  headless tools without any physical provider, and reference tools
  with native ADC/PWM/pulse, battery ADC, backlight PWM and display/touch
  power coordination. Existing synthetic coexistence fixtures are reused,
  never published as flashable firmware. The new cases use the closest
  measured manager/coexistence build as reference. Status-only permits
  +24 KiB image/bin and +2 KiB static DIRAM; the coexistence case permits
  +40 KiB image/bin and +12 KiB DIRAM because coordinated native sleep
  was not linked in the prior native peripheral coexistence case. These
  are initial limits for the added CI jobs, not measured growth. Minimal/default composition, persisted schema
  and earlier Stage 0-6 gates are unchanged. Sleep admission remains
  explicitly opt-in and excludes unreviewed services.
- No new firmware task, polling loop, global state, queue, heap pool,
  PSRAM requirement, driver or mandatory feature is introduced during
  closure. Only explicitly selected board-defined providers operate.

Physical qualification is a separate next-board activity: verify routing and
voltage levels against the actual board, sensor identity and data accuracy,
native ADC calibration and battery contention, PWM/backlight and PCNT behavior,
I2C/1-Wire signal timing, GNSS UART backlog and fix freshness, measured
light/deep-sleep current and wake behavior, repeated open/close heap high-water,
and physical receiver supply policy. Do not flash synthetic fixtures.
Native CI and host stubs are not evidence of physical hardware qualification.

## Completed groups

| Group | Scope |
| --- | --- |
| 7A-7C | Complete: manager, board catalog, measurement/lifecycle contract |
| 7D-7F | Complete: native ADC, PWM and pulse measurement |
| 7G-7I | Complete: SHT31, BME280 and BH1750 environmental sensors |
| 7J-7L | Complete: XYZ motion contract, LIS3DH and MPU6050 |
| 7M-7O | Complete: INA219, MCP23017 and native 1-Wire/DS18B20 |
| 7P-7R | Complete: DS3231 RTC, UART NMEA GNSS and explicit UTC/fix reporting |
| 7S-7U | Complete: optional power coordination, diagnostics and reference tools |
| 7V-7X | Complete: fault/lifecycle verification, measured regression budgets, optional composition closure |

Physical hardware qualification and additional board-specific sensor drivers remain later work.
