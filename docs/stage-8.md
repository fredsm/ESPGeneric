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
- 32-bit resident context ceiling 160 bytes after Stage 12U, immutable descriptor ceiling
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

## 8D-8F - Optional system information, time and diagnostics

- 8D adds independently selected `system-info` (requires only management
  and existing core). Operation ID 2, identity, selects a single bounded
  immutable project/version/SDK/board/variant/target/architecture field;
  no full device MAC or credentials. ID 3, health, returns a 48-byte
  explicit little-endian record containing monotonic uptime, reset reason,
  configured flash/PSRAM MiB, verified routing/native radio flags and
  existing on-demand internal/PSRAM heap totals, free, minimum and largest
  blocks. Configured memory is not physical discovery. No polling task,
  stored snapshot, new hardware dependency or heap buffer.
- 8E adds `system-time` (requires management only), a 24-byte ceiling
  for boot-local time provenance. Native POSIX wall clock is set only
  on explicit trusted owner-task acceptance; the monotonic uptime used
  by all existing deadlines remains unchanged. UTC epoch microseconds,
  range 2000-2099, no leap-second normalization or timezone database.
  Boot/shutdown do not set the native clock. Time begins unavailable even
  if native RTC retained an old value; explicit manual input or fresh
  observation establishes the source and acceptance uptime. Reject
  invalid, future or older-than-two-second observations, reverse
  monotonic time, overflow and failed native setter. Observations are
  age-adjusted within the bounded window. On-demand status detects
  native clock jumps outside a two-second tolerance and does not report
  a valid provenance snapshot in that case. A valid flag means an
  accepted local observation, not authenticated clock correctness.
- When already-selected RTC or GNSS drivers coexist with system-time,
  small adapters borrow the caller's existing open DS3231 session or a
  fresh GNSS snapshot and convert its validated UTC calendar using
  existing calendar validation. No opening or closing, polling receiver,
  bus claim, clock/oscillator write or receiver command. Caller explicitly
  accepts the observation or discards it. No forced RTC or GNSS selection.
- Optional `time-sntp` selects system-time and the existing IP stack.
  No default server, DNS, Wi-Fi activation or background SDK SNTP
  synchronizer. Caller owns an already-ready uplink lease, supplies a
  numeric IPv4 server and drives one nonblocking UDP query over native
  lwIP sockets. Bound source address, connected peer/port 123, random
  originate correlation, exact 48-byte packet, version/mode/leap/stratum,
  receive/transmit timestamp and era validation. Max two seconds monotonic
  from start; route/address/generation changes, malformed replies,
  timeout or cancellation close the owned socket. Failed close quarantines
  the caller's context. No retry, socket task or persistent session.
  Successful query produces only an observation (server transmit time,
  not a high-precision adjusted NTP estimate); a separate explicit
  accept sets the native clock. SNTP, RTC and GNSS are not authenticated
  time sources; no TLS validation bypass or security trust is implied.
  Caller must pump/cancel before releasing its own lease. Composition
  with time-sntp remains conservatively excluded from native sleep until
  socket ownership is integrated with the later management server.
- ID 6 exposes the 18-byte time status (UTC epoch us, age since accepted
  sample us, source, validity); ID 7 sets manual UTC epoch us from an
  exact 8-byte LE argument, with no result bytes. Existing policy denies
  writes by default; only an explicit trusted local firmware policy
  may authorize it. Time service shares existing management boot and
  shutdown; no new manager ID or capability bit.
- 8F adds separately selected `system-diagnostics`, caller-owned 30-byte
  overview (boot state, manager/claim counts, config status/error,
  event drops/count, active/failed/blocked/retained manager masks,
  config write eligibility) and 6-byte manager-ID detail (state and
  error). Reads existing lifecycle, resource, event and configuration
  structures exactly once, no log ring, probes, retry or recovery
  action. Cleanup failure appears in both failed and retained masks.
  ID 4 overview and ID 5 one-byte manager selector are system/read.
  No new history, flash writes, raw pins, secrets or always-on sampler.
