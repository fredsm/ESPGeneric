# Stage 1 — board profiles and hardware abstraction

## 1A–1C: schema, validation and native bindings

- **1A:** Add v2 schema with physical identity, routing reference, logical GPIO/I2C/SPI/UART devices and controller declarations. Preserve v1.
- **1B:** Validate exact fields, target-specific native controller limits, ownership conflicts, safe pin eligibility, directions, device addresses, rates, driver identifiers and references on the host.
- **1C:** Generate immutable named interface/device records and resource masks, exposing a small C lookup API. No allocation, new task, JSON parser or hardware initialization. Unverified profiles remain default-deny.

The standard native build selection remains unchanged. Synthetic fixtures exercise both targets without claiming actual board routing. The default generic reference boards continue using v1. The common driver lifecycle is defined below; real hardware drivers and board qualification remain later Stage 1 work.

## 1D–1F: common driver lifecycle and resource ownership

- **1D:** Common synchronous start/stop contract with caller-owned state, explicit operation errors, separate cleanup errors and mandatory unwind callback. No dynamic registry or runtime driver discovery.
- **1E:** Build resource batches from actual immutable board bindings; recheck pin direction and controller permission; acquire atomically before callbacks; reject conflicts, including pre-existing same-owner claims. Release exact claims only after hardware is confirmed stopped. A failed start with successful unwind can be explicitly retried. Failed cleanup retains claims and is not retried automatically.
- **1F:** GPIO and UART are exclusive. An I2C/SPI bus manager owns its controller and common signals; each device attaches to that specific active bus, and SPI devices separately own chip select. A 32-bit board-device membership mask rejects duplicate attachments; the transaction guard excludes concurrent or nested same-bus requests without locks/tasks in the single-owner-task model. Failed device cleanup quarantines the bus, retains its membership and prevents new traffic or attachments. A live bus cannot stop while clients are attached.

The native `eg_driver` component has no hardware SDK dependencies, globally allocated handles or default runtime activation. It is compiled by the native matrix, but no driver contract code is referenced by the default application. Bindings use real board-table IDs and driver IDs; the compile-time composition resolver remains authoritative for provider selection. Later real hardware managers explicitly supply the callbacks and storage. The existing Stage 0 software loopback remains unchanged.

### Manager integration

Resource registry and bus managers are declared dependencies. Drivers with possible hardware side effects must invoke `eg_driver_start_bus` or `eg_driver_start_device` in the lifecycle manager's **start** callback (not init), and `eg_driver_stop` in stop. A failed driver start attempts local unwind; a subsequent manager stop reports the retained cleanup error without retrying the unsafe cleanup. This lets the existing lifecycle retain transitive dependencies and enter safe mode. Grouped managers must also handle partial multi-handle startup in reverse order. No hardware readiness should be set before successful start, or remain set after failed cleanup.

Caller-owned handles must be initially zeroed and must not be copied, moved, reinitialized, or used from another task/ISR while bound. Callbacks must not manipulate claims directly or re-enter lifecycle operations. Shared-bus drivers perform actual transfers via their parent bus implementation under a successful begin/end guard; the framework does not configure SDK buses or perform transfers. Callbacks may use the guard during start and stop. A callback must complete its transaction before returning; abandoned transactions quarantine the binding and bus until reboot/recovery. No automatic hardware probing or reset.

## 1G–1I: native logical GPIO driver

- **1G:** Opt-in `gpio` driver component wraps the pinned ESP-IDF GPIO API on S3 and P4. Selecting it compiles and links the callable API without opening any pins. Existing builds omit this module.
- **1H:** Resolve GPIO by board logical device ID only, acquire its exclusive pin via `eg_driver`, apply board-approved direction and pull configuration, preload the physical initial level before enabling output, and provide synchronous input reads/output writes with active-low conversion. No raw-pin API, runtime direction changes, polling, interrupts, or debouncing.
- **1I:** Check SDK pin validity, verified v2 routing, matching driver kind and active resource ownership before SDK access. Return native errors, roll back partial initialization, disable pin direction/pulls/interrupts on close and retain claims if cleanup fails. Tests inject SDK failures, check operation order, duplicate claims, invalid direction/identity, stale ownership and generic denial.

The adapter does not guarantee electrical glitch freedom during silicon boot or across special pin multiplexing/hold states. Board profiles must verify actual reset levels, external pulls, straps, flash/PSRAM pins, and peripheral safety before qualification. Closing leaves the pin disabled and floating (external circuitry determines its level); it intentionally does not use the SDK reset helper, which may enable internal pull-up. Output write failure is surfaced without releasing the claim; callers may explicitly retry or close. `gpio_get_level` exposes a digital sample, not a hardware error status or output-latch readback. Capability readiness remains separate from software inclusion.

Compile-only GPIO selection on unverified generic profiles is allowed for explicit development builds, but no logical GPIO can be opened. The two new native matrix cases use the existing minimal measured baseline and its limits as a conservative budget for the selected GPIO API, without changing any existing budget. No actual pin is activated by the generic app or CI; fake SDK C tests verify behavior on both target definitions.

