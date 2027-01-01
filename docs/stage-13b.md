# 13B — Common resource contracts for ESP32-S3 and ESP32-P4

The [13A inventory](stage-13a.md) found 24 assigned lifecycle labels, multiple independent heaps and SDK allocations outside the application. The [common header](../components/eg_resources/include/eg_resource_contract.h) and [implementation](../components/eg_resources/eg_resource_contract.c) add caller-owned accounting and deadline checks. Existing managers keep control of their devices. The table below specifies integration responsibilities for later stages. No service has been switched to a new allocation path.

## Classification

| Class | Unit and authority | Admission and retirement |
| --- | --- | --- |
| Capacity | Bytes in one independent RAM pool or mounted storage volume | Use a resolved byte grant for adjustable workspaces. Check capabilities and contiguous space at acquisition. Static data, stack reservations and fixed partitions are baseline costs. |
| Count | Whole items of one kind, such as open files or queue slots | Use a distinct count pool per limit. Preserve native and compiled ceilings. A slot in a preallocated queue costs one count with no second charge for its resident bytes. |
| Time | Absolute monotonic microseconds within one boot | A step may start in `[start_us, deadline_us)`. Limit work to the smaller of the quantum and time remaining. Zero output on invalid or unavailable windows. Recheck time and actual elapsed work after yielding. No preemption or accumulated time accounting is supplied. |
| Exclusive | Existing [kind and instance keys](../components/eg_resources/include/eg_resources.h) | Use existing board approval, atomic claim batches and owner-checked release. Stop native use first. Shared buses require their existing arbiter. Power holds and connection leases retain their own shared ownership rules. |

The scalar API accepts only bytes and counts. A single operation can require multiple contracts. A transfer may need a file handle, a buffer, a controller and a deadline. Count memory once in its physical pool. DMA is a capability of the selected allocation. Keep native SDK reservations and unavailable system memory outside the usable base.

## Identity and accounting

- Calls run on the owner task. Post completion back to the owner from callbacks. Keep each pool and slot at a stable address until stale completions are impossible. Initialize once, never reset the sequence on a service restart, and never persist pointer-bearing tokens.
- The subject consists of an existing owner in 0–23, a nonzero category, a member and a nonzero operation generation. Member zero represents direct category work. Multiple grants can belong to one operation. The category and tool mapping will come from firmware configuration in 13G. These IDs do not consume hardware owner labels.
- A token binds the subject, pool, slot and pool-local issue sequence. Retain a copy **by value** with each operation. Never retrieve a replacement token from a reused slot for a delayed completion. Sequence exhaustion rejects further issues. These checks catch mistakes among cooperating owners, not untrusted input or forged credentials.
- The manager supplies normalized bounds in the pool unit. Require technical floor ≤ minimum ≤ target ≤ maximum. Use a positive quantum and aligned minimum, target, maximum and grant. Round a technical floor up to a valid minimum before admission. The quantum governs quantity. Native alignment, placement and protocol compatibility are separate checks.
- Request a positive amount from minimum to maximum. A zero maximum disables optional work. An inactive member requests nothing. A target is advisory, so a smaller or larger grant can be valid. Reserve only after checking parent limits and other requirements. The 13B primitive enforces one pool at a time. Calculation from percentages belongs to 13H, arbitration and ancestor accounting to 13I.
- Maintain `0 ≤ observed ≤ committed ≤ capacity`. Capacity is usable after reserves. Committed includes pending and uncertain work. Observed means last confirmed backing, not measured peak usage. Remaining logical room equals capacity minus committed. Check current native availability independently. A smaller confirmed allocation leaves its unused commitment charged until retirement. The caller must use only confirmed backing.

## Transaction and failure behavior

| Step | Outcome | Required owner action |
| --- | --- | --- |
| Reserve | Empty → pending | Copy the issued token. A rejected request leaves all prior charges intact. Invalid input requires correction, a busy slot requires retirement, and insufficient room permits deferral or a smaller valid request. |
| Acquire and confirm | Pending → active | Confirm actual usable backing once. A failed acquisition or confirmation requires cleanup. Do not publish a partially initialized operation. |
| Roll back or release | Pending or active → empty | Stop work and unwind acquired resources in reverse dependency order. Call finish with true only after confirmed retirement or proof that no backing was acquired. |
| Cleanup uncertain | Pending or active → uncertain | Call finish with false. Retain the full charge, last observation and any dependent hardware claims. Block reuse. Retry cleanup with the original token, then finish with true. Never guess from a timeout. |
| Duplicate or late completion | Stale token or busy state | Reject without changing totals. A token cannot finish a different slot, pool, subject or later issue. |

For a failed second grant, unwind only resources acquired by that operation. The scalar primitive never frees backing, releases a pin, rolls back other grants or starts a worker. Test for `EG_GRANT_OK` explicitly. Unavailable means no new admission. Retained means existing work still needs cleanup.

## Owner and fallback map

Labels below match [app_main.c](../main/app_main.c). The owner is responsible for cleanup even when a lower-level SDK performs the allocation. Fixed limits remain technical boundaries. A fallback is allowed only when the feature can still satisfy its mandatory requirements.