- Four f4r0 compositions per target: service-only, existing management
  services coexistence, RTC/GNSS fixture and network/SNTP. Baselines
  measured on green CI run 52430471459; image/bin growth limits 8 KiB,
  8 KiB, 16 KiB, 32 KiB respectively, linked DIRAM 512, 512, 1024,
  2048 bytes. Network case includes the native socket path, not a
  measured runtime heap guarantee. Previous gates unchanged. Optional
  SNTP context <=48 bytes on 32-bit, stack packet <=49 bytes. Native
  socket allocations only on explicit request; no PSRAM requirement.
  Host stubs cover source conversion, stale/invalid samples, native
  clock jumps/errors, network timeout, stale routes, nonce mismatch
  and cleanup quarantine. Real-clock/RTC/GNSS/network qualification
  remains separate from native builds and host regression tests.

## 8G-8I - Configuration, persistence and local management

- 8G independently selects `management-config` (requires management only).
  Operation 8, config, reads a ten-byte snapshot of the existing core
  configuration: supported schema, load status, write eligibility,
  saved safe-boot, boot-report, power-saving booleans, and signed NVS
  error as four little-endian bytes. No reload, file browsing, secrets,
  credentials, persistent shadow or additional hardware dependency.
  Config reads are enabled at boot only with this feature; management
  writes remain denied by default.
- 8H operation 9, config-save, takes exactly six bytes: three expected
  saved booleans followed by three replacement booleans, in the same
  order as the snapshot. Strict validation and compare-before-save
  reject invalid or stale input, and invalid/unsupported/unavailable
  storage stays read-only. Explicit trusted owner-task write policy is
  required. Use the existing `eg_config_save` adapter, partition,
  namespace and record schema (v1/v2 compatibility retained): return
  one byte EG_SAVE_OK/EG_SAVE_UNCHANGED on success; handler errors
  report blocked/stale/invalid or NVS failure. Unchanged saves perform
  no flash I/O. NVS errors quarantine subsequent writes until the
  existing boot reload; no retry, erase, format, migration or new
  partition. Settings take effect on next boot, like the existing
  console; there is no direct reset, live power/radio update, or
  automatic change to access policy. Power-saving flag can be stored
  for a later power-enabled build. The value comparison is not a
  revision counter; callers must stage against current saved values.
  Management access policy stays volatile until authenticated
  provisioning is designed in 8J-8L.
- 8I separately selects `management-local`, reusing management-config
  and the existing primary SDK serial-console. Commands: `manage list`,
  `manage capabilities`, `manage config`, `manage health`,
  `manage diagnostics`, `manage time`. The bounded fixed parser uses
  the existing 64-byte line buffer, owner task, and single request slot.
  List displays immutable catalog metadata and current admission
  status; reads submit/pump/query through management, return numeric
  code/native error plus explicit hex record bytes. Missing optional
  services return NOT_FOUND; busy or denied operations are not drained
  or retried. No arbitrary commands, writes, extra transport, task,
  polling, heap buffer or authentication claim. The original human
  readable config show/stage/save/discard commands remain unchanged,
  including safe-boot recovery while optional management is inactive.
  Physical console is a trusted local interface only, never a remote
  bridge. The same owner API is available without serial or display.
- Six native budget cases, three per target: configuration-only
  addition to system services, configuration with existing service
  coexistence, and local management with native console. Measured
  8D-8F references from run 52436631619 (all eight new service cases
  green; two unrelated display/touch infrastructure failures).
  Config cases add at most 4 KiB image/bin and 256 bytes linked DIRAM;
  local case includes the existing native console driver, 32 KiB
  image/bin and 8 KiB linked DIRAM allowance. No new resident context.
  Config-only retains existing management sleep guard; local console
  retains existing sleep exclusion. CI separately retries SDK image
  pulls at most three times before failing; compilation itself is
  never retried or ignored. Host tests exercise unchanged/invalid/
  stale edits, actual stub NVS commit/reload/failure, policy revocation,
  busy slot preservation, and optional parser isolation.