## 1J–1L: native shared I2C master

- **1J:** Optional `i2c` transport links the modern ESP-IDF v5.5.2 I2C master API (not legacy I2C). Explicitly open a verified logical HP interface, using its controller 0/1, SDA/SCL and declared bus rate (up to 400 kHz). External pull-ups are required; no implicit internal pulls, bus scan, probe, or autonomous hardware activation.
- **1K:** One caller-owned bus handle owns its controller and two pins via the common atomic resource batch. Individual device handles register board-declared unshifted 7-bit addresses, matching the exact bus and expected driver ID. Duplicate logical devices are denied, same addresses are allowed only on separate buses. No arbitrary-address API. Bus teardown waits for explicit client teardown (returns an error while attached; no blocking wait or implicit cascade).
- **1L:** Synchronous write, read and repeated-start write/read use caller buffers with a combined 256-byte ceiling and a finite 1–1000 ms SDK wait timeout. The existing single-task transaction guard prevents overlapping same-bus requests. Native errors are propagated, including timeout/NACK; read buffers may be partially updated on failure. No wrapper retry, polling, staging buffer or async callbacks. Clean failure unwinds bindings; a failed native remove/delete retains the handle, claims and dependencies and quarantines the affected bus. Ownership is checked before SDK operations, including cleanup.

The adapter itself does not allocate heap, install a task, or introduce a second bus registry. Native ESP-IDF allocates its required bus/device state, interrupt, semaphore and synchronous queue resources **only when opened**. The native implementation owns its internal failure cleanup before a handle is published. No claim of zero SDK heap at runtime is made. The SDK wait is tick-based and applies to native operations, not a strict wall-clock deadline; its synchronous implementation may internally reset the hardware FSM after an error. Device registration/removal use the native lock, so no concurrent direct SDK access is permitted. Physical pull-up sizing, signal integrity, clock stretching, device-specific limits, and native failure cleanup still require qualification on actual boards.

Use the board's device driver ID `i2c` for generic transport, or a selected device driver declaring the I2C binding kind and requiring `i2c` in its module dependencies. The caller must respect build selection and lifecycle policy. The generic application never opens an interface. CI adds both I2C-only linked builds and fake SDK host tests. New I2C-only cases use the existing measured minimal baselines with initial limits of +32 KiB image/bin and +4 KiB linked DIRAM for the native SDK and adapter; no existing case limits change.

## 1M–1O: native shared SPI master

- **1M:** Optional `spi` transport wraps the pinned ESP-IDF general-purpose SPI master on S3 and P4. Explicitly open a verified logical interface (native hosts 1 or 2), using SCLK and at least one of MOSI/MISO. DMA, dual/quad/octal modes and automatic activation are excluded.
- **1N:** Shared bus ownership and individual exclusive hardware CS claims use the common driver contract. Device mode, polarity and maximum rate come from verified bindings; the actual SDK clock must not exceed the declared maximum. The native host slot limit is checked before registration. No implicit cascade on bus close; native removal failure or ambiguous SDK registration failure quarantines the bus and retains claims.
- **1O:** Bounded synchronous full-duplex or single-direction transactions of 1–64 bytes, with finite 1–1000 ms result wait (at least one SDK tick). One native queue slot and persistent, aligned 64-byte TX and RX staging arrays per opened bus prevent a timeout from retaining anyone's caller buffers. After timeout, only a drain on the original device can recover the pending transaction; received data is discarded, never retransmitted. While pending, the bus remains guarded and lifecycle changes are denied. An unexpected result/error quarantines it. Independent buses remain usable.

Caller-owned bus/device storage must remain valid and unmoved, as for other drivers; the bus and staging storage must be in internal RAM. The wrapper has no heap allocation, worker task, DMA or dynamic registry. The SDK allocates its required resources only when opened. The wait is tick-based rather than a hard real-time deadline. CS routing/polarity startup and inactive levels, external bias, actual achievable clock and signal integrity must be qualified on actual boards; no glitch-free boot guarantee is made. Native SDK partial registration failures without a handle cannot be safely undone by the wrapper and require recovery/reboot.

Use device driver ID `spi` or a selected peripheral driver declaring the SPI binding kind and depending on the transport. Generic profiles never open a bus. CI adds both SPI-only linked builds and fake SDK host tests. New SPI-only size limits are +48 KiB image/bin and +6 KiB linked DIRAM versus the measured minimal reference, without changing existing budgets.

## Verification

Run `python -m unittest discover -s tests -v` and the existing native CI matrix for ESP32-S3 and ESP32-P4. Synthetic host C tests compile and exercise the same board component with populated and empty tables. Native builds and size checks are separate from testing physical wiring; do not flash synthetic fixtures.

See [board profile design](board-profiles.md) and [architecture](architecture.md).

Driver host tests compile the same driver, resource, board, manager lifecycle and event components for both target definitions. Scenarios include denied routing, conflicting and full resource batches, same-owner collision, duplicate binding, shared-bus arbitration, clean rollback, failed cleanup, and dependency retention in safe boot. They are synthetic and must never be flashed.
