# Phase 13P–13R | UI, network and tool resources

Use the [firmware catalog](../profiles/firmware-configurations.json) to select one of the two offline examples in the ESP-IDF v5.5.2 environment.

```sh
python tools/build.py --configuration devkitc-s3-workload-demo
python tools/build.py --configuration guition-p4-workload-demo
```

The examples compile the same UI, keyboard, HTTPS management, OTA and automation code. The serial console owns the demo session. Display-owner behavior is exercised in host tests. Neither profile declares physical display wiring, radio credentials or an update endpoint. The Guition PSRAM configuration still needs board qualification.

The [resource settings](stage-13g-i.md) keep capacities in the board definition and limits in firmware. Each direct rule uses a percentage of its provider's capacity, bounded by the configured minimum and maximum. Sizes use bytes and counts use whole units rounded down. Under [internal heap pressure](stage-13s-u.md), new admissions and work batches use the minimum. Active owners retain their resources until cleanup.

## 13P | Display and input

| Setting | Provider | Demo under normal conditions | Under pressure |
| --- | --- | ---: | ---: |
| buffers.render | 512 bytes of raster scratch | 256 bytes | 128 bytes |
| queue.refresh | 16 display writes per step | 8 | 4 |
| queue.input | 8 queued inputs per pump | 4 | 2 |

Both the UI and keyboard keep their dirty region and pixel position between steps. A smaller packet can split a row. The user interface stack reserves the configured maximum scratch size. Refresh settings change how much painting is done before returning to the owner task. They leave physical panel clocks unchanged. Unprocessed input stays in FIFO order.

RGB and DSI require one full SDK-owned RGB565 frame. On a routed profile, optional `buffers.scanout` checks the geometry against the firmware ceiling, available DMA-capable PSRAM, largest contiguous block and the larger of the driver and configured PSRAM reserves. A preference below the mandatory frame size cannot shrink it. An impossible frame fails before hardware claims. The board-specific framebuffer ceiling remains authoritative.

## 13Q | Networking and updates

- `handles.interfaces` limits new network attachments to three in the examples, falling to one under pressure. Existing links, route checks and connection leases stay intact.
- `handles.sessions` controls a single serialized HTTPS management exchange. A zero grant refuses startup or returns HTTP 503 on a new API request. Already accepted requests retain their completion and timeout handling. The native one-socket ceiling remains fixed.
- `buffers.https` bounds each body read against the 68-byte API frame. The demo minimum of 32 bytes dominates its 25% preference. The server still requires a complete authorized frame within the existing deadline.
- `buffers.ota` chooses the HTTP client's receive size when opening each response. Local and HTTPS image transfers recheck the chunk limit before each write, from 512 bytes down to 256 in the demos. Bounds must be multiples of 16 and the preferred size rounds down to that alignment. Short final reads use the exact remainder. Caller scratch, TLS internals and protocol limits retain their existing upper bounds.

The HTTPS downloader is synchronous. It retains transport and route validation, manifest authentication, exact-length checks, verification, cancellation and trial rollback. These settings do not change partition geometry or provision trust material.

## 13R | Individual tools and automation

`queue.tools` controls concurrent runs. Its optional members use the immutable numeric descriptor ID, for example `tool-3` for the reference wait tool. The member percentage uses the current parent allowance. An unlisted tool uses the parent allowance directly. Each tool may own one slot. A member with minimum zero and preference 50% can run when the parent grants two slots and is refused when the parent grants one.

Foreground and background slots use the same admission path. With members enabled, a grant records owner, operation token, category and member. Failed admission rolls back the charge. Completion, cancellation and shutdown release the grant after successful cleanup. Uncertain cleanup retains the charge. These grants cover execution slots. Tool-specific hardware claims and memory providers retain their own checks.

`queue.automation` limits new rules after startup to six of eight in the demos, falling to two under pressure. Startup restores saved rules within the existing physical limit. Updates to existing definitions and removal remain available. If a scheduled invocation cannot acquire a slot, its result records the denial. A manual rule can be rearmed and an interval rule follows its normal next period. No busy retry loop is added.

## Offline checks

The host suites use synthetic pressure, mock network and display providers, and temporary test identities. See [workload scenarios](../tests/test_workload_services.py), [scanout](../tests/test_scanout.py) and [integrated services](../tests/test_guition_services.py). Physical frame rate, input latency, simultaneous radio traffic, real TLS heap use, flash writes and boot rollback remain unverified.