## 8J-8L - Versioned API, access policy, authentication and provisioning

- 8J optional `management-api` (requires only management) defines binary
  v1 request: version u8, operation LE u16, payload length u8 and exactly
  that many bytes (max 64). Reply: version u8, status u8, operation LE
  u16, native signed error LE i32, payload length u8 and bytes (max 64).
  Maximum frame sizes 68/73 bytes. Strict version, exact length, nonzero
  operation ID, code/error and output capacity; no C struct casts,
  dynamic buffers, JSON parser, session token, listener or dispatch in
  codec alone. No external result token; operations execute at most once
  synchronously on owner task. Existing raw REMOTE source remains denied.
- 8K separately selected `management-auth` adds one persistent remote
  credential and per-group read/write masks; all remote access denied by
  default. Masks are subset of known groups, write requires corresponding
  read. Effective admission is intersection with current owner policy
  and ready dependencies; boot still allows no owner writes. No
  management operation can change its own auth policy or credential.
  Only authenticated and authorized request is converted into an internal
  owner call, never an unauthenticated remote request. Submit/pump/query
  runs one existing slot synchronously; busy/event dispatch, insufficient
  response capacity and invalid payload never dispatch or drain unrelated
  pending work. Authentication checked every request; no session table,
  cookie, timeout service or clock dependency.
- 8L trusted local firmware provision/revoke API requires a quiescent
  management owner and writable existing core config. Provisioner must
  supply 32 bytes generated by a cryptographically secure random source
  (external trusted tool/physical provisioning, not a PIN/password; this
  layer rejects wrong length and all-zero only, cannot measure entropy).
  Use pinned SDK Mbed TLS SHA-256, constant-work verifier comparison and
  zeroize transient hash/record. No default token or raw token retained
  by firmware; caller owns credential input and must wipe it. One
  versioned 40-byte record in existing eg_config NVS partition, namespace
  management, key auth_v1: magic/schema/length, 16-bit read and write
  masks, 32-byte verifier. All-zero masks and verifier revoke access.
  Explicit rotation overwrites the old record; unchanged saves do not
  touch flash; invalid/unsupported/missing/unavailable fail closed and
  do not overwrite unknown data. Boot loads read-only when selected,
  auth failure never blocks existing local management. NVS failure
  quarantines remote access for current boot; if revocation commit
  failed, the previously committed credential may still exist on next
  boot. Revoke is confirmed only on successful save; no erase or
  automatic recovery. No flash encryption/physical tamper protection
  implied. Auth record does not alter existing core config schema.
- Authenticated execution requires a trusted transport assertion of TLS
  protection (clients must validate device identity); this is an
  internal contract, not TLS implementation or a public API yet.
  Never pass plaintext HTTP requests or unverified transport as TLS.
  Bearer tokens are not replay-resistant if stolen; issue only to
  trusted clients, use protected TLS and rotate/revoke on compromise.
  No automatic entropy peripheral activation, listener, default
  credentials, password reset, remote provisioning, serial credential
  echo or user-facing pairing screen. The first concrete protected
  endpoint/physical onboarding frontend follows in later groups.
- Six f4r0 cases on both targets: API codec, authentication, and
  authenticated services coexistence. Baselines from successful
  8G-8I native cases in run 52440357403. Codec +4 KiB image/bin,
  +256 bytes linked DIRAM; authentication includes native crypto
  dependency, +32 KiB image/bin and +2048 bytes linked DIRAM.
  Auth context <=52 bytes resident, no new task, PSRAM, app heap
  buffer or network stack. Existing crypto provider may use internal
  SDK locks/allocations during a synchronous hash. Owner's sleep
  guard remains; live server sleep coordination is deferred. Host
  mocks exercise strict frame validation, credential rotation/revoke,
  persistence/reload errors, scope intersection, denied TLS assertion,
  handler errors, busy slot preservation and output bounds. Native
  CI verifies linked SDK crypto; physical crypto/transport validation
  is separate.

