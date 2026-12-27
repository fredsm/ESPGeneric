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

## Verification

Run `python -m unittest discover -s tests -v` and the existing native CI matrix for ESP32-S3 and ESP32-P4. Synthetic host C tests compile and exercise the same board component with populated and empty tables. Native builds and size checks are separate from testing physical wiring; do not flash synthetic fixtures.

See [board profile design](board-profiles.md) and [architecture](architecture.md).

Driver host tests compile the same driver, resource, board, manager lifecycle and event components for both target definitions. Scenarios include denied routing, conflicting and full resource batches, same-owner collision, duplicate binding, shared-bus arbitration, clean rollback, failed cleanup, and dependency retention in safe boot. They are synthetic and must never be flashed.
