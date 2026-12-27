# Stage 3 validation and hardware qualification

Stage 3 software closure (3A-3X) covers central connection management, native IP,
native S3 station/SoftAP/BLE, verified Ethernet bindings and P4 C6 Hosted station.
Firmware builds and mocks do not establish physical compatibility.

## Measured reference and budget gates

[CI run 40](https://github.com/fredsm/ESPGeneric/actions/runs/52184794002),
commit `48322a111a7cdfd978f4f9214d4879ee64cc6f8b`, native SDK v5.5.2.
All sizes are bytes. Image, binary and DIRAM are independently gated in
`profiles/stage-0-budgets.json`. Allowances are at most 4 KiB flash/512 B DIRAM
for manager-only, 8 KiB/1 KiB for console and 16 KiB/2 KiB for other prior
connectivity compositions, clamped to previous caps. Non-Stage-3 budgets and
the 1 MiB factory partition are unchanged.

| Target / composition | Reference bin | Reference DIRAM | Bin limit | DIRAM limit |
| --- | ---: | ---: | ---: | ---: |
| esp32p4/connectivity | 179,952 | 66,688 | 184,048 | 67,080 |
| esp32p4/connectivity-console | 204,048 | 72,694 | 212,240 | 73,694 |
| esp32p4/ethernet-native | 373,792 | 76,474 | 390,176 | 78,522 |
| esp32p4/ethernet-spi | 393,408 | 78,264 | 409,792 | 80,312 |
| esp32p4/hosted-ethernet | 587,184 | 82,016 | 603,568 | 84,064 |
| esp32p4/network | 300,672 | 72,406 | 317,056 | 74,454 |
| esp32p4/wifi-hosted | 538,752 | 80,754 | 555,136 | 82,802 |
| esp32s3/ble-native | 391,184 | 85,655 | 407,568 | 87,703 |
| esp32s3/connectivity | 171,536 | 48,999 | 175,632 | 49,391 |
| esp32s3/connectivity-console | 190,448 | 53,615 | 198,640 | 54,615 |
| esp32s3/ethernet-spi | 351,136 | 57,691 | 367,520 | 59,739 |
| esp32s3/network | 274,016 | 53,951 | 290,400 | 55,999 |
| esp32s3/wifi-ble | 786,656 | 107,035 | 803,040 | 109,083 |
| esp32s3/wifi-ethernet | 751,584 | 86,539 | 767,968 | 88,587 |
| esp32s3/wifi-hotspot | 697,872 | 84,319 | 714,256 | 86,367 |
| esp32s3/wifi-native | 650,192 | 84,079 | 666,576 | 86,127 |

New `esp32s3/connectivity-full` selects STA, AP, BLE, SPI Ethernet and serial
console. The initial cap is 939,728 B binary and 122,303 B DIRAM,
calculated from measured Wi-Fi+Ethernet plus measured incremental BLE/console
changes with 32 KiB flash and 8 KiB DIRAM allowance. Its baseline field is
the three-provider reference, not a measurement of the new combined build.
CI records actual metrics in budget-report.json. Generic W5500 is unbound.

Static DIRAM is a linker metric, not active free/peak heap or stack high-water.
Closure adds no tasks, queues, dynamic allocations or persistent caches.
Four connection providers, five logical slots, 16 owner IDs per kind, three
IP interfaces, bounded callback mailboxes and caller-owned scan buffers remain.
SDK tasks, timers, DMA, packet buffers and transport queues are separate.
Do not relax a size budget to hide a runtime leak.

## Automated coverage

- Central symmetric/aggregate admission, four-provider shared leases,
  reverse-order shutdown, generation exhaustion, event drops/stale callbacks.
- Wi-Fi STA/AP/Hosted scan release/reacquire and cancellation fail-closed;
  uncertain shared-radio transitions quarantine both logical modes.
- Immediate IP/route withdrawal before native teardown failure, Ethernet to STA
  fallback, stale signals and retained native handles.
- BLE bounded scan/advertising, lease revocation, old operation tokens,
  deadlines, saturating counters and start/stop quarantine.
- Ethernet native/SPI ownership, conflicts and uncertain cleanup; board
  selection validation and unbound routing rejection.
- S3/P4 firmware SDK configuration, component/ELF isolation, factory
  partition, artifact digests and memory budgets, including maximum S3
  composition and P4 Hosted+IP101. Transitive SDK membership is not
  evidence of linked radio functionality.

## Owner integration contract

All manager/provider APIs run on the persistent owner task; SDK callbacks
post bounded hints or records. Set AUTO/ON explicitly, own a lease and pump
readiness. Interleave Wi-Fi/network/BLE with nonblocking pumps: task
notifications are wake hints, not event counters. Do not block in console
while active providers need pumping. Never return the owner task while native
providers remain active. No automatic activation, retries, reconnect, NAT or
credential persistence. A quarantined object cannot be forcibly reused.
SDK operations can block under their native deadlines; mocks do not qualify
native teardown. Record faults before deliberate reboot-based recovery.

## Physical qualification checklist (not tested)

Record SHA, exact board/variant, verified wiring, companion firmware version,
operation/cleanup errors, elapsed time, RSSI/link conditions, internal free/min/
largest heap, owner stack high-water and optional PSRAM. Mark each case PASS,
FAIL or NOT TESTED.

| Area | Required hardware work |
| --- | --- |
| S3/P4 boot | Cold/safe boot, no optional activation, event/claim/heap snapshots before first lease. |
| S3 STA | Scan idle/online; open, WPA2/WPA3/PMF; DHCP/static IP/DNS; wrong credentials, absent AP, DHCP timeout, IP loss, explicit disconnect and repeat start/stop. |
| S3 AP | Secure AP, 1-4 clients, DHCP, AP-first then STA, channel migration, release each peer; no default unsecured exposure. |
| S3 BLE | Passive scan, private address and nonconnectable advertising; flood/drop, cancel, reset/release; RF coexistence, throughput and heap. No links/pairing. |
| W5500 S3/P4 | Verified SPI/IRQ/reset binding; cable plug/unplug, DHCP, repeat stop, SPI bus exclusivity. |
| P4 IP101 | Function-EV-Board v1.5.2 RMII, DHCP, cable reconnect, no stale route or uncertain resource release. |
| P4 Hosted | Verified reserved C6 SDIO routes, compatible Hosted 3.1/Wi-Fi Remote 1.6.5 companion; absent/mismatched companion, transport loss, scan/DHCP and repeated teardown; companion Wi-Fi NVS disabled. |
| Cross-provider | S3 STA+AP+BLE+bound W5500, P4 Hosted+IP101; coexistence denial, separate leases, route fallback and fault isolation; actual concurrent throughput/latency. |
| Repeat lifecycle | At least 100 safe start/operate/stop cycles after warm-up; no monotonic heap/claim/handle loss; safe test-board allocation/cleanup fault injection and retained quarantine. |

No physical results or radio power/throughput/heap guarantees are claimed.
Power/sleep and battery, BLE pairing/services, companion BLE, USB networking
and network sharing are future work.
