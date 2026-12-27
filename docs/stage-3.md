# Stage 3 — Connectivity and network management

One central manager arbitrates connections for applications, automation and future power policy. Native ESP-IDF v5.5.2, separate S3/P4 board compositions. No mandatory network stack, PSRAM, Arduino or PlatformIO.

## 3A–3C foundation

- 3A: optional `connectivity` feature, `eg_connectivity` provider contract and explicit lifecycle, maximum four registered logical providers, five reserved logical connection kinds (STA, AP, BLE, Ethernet, future USB). One provider descriptor per kind; native STA and AP may share an adapter context. No physical adapters are registered in this stage.
- 3B: central volatile symmetric coexistence policy and distinct advisory priorities; default permits every pair, all provider modes OFF. Runtime policy changes are validated atomically against the occupied set. Immutable provider compatibility and pure aggregate admission callbacks can further deny a combination. Hardware resource claims remain the responsibility of future native adapters using the existing registry. Preserve existing connections; no preemption or queued/deferred requests. Route priorities are a separate future network-manager policy.
- 3C: opt-in manifest on both targets and build modes, optional metadata-only lifecycle manager, board/compiled/occupied/ready masks, capability bit 16 and best-effort status notifications on the existing event bus. Existing board native radio flags map to STA/AP/BLE eligibility. No inferred Ethernet or USB board binding, no external radio wiring or new board schema; add exact verified bindings when physical drivers are introduced. Generic S3 can declare native radio availability without opening it; P4 has no native radio. A provider's presence cannot override the separately supplied board mask. Both targets build the empty contract. No native SDK network components, new NVS record or partition, heap, task, timer, queue or policy persistence.

## Contract

- Manager object must be zero-initialized once. Descriptors and contexts remain valid and immutable for its lifetime. Operations and event publication run on the existing single owner task only. No concurrent SDK callback calls or ISR use; 3D–3F must design a bounded asynchronous handoff and owner runtime before native networking is activated.
- OFF denies new requests. AUTO permits explicit owner requests and stops after final release. ON is an explicit system hold independent of client owners. OFF cannot evict outstanding owners; switching ON to AUTO keeps existing owners. Duplicate requests and releases are idempotent, 16 owner IDs per connection. IDs are ownership tags, not authenticated identities.
- Start acceptance is not readiness. A monotonic nonzero 32-bit generation identifies each start; exhaustion fails closed. Provider status reports can move between CONNECTING, LINK_UP and READY (including loss of readiness), or report FAILED with an error. Stale reports are rejected. Network READY will mean IP-ready; BLE READY will mean usable BLE service, not internet reachability. No automatic retries, connection timeouts or background scans implemented yet. Providers must not report inline during callbacks.
- Clean failed start rolls back without adding an owner; a runtime failure preserves existing logical leases and ON policy but does not automatically reconnect. An explicit request or ON action can retry a confirmed clean failure. Release abandons a lease. Stop must confirm native cleanup before occupied is cleared. Uncertain cleanup latches QUARANTINED, retains occupied and both error codes, denies restart, and does not retry on shutdown. Unrelated eligible providers may proceed only if both coexistence and resource ownership allow them. Shutdown processes newest start first; ready is cleared before native stop.
- Callbacks may inspect status but not reenter mutations. The existing eight-entry event bus drops newest if full; the snapshot is authoritative. Events identify logical connection kind, state and operation/cleanup error, not owner acquisition or configuration changes. No new subscription or event buffer.
- Static ceiling: 120 bytes for the manager on 32-bit S3/P4, including all logical state slots, policy, masks and existing registry pointers; no extra state in unselected builds. Core capabilities remain 16 bytes.

## Selection and verification

```sh
python tools/build.py --board generic-esp32s3 --feature connectivity
python tools/build.py --board generic-esp32p4 --feature connectivity
```

These compile the software contract only, not working radio/network connectivity. New native CI cases use the existing minimal reference plus 8 KiB firmware/bin and 512 bytes DIRAM ceilings; no existing budget is increased. Host tests exercise policy validation, hardware and aggregate restrictions, owner sharing, ON/OFF/AUTO, stale generation, failed start, failed stop and retained quarantine, event saturation/reentry, and reverse shutdown.

## 3D–3F: shared IP stack, interface registry and event bridge