## 8M-8O - Optional native HTTP/HTTPS server and coordination

- 8M `management-http` selects existing network and versioned management
  API, native ESP-IDF HTTPD only. No radio/provider, IP stack activation,
  task, socket, port or certificate at boot. Explicit trusted owner start
  on already READY STA/AP/Ethernet with current IPv4 address and dedicated
  lease; plain HTTP registers only GET /healthz (fixed "ok", never device
  details, credentials, management operations or redirects). One listener
  per context, one native client socket, one queued connection, bounded
  512-byte headers/64-byte URI, 2-second receive/send timeouts and one
  response per connection, no keepalive, websocket, file or CORS handling.
  Native HTTPD binds wildcard in pinned SDK; URI handlers check the
  accepted socket's local IPv4 (including IPv4-mapped IPv6) against
  selected interface, reject all others before returning data. This is
  destination-address filtering, not a socket-interface bind; a TCP/TLS
  handshake can still reach wildcard listener on other addresses. Use
  only trusted local networks, not exposed to public internet.
- 8N independent `management-https` requires HTTP lifecycle and existing
  auth. Native ESP HTTPS server, explicit caller-owned certificate/private
  key (max 4096 bytes each, immutable until confirmed stop; PEM lengths
  include terminator), no generated/default key, no HTTP downgrade. Start
  requires loaded non-revoked auth and ready manager. TLS 3-second handshake
  timeout, one client, native 10 KiB server stack while active, no session
  tickets. SDK dynamic TLS TX/RX buffer option and no client-side CA bundle
  in this opt-in composition; leave other builds unchanged. Native
  TLS record/handshake/HTTP parser heap is not a static memory guarantee.
  No actual certificate acquisition/storage or user-facing enablement
  in this group; clients must validate supplied device identity.
  POST /api/v1, exact application/octet-stream, 4-68 byte v1 body,
  Authorization Bearer followed by exactly 64 hexadecimal characters
  (raw 32-byte token). Reject chunked or oversized input, missing/invalid
  credentials and wrong local destination. Authenticated operation result
  is binary response (max 73 bytes); unauthenticated requests receive
  empty 401, unavailable/timeout 503, malformed input 400/415. No token
  in URI or application logs, no remote provisioning. SDK header buffers
  exist only for active session.
- Native HTTPD task never invokes owner managers. One bounded exchange
  (32-byte token, 68-byte request, 73-byte response) protected by SDK
  critical section; one binary semaphore allocated on explicit HTTPS
  start. Request body and owner wait each bounded to two seconds (native
  per-read timeout may extend body deadline by one call); no automatic
  retry. Owner claims pending exchange, authenticates and dispatches
  synchronously through existing management slot, then signals result;
  timeout before claim cancels and wipes input, in-flight timeout marks
  abandoned without touching owner buffers, completion wipes credential
  and drops abandoned response. A running operation cannot be preempted
  or rolled back by client timeout. Client must not blindly retry writes.
  Late semaphore wake is rechecked; stopping first closes admission and
  wakes pending handler before SDK stop. No extra application task.
- 8O manager uses one existing lifecycle/lease owner ID, depends on
  network and management, optional power dependency orders shutdown.
  Explicit start requires existing READY generation/IP, takes only
  dedicated lease (never sets mode or starts radio), then shared NO_SLEEP
  power hold if available. No performance boost. Owner pumps existing
  network events and rechecks lease/generation/IPv4 before dispatch;
  link/address change or network error stops service. Stop confirms
  native task/socket cleanup before releasing lease, then power hold.
  Failed native cleanup retains dependencies and quarantines service,
  blocks restart and sleep; no auto retry. Other owners are preserved.
  Idle registered service does not hold power or poll. UI owner pumps
  when active; headless owner may explicitly start/pump the same service;
  do not start from a blocking serial loop. No producer starts it yet;
  panel onboarding/enable/disable and certificates follow in 8P-8R.
