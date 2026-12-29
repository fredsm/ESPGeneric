# Stage 8 - System services and management interfaces

Optional management on ESP32-S3 and ESP32-P4, including generic headless
f4r0 builds. Existing system, configuration, connection, storage, power,
tool, UI, add-on and peripheral managers retain authority. Management
interfaces request operations; they never expose arbitrary hardware or
create another resource ownership hierarchy. No default network service.

## 8A-8C - Management foundation

- Select the independent `management` feature in either build mode.
  The default minimal preset is unchanged. It selects no radio, IP stack,
  serial, display, tools, storage, power or PSRAM dependency. The optional
  boot lifecycle entry uses manager ID 20 and capability bit 26 without
  expanding either registry. It is skipped in safe boot, and optional
  failure does not block required managers.
- 8A defines a bounded immutable operation catalog (up to 32 operations,
  stable nonzero 16-bit IDs, unique names, group, read/write class, required
  readiness mask, exact input size and maximum output size). No dynamic
  registration, allocation or physical resource claims. The first real
  operation (ID 1, capabilities, system/read) reads the existing registry,
  returning four little-endian u32 masks: silicon, board, compiled, ready.
  This is an internal operation contract, not an HTTP wire protocol.
  System information, time and broader diagnostics follow in 8D-8F.
- 8B uses exactly one caller-owned cooperative request slot with 64-byte
  input and 64-byte output; no background task, timer, queue or new
  scheduler. An accepted explicit submit copies the request and returns
  a nonzero boot-local token. The caller drives pump on the owner task;
  one pump executes at most one bounded synchronous handler. Long work
  must delegate to the existing functional manager and return its token,
  not block waiting for the owner. Query copies a standardized result
  (state, operation, token, admission code, native handler error and
  bounded value). Terminal results are retained until the next accepted
  request; rejected requests do not replace them. Cancellation discards
  pending, unexecuted work only; handlers are never preempted. Tokens do
  not wrap or alias across shutdown/reinit of the same context. Request
  bytes and invalid/error output are cleared. Caller buffers must not
  alias the management context. Mutating calls reject event dispatch and
  recursive handler entry. No cross-task or ISR API is provided.
- 8C validates a master local enable flag and independent group masks.
  Groups are system, configuration, connectivity, storage, power, tools,
  peripherals and add-ons; writes require the corresponding read group.
  Default is local system read only. Explicit trusted firmware can change
  the volatile policy; remote or unknown source values are always denied.
  Policy and capability readiness are checked again before dispatch.
  This C API is not authentication, and a transport must never label an
  unauthenticated request as trusted local. Network/authentication,
  persistence of management preferences, serial/UI endpoints and remote
  provisioning are deliberately not implemented in this group.
- Boot-owned context and catalog are in app_main. The existing UI owner
  loop can pump pending management work when selected; there are no
  producers yet. Headless builds do not retain a task just for an inactive
  service (future local/remote frontends must explicitly drive the same
  owner boundary). A composed Power Manager keeps its previous native
  admission policy; pending, running or not-ready management work blocks
  sleep through the existing lifecycle guard. Idle management adds no
  sleep lock, activity polling or power hold. Shutdown discards unexecuted
  work, clears readiness and does not stop unrelated services.
- 32-bit resident context ceiling 224 bytes, immutable descriptor ceiling
  24 bytes; one bounded caller-owned result, no new heap allocation.
  Native CI adds four f4r0 cases: management-only and management plus
  existing power/connectivity/storage/tool/peripheral services on each
  target, using the existing synthetic services fixture. Initial gates
  are the measured minimal/services images from fully green Stage 7 run
  52417863306 (commit 7ec46107bb1054f67182678cfd4d2d23e1fe85a7), +8 KiB
  image/bin and +512 bytes linked DIRAM. All previous gates are retained;
  synthetic fixtures are not published as flashable firmware.
  Host tests exercise absent dependencies, invalid descriptors, strict
  request/response bounds, copied payload, cancellation, policy and
  readiness revocation, reentrancy, event dispatch, safe boot, shutdown
  and boot-local token exhaustion. Native build and physical hardware
  qualification remain separate gates.

## Remaining groups

| Group | Scope |
| --- | --- |
| 8A-8C | Management foundation, cooperative execution and access policy |
| 8D-8F | System information, time, health and diagnostics |
| 8G-8I | Configuration, persistence and local management interfaces |
| 8J-8L | Versioned API, access policy, authentication and provisioning |
| 8M-8O | Optional native HTTP/HTTPS server, connection and power coordination |
| 8P-8R | Optional lightweight Web Panel |
| 8S-8U | Controlled remote tools, storage integration and reference tools |
| 8V-8X | Edge cases, measured memory budgets and closure |

Automation/scheduling remain Stage 9; OTA, firmware distribution and
rollback remain Stage 10.
