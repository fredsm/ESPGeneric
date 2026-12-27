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

## Remaining implementation plan

| Group | Scope |
| --- | --- |
| 3D–3F | Native ESP-NETIF, IP stack, interface ownership and asynchronous event bridge |
| 3G–3I | Native S3 STA lifecycle, connection and on-demand scan |
| 3J–3L | SoftAP, STA/AP coexistence, connection profiles and credential policy |
| 3M–3O | Native P4 Ethernet and initial SPI Ethernet provider |
| 3P–3R | P4 companion architecture, pinned ESP-Hosted integration and failure handling, subject to SDK/hardware compatibility |
| 3S–3U | Native S3 NimBLE foundation, bounded BLE operations and connection diagnostics |
| 3V–3X | Cross-provider cleanup, coexistence tests, measured budgets and qualification documentation |

External companion BLE, internet sharing, USB networking and advanced power management are later work. No physical compatibility is established by a CI pass.