- 3D: optional `network` feature depends on `connectivity`, links native ESP-NETIF, lwIP and esp_event on both processors. Manager initialization is metadata only; `eg_net_start` explicitly initializes stack and shared default event loop once, with errors latched for the boot. It can borrow an existing default loop. Pinned IDF v5.5.2 does not support lwIP deinitialization; stack and default loop remain until reboot even after interfaces stop. No claim of reclaiming SDK stack memory. No native radio/Ethernet adapter linked.
- 3E: up to three adapter-owned freshly created ESP-NETIF interfaces (STA, AP, Ethernet, USB logical kinds; no BLE IP). Attach only during a matching central connection start generation, while native interface is down. Adapter owns native creation, event registration, link actions, stop and destruction. Failed configuration requires adapter rollback/destroy; no reuse of partially configured native handles. DHCP uses native fresh INIT client and native link handlers; a stopped or started client is rejected instead of restarting and clearing shared DNS. Static IPv4 uses native configuration after stopping DHCP client/server as applicable, validates contiguous /1–30 masks, unicast host and same-subnet optional gateway; DNS values are native network byte order and optional. AP is static local-only, no gateway/DNS override; AP DHCP server start/clients remain 3J. No credentials, DNS probes, IPv6 manager API, NAT or internet sharing.
- 3F: one coalescing mailbox per registered interface (latest complete DOWN/LINK/IP hint). SDK callbacks signal only with immutable logical kind/generation; bridge holds a short FreeRTOS spinlock and wakes the owner via reserved task-notification index zero. No callback directly accesses connection state, calls native network APIs, or posts to the core event bus. Owner `eg_net_pump` waits only if attached and no pending work, samples at most three slots, discards a superseded sample, forwards generation-checked readiness, and dispatches the existing bounded event bus. Native down or DHCP link-only indication never exposes cached IP as a valid lease. If SDK query fails, link may remain but IP readiness clears. Owners must pump while adapters are active; no task is created and empty manager has no loop. The current main task still returns or runs the existing console because it has no registered physical adapters. Future adapter/runtime integration must keep the owner alive and integrate console waiting instead of blocking it.
- Interface detach requires native down and confirmed callback quiescence (adapter responsibility), then removes the borrowed pointer before native destruction. Uncertain provider cleanup retains the attachment, and shutdown refuses live/retained interfaces; lifecycle teardown stops connections before their network dependency. Late generations are rejected. State events are best effort; status snapshots are authoritative as of owner pump. The network software capability bit 17 indicates at least one usable local IP interface, not initialized stack or internet reachability.
- Default native route priority is Ethernet 300, STA 200, USB 100, AP 0. Manager reports preferred **usable uplink with gateway** separately from observed SDK default if that default is usable; AP is local-only. SDK automatic routing is preserved; no call to sticky manual `esp_netif_set_default_netif` (the pinned SDK override persists until destruction, and NULL is not a supported clear). Thus preferred and observed routes can differ when link-up interfaces lack IP. No forced failover or socket continuity guarantee; future policy may address the gap with verified adapters. Per-interface DNS is enabled in selected network builds; native default DNS selection is SDK-owned. Per-packet traffic events disabled. No custom socket stack or packet copies.
- Static manager ceiling 208 bytes on 32-bit targets; one existing task notification and core event bus, no additional queue, timer, or manager task. No PSRAM requirement. Once activated native SDK creates its own tasks/heap; not measured by CI static DIRAM. Existing builds exclude lwIP/ESP-NETIF; only network builds select them. Initial CI budget is minimal reference +256 KiB application/bin and +16 KiB static DIRAM, until measured baselines can be tightened. Host tests exercise initialization latching, three-interface capacity, DHCP/static validation, independent DNS/route snapshots, dropped/coalesced signals, stale generations, detach and quarantined cleanup with fake SDK APIs. Physical and real multi-interface route qualification await native providers.

```sh
python tools/build.py --board generic-esp32s3 --feature network
python tools/build.py --board generic-esp32p4 --feature network
```

## Remaining implementation plan

| Group | Scope |
| --- | --- |
| 3G–3I | Native S3 STA lifecycle, connection and on-demand scan |
| 3J–3L | SoftAP, STA/AP coexistence, connection profiles and credential policy |
| 3M–3O | Native P4 Ethernet and initial SPI Ethernet provider |
| 3P–3R | P4 companion architecture, pinned ESP-Hosted integration and failure handling, subject to SDK/hardware compatibility |
| 3S–3U | Native S3 NimBLE foundation, bounded BLE operations and connection diagnostics |
| 3V–3X | Cross-provider cleanup, coexistence tests, measured budgets and qualification documentation |

External companion BLE, internet sharing, USB networking and advanced power management are later work. No physical compatibility is established by a CI pass.