- Six f4r0 native cases: HTTP-only +64 KiB image/bin and +2 KiB linked
  DIRAM; HTTPS system-services +384 KiB/+8 KiB; HTTPS coexistence
  with network, power, storage, tools and peripherals +448 KiB/+16 KiB
  relative to the measured network baseline in green run 52442189951.
  These initial gates include SDK HTTP/TLS and selected service code,
  not measured runtime heap. HTTP native measurements in run 52448382127
  were +53,872/+828 bytes (S3) and +57,856/+918 bytes (P4) bin/DIRAM;
  revise only the initial HTTP flash allowance from 48 to 64 KiB.
  Tighten HTTPS gates after native measurements in closure. Coordinator <=64 bytes and caller-owned HTTPS bridge <=240
  bytes on 32-bit, no permanent HTTPS bridge allocation in boot app.
  Host tests cover lease and stale generation/address, failed startup,
  failed cleanup, shared owners, optional power, and handoff cancellation
  before/after claim. Physical HTTP/TLS/connectivity and runtime heap
  high-water measurements remain separate qualification.

## 8P-8R - Optional lightweight Web Panel

- 8P independently selects `web-panel`, requiring the existing HTTPS
  transport only. A single embedded HTML/CSS/JS asset (under 8 KiB) is
  served at GET / on explicit panel start, never on plaintext HTTP or
  ordinary HTTPS-only start. The static public shell contains no device
  data or credential. Exact local destination check, no request body,
  no-store, nosniff, CSP with pinned script hash, no external assets,
  frame ancestors, navigation forms, CORS, cookies or session state.
  Native listener remains one client, one response per connection.
  Panel-only configuration reserves three URI handlers and 1024 header
  bytes for browser headers; normal HTTP/HTTPS limits are unchanged.
  Failed route registration rolls back the entire native start.
- 8Q browser uses existing POST /api/v1 exact binary frames for explicit
  read-only views: target/board, capabilities, health, diagnostics, time
  and saved settings. Missing/denied services are reported rather than
  selected implicitly. Credential entered manually, sent only in the
  HTTPS Authorization header; no stored token, URL token, cookies or
  automatic retry/polling. Lock and pagehide clear the password field,
  displayed data and cancel the outstanding browser request. Single
  in-flight fetch and six-second client deadline, bounded record
  validation and text-only result rendering. Browser must trust the
  supplied TLS certificate and match the device name/address. This is a
  read-only UI, not an alternative remote authorization policy; direct API
  calls still use the existing scoped owner/auth rules.
- 8R trusted application owner can explicitly call `eg_web_panel_start`
  with a zeroed existing HTTPS bridge and immutable caller-owned identity;
  the same network-generation and power coordination applies. No display,
  serial console, extra manager, task, polling or persistent TLS key.
  If serial-console is independently selected, physical local commands
  provide headless lifecycle control on the existing cooperative owner:
  `panel status`, `panel begin <cert bytes> <key bytes>`, repeated
  `panel cert <hex>` and `panel key <hex>` (max 24 bytes per line,
  length includes NUL for PEM; DER exact bytes), `panel token1 <32 hex>`,
  `panel token2 <32 hex>`, `panel provision`, `panel revoke`,
  `panel start sta|ap|eth`, `panel stop`, `panel clear`.
  Token must be externally CSPRNG-generated (32 bytes). Provision
  explicitly persists only the existing verifier with read-only system
  and available config groups; no write grants. Token halves and parser
  lines wiped after use, no device-side secret echo. Use a trusted
  physical console without terminal logging or local echo; SDK buffers
  are not guaranteed wiped. Certificate and key are staged only in
  RAM, exact combined allocation <=8192 bytes plus existing HTTPS bridge,
  no automatic generation or write to flash. Stop/exit/link-loss frees
  identity after confirmed native stop; quarantine retains it if native
  cleanup is uncertain. Failed native startup clears identity unless
  quarantined. Start uses port 443 and requires an already READY IPv4
  connection supplied by the existing connection owner: no radio mode
  change, automatic connect, captive portal or automatic boot start.
  No generic network setup frontend is introduced here. Console
  multiplexes the existing tool hooks when selected; idle panel has
  no polling and previous console commands remain. Active panel polls
  the existing owner at most every 10 ms or earlier tool deadline;
  console exit stops panel before driver cleanup.