| Audited resource and accountable scope | Admission | Release, failure and fallback |
| --- | --- | --- |
| Platform, system, board and capabilities · M_PLATFORM, M_SYSTEM, M_BOARD, M_CAPABILITIES | Validate target, board and enabled memory before publishing usable pools. Include resident contexts and main/SDK stacks in the baseline. | Keep boot costs outside per-run grants. Withhold missing capabilities. Fail required initialization or omit only a supported optional path. |
| Lifecycle, hardware registry, shared event ring and owner loop · core owner task and M_RESOURCES | Validate manager IDs, subscriber and event counts, batch key availability and next wake deadline. | Retire subscriptions and claims after stop. Preserve overflow reporting and bounded dispatch. Never repurpose queued work or live keys. |
| Diagnostics, loopback and console transport · M_DIAGNOSTICS, M_LOOPBACK and main task | Use the configured UART or USB transport and driver rings. Bound diagnostic work and any temporary claims. | Stop transport before freeing buffers. Disable unavailable optional diagnostics. Keep reserved console pins protected. |
| Power, sleep and battery · M_POWER and M_BATTERY | Check performance and no-sleep masks, deadlines, wake-pin eligibility, battery ADC and sample age. | Drop only matching holds. Retain failed cleanup and inhibit unsafe sleep. Skip sleep or report a stale sample. |
| Display · M_DISPLAY | Claim RGB or DSI keys and any LDO, or the SPI/OLED bus. Admit a complete contiguous frame, DMA tile or exact shadow as required. | Quiesce refresh and DMA before freeing buffers or releasing pins. Reduce supported tile work or skip optional display startup. Never truncate a frame. |
| Touch, input, presentation and UI · M_TOUCH, M_INPUT, M_PRESENTATION, M_UI | Reserve touch bus, buttons, rotary and PWM keys. Bound event count, history, keyboard, render scratch and step time. | Drain or cancel input and redraw work before stop. Reduce packets per step. Preserve focus, release events and panel power sequencing. |
| Peripheral and sensor operations · M_PERIPHERALS and requesting tool owner | Validate GPIO, ADC, PWM, SPI, UART, I²C and one-wire constraints, sample deadlines and transaction sizes. | Stop transactions before key retirement. Split only protocol-safe transfers. Report stale data or unavailable hardware. |
| Storage, FAT, SD and persistence · M_STORAGE plus requesting handle owner | Check mount generation, card descriptor, FAT context, handle count, file quota, chunk bytes and bus ownership. SDMMC slot 0 stays distinct from Hosted slot 1. | Close files and directories before unmount. Release card, supply and bus only on verified stop. Keep failed-close charges. Defer writes or use smaller chunks. |
| NVS configuration · core owner through eg_config | Respect dedicated partition, record versions, encoded lengths and temporary workspace. | Release scratch after operation. Preserve prior valid records and propagate errors. Do not reclaim configuration space for other workloads. |
| Connectivity and network · M_CONNECTIVITY, M_NETWORK | Validate provider availability, link generation, route leases, Ethernet DMA and SPI, Wi-Fi buffers, BLE task, scans and mailbox. Coordinate shared SDIO. | Stop workers and callbacks before freeing resources. Retain active peer leases. Reduce scan work or defer session startup on pressure. |
| Management, HTTP, HTTPS and panel · M_MANAGEMENT, M_MANAGEMENT_SERVER | Admit one owner request and bounded frames. Check listener session, task stack, TLS and identity storage, semaphore, handoff time and no-sleep hold. | Abort timed-out exchanges, clear secrets and stop the listener before final release. Reject excess work. Never downgrade transport or authentication. |
| Tools, add-ons and automation · M_TOOLS, M_TOOL_BACKGROUND_OWNER, M_AUTOMATION | Enforce catalog, argument, foreground/background, rule and persistence limits. Bind each run to its member and operation. Check deadlines before dispatch. | Cancel deferred jobs or retire the exact run before freeing its resources. Preserve other runs and saved rules. Defer or reject an unsatisfied minimum. |
| Firmware update, OTA and trial · M_OTA and invoking tool | Validate layout and slot size, signed metadata, stream alignment, chunk or readback workspace, network or SD lease, power hold and trial timer. | Unwind transfer scratch independently of staged or trial holds. Cancel or quarantine on uncertainty. Preserve verification, rollback and explicit restart rules. |
| Flash layouts and recovery · build planner and separate recovery executable | Match partition addresses, application slots, metadata and recovery image to the selected layout. Recovery owns its own scratch and drivers. | Reject incompatible images and layouts. Never reassign an address range during a running application or charge recovery RAM to that application. |

## Verification

Run `python -m unittest discover -s tests -p test_resource_runtime.py -v` with a host C compiler on PATH. The [contract tests](../tests/resource_contract_test.c) combine scalar grants with the real exclusive registry and cover invalid limits, partial acquisition, contention, stale tokens, failed cleanup, retry, overflow and time boundaries. The original resource tests exercise board masks, duplicate claims, SDMMC ownership and heap snapshots.

Repeat the [13A native comparison](stage-13a.md#how-to-reproduce) after changes. The contract is a separate object in the existing resources component. No default manager, global pool, task or queue is registered. Future consumers must opt in and measure the cost.

On 2026-12-31 the minimal and integrated headless profiles on S3 and P4 reproduced all four 13A artifact manifest hashes. The unused contract functions were absent from the linked ELFs. The contract and test translation units compiled with both target toolchains. GCC reported individual frames of 80 bytes for reserve and 64 each for confirm and finish on both chips. The time calculation used 32 bytes on S3 and zero on P4. These are compile-time samples. The tests executed on the host only.
