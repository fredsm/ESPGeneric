# Phase 19 offline review

2027-01-01 on main, based on 315de6c. [Plan](stage-19.md) and [desktop tour](../simulator/README.md#phase-19-panel-tour).

**Scope.** The desktop companion and native HTTPS application share a page. The companion uses loopback /studio and disposable services. The embedded version uses authenticated /api/v1. Two network profiles exercise the basic Panel, and two synthetic touch profiles link the local approval and file owners. See [native integration](#native-readiness) for differences. The step table describes the desktop exercises unless stated otherwise.

## Evidence by step

| Step | Offline result and limits |
|---|---|
| 19A | Reviewed Callisto at 38e51cb against the route and ownership table in the plan. Kept the original pairing and session headers in eg_panel_studio/callisto. See [license](../simulator/CALLISTO-LICENSE.txt). Adapted the pairing, mobile navigation, local takeover, queue and redaction patterns. Replaced fixed watch geometry, AP startup and watch filesystem assumptions. |
| 19B | Existing /api/v1 and compact pages preserved. The companion uses a separate JSON protocol with operation, request ID, session epoch, manager revision, file generation and frame serial. Unavailable commands are rejected. Errors in the prototype use messages and HTTP status, without a stable public error enum. |
| 19C | Portable Windows bundle with nine launchers and Open Panel.cmd. A local Python interpreter with cryptography is required for the companion. Tested extracted startup, restricted mode and shutdown with dummy SDL video. No certificate installation. |
| 19D | Chrome exercised six pages at 360x800, 768x1024 and 1440x900, including More. Screenshots include the empty sign-in page, live share and privacy notice. Theme, keyboard focus and reduced motion are provided. Full accessibility certification remains open. |
| 19E | The desktop side window and Quick Controls start and stop sessions. Wi-Fi toggles LAN/AP simulation. F3 viewer, F5 manager, F9 allow, F10 stop, F11 resume/extend and F12 presets. Native approval lives in Quick Controls. |
| 19F | Random single-use QR ticket with 60-second expiry and local eight-character fallback. Retry delay, fragment removal, no-store and script hashes. Tested rollover, replay and incorrect tickets. QR scanning by an external device is outside loopback scope. |
| 19G | Roles checked in the broker and UI owner. The optional trusted Vault adapter checks EG_PANEL, epoch, enabled consumer and exact HTTPS origin. Synthetic positive and negative cases in security.txt. Provisioning this consumer on a device remains a separate integration. |
| 19H | Session clocks default to 30/5 minutes with local 60/15 alternatives. Browser polling does not renew them. Tested idle, resume, expiry, local stop, network change and sleep. The server drops staged work even if a browser stops polling. |
| 19I | Eight job slots, 64 recent request IDs, one approval at a time, 30-second approval lifetime. Tested saturation, replay, cancel, verified completion and interrupted transfers. Simulated file work advances on status requests. Restart discards all temporary content. |
| 19J | Device state, diagnostics and pressure banner feed Overview. A limited history shows simulated heap values. Battery and pressure are injected. Real native heap data depends on status capability. |
| 19K | Simulator uses its existing pixel buffer with downsampling. The broker sends changed RGB565 rows and resends a full base on sequence loss. No second full framebuffer on firmware. The simulator pipe still carries full downsampled frames. |
| 19L | Public swipes only. View expires after two minutes and control after one minute. Local input reclaims control. Private routes, masked entry and pressure revoke sharing. Recheck state before publishing. Tested stale input, denial and removal of the browser canvas. |
| 19M | Brightness, screen order, grid and Quick Controls use manager validation and revision checks. The save response carries the committed revision. Chrome tested a conflicting local edit. Reload before editing again. The companion intentionally has no restart persistence. |
| 19N | Limited tool visibility edits, signed display-card inspection and battery-rule dry run. Recents and private managers are withheld. Package installation, general rule editing and a browsable redacted Recents list are outside this preview. |
| 19O | Internal and SD are restricted disposable roots in the Python companion. They do not mount host disks or mirror the entire C File Manager. Media generation follows the simulator. Includes bounded paths, folder creation, preview, downloads, rename and approved deletion. |
| 19P | Up to 64 entries, 64 KiB per file and 256 KiB of content. Browser upload is a bounded message. Owner staging uses chunks and SHA-256 before publication. Move removes the source after verification. Retry from the original after cancel or media loss. |
| 19Q | Read-only GPS status and sample counts, fixture coverage and local consent for a synthetic expiring hint. No browser geolocation or map provider. The hint stays in the fixture and does not drive the navigator. |
| 19R | Diagnostics shows counters, memory grants, recent session events and a filtered support export. No credentials, file bodies, coordinates or private records in the report. |
| 19S | Authenticated schema-1 layout and quick-control backup scoped to this simulator process and profile. Tested tamper denial, restore approval and readback. Full persistent device configuration backup remains open. |
| 19T | Local Ed25519 fixture exercises signing, altered-message rejection and verification. Approve with F9, then Y to accept or N to roll back. Add-on review calls eg_managers_inspect. This path never stages a firmware image. The four native cases exclude local OTA. |
| 19U | Simulator uses Phase 13 bounds for the buffer category, capture and transfer members. Pressure pauses new work and interrupts staged writes. Per-profile firmware rules for the remaining jobs, history and power holds still need a native service owner. |
| 19V | Packet and LVGL comparisons, no-window profiles, Chrome, host API tests and native asset with synthetic binary responses. See reproduction below. |
| 19W | Combined synthetic GPS recording, SD copy, control, local takeover, privacy, pressure, queue exhaustion, sleep and network change. See measurements below. Physical heap, fragmentation and radio timing remain unmeasured. |
| 19X | Four new native cases, existing comparison binaries, local package, review captures and SHA-256 manifest. No release publication. |

## Reproduction and measurements

Use the simulator build instructions and run the following from the repository. Set CHROME to the local executable and install Playwright in the test environment for the browser pass. The owner-only run needs neither a browser nor cryptography.

```powershell
python simulator/check.py build/sim/esp_preview.exe build/19-results --desktop --compare
python simulator/verify_panel.py build/sim/esp_preview.exe build/19-review --compare --chrome "$env:CHROME"
python simulator/verify_panel.py build/19-headless/esp_preview.exe build/19-headless/report
python -m tools.verify_phase13
python -m unittest discover -s tests -v
```

The nine desktop runs used 128x64 packet, then 240x320, 410x502, 480x800 and 800x480 packet and LVGL. PSRAM fixtures used 0, 8, 8, 16 and 32 MiB. Five no-window packet runs used the same sizes. The separate restricted-mode test denied local-only work.

Across the nine desktop runs each recorded nine synthetic GPS samples with zero reported gaps and zero dropped events. Each mixed loop took 65 status samples and 13 gestures. Median owner gesture latency ranged from 1.26 to 3.90 ms and nearest-rank p95 from 1.67 to 5.09 ms. Mixed iteration p95 was 4.06 to 14.30 ms. The four pre-share status samples per profile had medians of 0.58 to 0.87 ms. The unpaced harness processed 52 to 121 patches/s and 271,736 to 3,212,800 base64 payload bytes per run. The browser requests frames at 240 ms intervals. These are local broker timings, excluding network and display latency.

Python traced peak allocation was 189,608 to 1,628,355 bytes during the workload, compared with 16,106 to 30,503 before sharing. This includes encoding and test allocations. The largest-block field is a simulated input. A single job ran during sharing. A separate eight-job burst rejected the ninth job and was cleared on revocation.

Host discovery ran during catalog integration. It ran 263 tests, with three case errors and a setup error that prevented the 12 matrix tests from running. After adding both Studio cases and matching the existing board artifact policy, all 12 matrix tests and the three affected cases passed. All 275 discovered tests passed across runs. The full native workflow also runs the no-window owner checks.

Chrome repeated the workflow from a fresh extraction. The loopback transport tests checked a stalled TLS client, incorrect origin, absent credentials and automatic cleanup after local Stop. Additional desktop and no-window tests covered 64 KiB transfer round trips, case collisions, an altered digest, full destination, busy source and delete during staging.

## Native readiness

| ESP-IDF 5.5.2 case | Binary bytes | Image bytes | DIRAM bytes |
|---|---:|---:|---:|
| ESP32-S3 generic f4r0, Wi-Fi | 839616 | 839495 | 88711 |
| ESP32-P4 Function EV f16r0, Ethernet | 680848 | 680484 | 83456 |
| ESP32-S3 touch fixture | 852304 | 852183 | 82551 |
| ESP32-P4 touch fixture | 973216 | 972826 | 109206 |

Checked composition, symbols, embedded page bytes (48,853 normalized), script hash, artifact digests, partitions and independent size gates. Rechecked Studio isolation in these four builds and 11 previously built compact, headless and disabled configurations. The catalog contains 141 S3 and 143 P4 cases. Existing limits are unchanged.

### Native session and permissions

On a provisioned composition with a network provider, start HTTPS locally. The optional serial console accepts Panel commands during UI operation. The physical provisioning choices are viewer and manager. The device still needs a valid TLS identity, an authenticated client and applicable management groups. There is no automatic access point or default credential.

Open Quick Controls, tap Panel to arm, request a session in the browser and compare the displayed code before approving locally. The browser sends 64-byte requests on v1 operations 30 through 33 with a 16-byte nonce and a little-endian mutation counter. Local approval gates viewing public shell cells for two minutes and swiping for one minute. Native display uses cell descriptions, without raw frame capture. Local input takes control back. Lock, sleep, endpoint changes and session expiry close the session. Pressure and private screens suppress sharing and cancel staged work.

Manager changes use the live settings revision. Layout backups bind the board and layout to the provisioned authentication material. Restore needs local consent. An approved temporary GPS hint changes the map center for two minutes and never supplies a fix. The battery rule only previews a threshold. Add-on inspection requires a trusted candidate and verifier. The optional Vault consumer requires explicit provisioning.

File access requires separate two-minute approval. The owner restricts operations to a flat Panel directory on an available volume, with one active transfer and a 64 KiB ceiling. Uploads use bounded chunks and SHA-256 readback before publication. Deletion requires local confirmation. With local and management OTA selected, an additional consent path delegates staging to the existing signed local installer on mounted media. Remote activation is excluded. The four builds do not qualify this optional path or a deployment's trust providers.

Chrome ran the embedded page against the host-compiled native owner with simulated authentication, RAM volumes and service callbacks. Tests include consent, takeover, privacy, revision conflicts, tamper rejection and verified file publication. The touch fixtures are nonpublishing compile checks without a live network driver. No live HTTPS device, power measurements or physical storage trials were used. Leave Guition USB-primary, C6 and backups untouched through Phase 20 and separate authorization.