- Six f4r0 native cases, panel standalone/services and coexistence
  with power, storage, tools/peripherals; optional console/tool coexistence
  exercises the physical control path on both targets. Baselines measured
  on green run 52457476214; panel adds at most 12 KiB flash and 256 bytes
  linked DIRAM; console case includes existing native console and tools
  with 48 KiB flash/8 KiB linked DIRAM allowance. No new resident panel
  context on non-console builds; TLS runtime heap remains hardware
  qualification. Host tests cover manifest isolation, asset/CSP hash,
  explicit browser frames, stage/clear/provision/revoke, invalid/overflow
  chunks, safe start, link loss, stop and cleanup quarantine. Physical
  network connectivity, actual browser/TLS trust and memory high-water
  measurements remain separate validation.

## 8S-8U - Scoped remote tools and storage

- 8S independently selects `management-tools`, using the existing
  reference tools, add-on and Tool Manager. Binary API operation 10
  returns a bounded catalog of reviewed uptime and free-heap tools with
  availability; operation 11 accepts only their little-endian 16-bit ID
  and returns a bounded terminal result (20 bytes). Both require scoped
  authorization; invocation additionally requires an explicit tool-write
  grant from the owner. Exact reviewed provider identity, add-on state,
  resource admission and foreground slot ownership are checked. Busy
  local tools are never preempted; no arguments, asynchronous tools,
  arbitrary tool IDs, remote cancel or separate result cache.
  Failures including retained cleanup are reported with the manager's
  result/error state. No additional execution task or background slot.
- 8T independently selects `management-storage`, a read-only projection
  of at most two configured volumes (operation 12, up to 29 bytes).
  Reports kind, capabilities, state, writability, open handles and
  native/cleanup errors even for unmounted or quarantined volumes.
  No mounting, discovery, file browsing, writes or formatting; existing
  storage ownership and power coordination remain unchanged.
- 8U extends the same embedded HTTPS panel with explicit storage/catalog
  requests and two reviewed reference tool buttons. No automatic
  polling, retries or invocation; unknown invocation outcome requires a
  catalog refresh. The asset remains under 8 KiB, with a regenerated
  CSP hash. Ordinary `panel provision` grants only selected read scopes;
  `panel provision tools` explicitly adds remote tool-write permission
  and a volatile local owner grant. `panel tools on|off` controls that
  grant on the trusted console; turning it on requires a provisioned
  write scope. Stop, exit, link loss, clear and revoke release the
  console-owned grant; all owner write grants default off at boot.
  Other owner groups are left unchanged. No network or display
  dependency for the direct adapters; panel remains optional.
- Six native S3/P4 cases gate two isolated adapters (+8 KiB flash and
  512 bytes linked DIRAM each against existing reference/storage cases)
  and full remote-management coexistence (+64 KiB flash and 8 KiB DIRAM
  against the measured HTTPS coexistence baseline). Host tests cover
  authorization intersection, forged/unsupported tool IDs, disabled
  add-ons, busy foreground, terminal results, storage health and
  retained cleanup, plus browser and console grant lifecycle.
  Actual hardware TLS/heap high-water measurements remain qualification.

## 8V-8X - Validation, measured regression fences and closure

- 8V closes failure-path gaps without adding firmware state. A failed
  panel startup (network pump failure, native start failure or uncertain
  cleanup) drops only the console-owned tool-write grant. The retained
  identity is not freed while native cleanup remains quarantined. A
  disabled owner policy cannot enable the grant. Browser failed or
  interrupted tool invocations invalidate the ready catalog; another run
  requires explicit refresh, never an automatic retry. The asset remains
  under 8 KiB and the CSP hash is updated. Host checks also exercise
  every API length byte against wire lengths 0-69; a claimed HTTPS
  exchange during close/timeout, oversized response and stale completion;
  malformed duplicate tool IDs and unrelated owner policy preservation.
- 8W pins all 42 existing Stage 8 native configurations to actual linked
  measurements from the successful 200/200-job CI run 52466861542,
  commit 37da6d6c2ff4173f1962809d718bf0a4a75a3904.
  Each effective image/bin limit is the lesser of its earlier limit and
  measured +4096 bytes; DIRAM is the lesser of its earlier limit and
  measured +512 bytes. No earlier budget is relaxed. Measurements:

| Case | S3 binary / DIRAM (bytes) | P4 binary / DIRAM (bytes) |
| --- | ---: | ---: |
| management | 170688 / 49111 | 179072 / 66800 |
| management-tools | 176176 / 49271 | 185568 / 66980 |
| management-storage | 175360 / 49207 | 184304 / 66896 |
| web-panel | 472672 / 55887 | 533648 / 75870 |
| remote-management | 511152 / 60695 | 580240 / 81914 |

  All other measured image, binary and DIRAM values are in
  `profiles/stage-0-budgets.json` under `stage8_final_reference`.
  DIRAM includes linked code, data and BSS; this is not runtime heap
  usage or a TLS handshake high-water measurement.
- 8X adds four native closure cases. On both targets,
  `stage8-local-complete` composes headless management/local console,
  reference/tool console and storage status without any network, API,
  TLS, display or PSRAM. Initial CI ceilings: +20 KiB image/bin, +3 KiB
  DIRAM over measured management-local. `stage8-network-panel` composes
  the real S3 native Wi-Fi station (generic f4r0) or P4 native Ethernet
  (existing P4 Function EV Board f16r0 profile) with the HTTPS panel,
  tools, storage and system services, without display or PSRAM. Its
  initial limits use measured native network-driver baselines:
  S3 +256 KiB and P4 +288 KiB image/bin, +16 KiB DIRAM each.
  These new allowances cover TLS, HTTP and existing services together,
  not incremental management state. The existing 1 MiB app partition
  remains unchanged. All four use exact composition/ELF isolation,
  partition/digest and size checks; the physical network initialization
  and ready-link policy remain explicit.
- No new default dependency, task, timer, queue, heap pool, driver,
  persistent schema or listener was introduced during closure. Stage 8
  implementation and regression fences are complete; final native CI
  must pass before declaring the closure verified.

Physical qualification remains separate: confirm actual board routing,
station/Ethernet readiness, trusted certificate/name and token provisioning,
wrong-interface rejection, TLS reconnect and cleanup behavior, heap
minimum/largest block across repeated handshakes and simultaneous local
tools, current draw and sleep restoration. Do not use synthetic fixtures
as flashable firmware. CI is a compilation, linkage and host-test gate,
not proof of physical hardware operation.

## Completed implementation groups

| Group | Scope |
| --- | --- |
| 8A-8C | Implemented: management foundation, cooperative execution and access policy |
| 8D-8F | Implemented: system information, time, health and diagnostics |
| 8G-8I | Implemented: configuration, persistence and local management interfaces |
| 8J-8L | Implemented: versioned API, access policy, authentication and provisioning |
| 8M-8O | Implemented: optional native HTTP/HTTPS server, connection and power coordination |
| 8P-8R | Implemented: optional lightweight Web Panel and trusted local provisioning |
| 8S-8U | Implemented: scoped remote reference tools, storage status and panel controls |
| 8V-8X | Implemented: fault regressions, measured memory fences and final optional compositions |

Automation/scheduling remain Stage 9; OTA, firmware distribution and
rollback remain Stage 10.
