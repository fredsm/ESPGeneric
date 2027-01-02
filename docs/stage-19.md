# Phase 19 - HTTPS Panel

**Plan finalized 2027-01-01. [Offline implementation and limits](stage-19-results.md).** Baseline main 315de6c, [Phase 18 CI](https://github.com/fredsm/ESPGeneric/actions/runs/53214662422). The baseline has 271 host tests, 139 S3 and 141 P4 native cases. See the [roadmap](stage-14.md#roadmap-through-phase-20) and [Phase 18 privacy and resource results](stage-18-results.md).

Deliver 19A through 19X in one implementation pass with internal checkpoints and one consolidated review. Start with a usable browser and [desktop simulator](../simulator/README.md) together. All exercises use local fixtures, generated test identities and synthetic data. Bind the simulator to loopback only. Simulate LAN, direct AP, SD, radios, power, GPS, approvals and OTA. No board, serial, physical media, real credentials, external services, flashing or hardware testing. Keep Guition, C6 and factory backups untouched through Phase 20 and separate authorization.

## The first desktop demonstration

1. Launch the simulator and browser together. Switch between a small S3, a large P4 and a headless fixture. The simulated device is the source of truth. Mark simulated connections and approvals clearly.
2. On the unlocked device open Panel from Tools or Quick Controls. Check readiness, choose an available network, session duration and access, then approve locally. Pair the browser with a short-lived QR ticket or manual fallback. Show a persistent local sharing indicator and Stop action.
3. Land on **Overview**. Immediately identify the board, active connection, last successful refresh, permissions, remaining session time and issues needing attention. Select a memory warning to see the responsible pool and consumer. Open the transfer queue from any page.
4. Open **Display**, request view access and approve on the simulated device. Request control separately. Navigate with a swipe, then touch the simulator to reclaim control. Open Vault, IDWallet or a PIN prompt locally. The browser replaces the last frame with a neutral privacy notice and accepts no input.
5. In **Workspace**, reorder a screen, preview portrait and landscape, compare the draft with the current layout and apply it. Change the same layout locally to demonstrate conflict handling and undo.
6. In **Files**, copy a synthetic track from internal storage to simulated SD, cancel halfway, retry, then remove the medium. In **Diagnostics**, follow the job and inspect a redacted timeline. Show how to recover without guessing what was saved.
7. Reconnect as a viewer on a phone-sized browser. Confirm the reduced permissions in both the UI and API. End the session locally. Reload and verify that private state, tickets and pending actions do not return.

## Navigation and interaction

Use a desktop sidebar and a persistent header with device identity, connection, access level, expiry and Disconnect. On phones use Overview, Display, Workspace, Files and More with single-column detail screens. More contains Diagnostics, Maintenance and session settings. Keep the same destinations and back behavior at every width. Preserve drafts across ordinary navigation within a session. Clear private state on revocation. Provide keyboard navigation, visible focus, touch targets, light and dark themes, text alternatives and reduced motion.

| Destination | Main tasks |
|---|---|
| Overview | Device health, favorite safe actions, alerts, battery, connectivity, storage, resource trends and recent jobs. Each warning opens the relevant detail. |
| Display | On-demand live view, fit or actual size, rotation, quality and latency, pause, request control and release. Show why sharing is unavailable. |
| Workspace | Screen, layout and quick-control editor, tool visibility and order, settings, add-ons, automation preview and GPS/map tools. Use the same validation as the local managers. |
| Files | Internal and SD locations, breadcrumbs, selection, safe previews, uploads, downloads, copy, move, rename, new folder and confirmed delete. Keep progress and cancellation visible across pages. |
| Diagnostics | Health history, pool and tool grants, queues, service readiness, causes of degradation, recovery, filtered logs and sanitized support bundle. |
| Maintenance | Versioned configuration backup, compatibility checks, restore preview, signed update readiness, progress, trial and rollback status. Explain actions requiring local approval. |

## Reuse and compatibility

Keep [web-panel](../features/web-panel/manifest.json) lightweight, optional and usable without UI, Vault or storage. Preserve the existing [HTTPS startup contract](../components/eg_web_panel/include/eg_web_panel.h), credential provisioning, same-origin content restrictions, binary /api/v1 clients and compact OTA status page. Put richer assets and additional routes behind optional composition. Build the shared page from local sources with generated content hashes. Avoid dependencies on the sibling checkout, a cloud service or browser libraries loaded at runtime.

Use the local TWatch Ultra Callisto checkout at 38e51cb. Preserve [license and attribution](../simulator/CALLISTO-LICENSE.txt). Record direct ports, adapted logic and rejected assumptions with tests. Read docs/webpanel.md, docs/panel-mobile-and-proxy.md and docs/panel-hardware-acceptance.md alongside the source.

| Callisto source | ESPGeneric adaptation |
|---|---|
| src/panel_page.h, src/sim/panel.cpp, src/sim/panel.hpp | Reuse portable browser helpers, mobile behavior, mock routes and error cases. Replace watch-only navigation and fixed geometry with a capability-driven UI. |
| src/webpanel_screen.cpp, src/webpanel.cpp, src/panel_pairing.h, src/panel_session.h | Port readiness, QR lifetime, countdown, idle and revocation logic. Use ESPGeneric connectivity, HTTPS, auth, power and UI owners. No fixed address or automatically started AP. |
| src/panel_api.cpp, src/panel_data.cpp | Port bounded requests, job tickets, cancellation and validation. Route every operation through the owning manager. No direct access to storage internals or mutable UI state from HTTPS callbacks. |
| src/panel_screen_share.cpp | Adapt capture and input arbitration to the packet renderer and existing input router. Keep LVGL for desktop comparison. No unconditional full framebuffer. |
| src/panel_maps.cpp, docs/config-backup.md | Reuse location consent, bounded results, compatibility and restore review patterns. Respect Phase 17 GPS ownership and Phase 18 protected data. |
| simulator/tests/panel_api_test.cpp, simulator/tests/panel_logging_test.cjs | Port session, expiry, parsing and redaction cases alongside [existing browser tests](../tests/web_panel_browser_test.js) and [panel regressions](../tests/test_web_panel.py). |

## Permission model

Effective access is the intersection of compiled capability, current readiness, provisioned authority, session scope and local consent. Check it at admission, execution and publication. Display the reason for denial. Never infer permission from a visible control. Reuse the provisioned HTTPS identity and established authentication libraries. Bind optional Vault use to the Panel consumer and exact origin through a trusted adapter. No secrets enter browser configuration, shared frames, logs or support exports.

| Authority | Permitted behavior |
|---|---|
| Unpaired | Static sign-in page only. Existing minimal HTTP health behavior remains unchanged. |
| Viewer | Redacted status and diagnostics. No location, file contents, control or automatic screen sharing. |
| Manager | Explicitly scoped tools, settings, files and job requests. A management session alone grants no screen access. |
| Temporary local consent | Separate grants for screen viewing, remote gestures, one-time location, sensitive file operations and restore or update requests. Bind to session, operation, resource revision and expiry. |
| Local only | Unlock, PIN entry, credential changes, Vault and IDWallet contents, granting permissions, enabling automation, installation approval, OTA activation, trial decisions, restart and recovery. No remote shell. |

For display devices, default to view-only pairing, 30-minute absolute expiry and five-minute idle pause. Offer locally selected 60-minute and 15-minute alternatives. A visible local action may extend an active session. Background refresh never counts as user activity. Lock, sleep, network identity change or Stop revokes pairing, sharing, control and outstanding approvals. Cancel unpublished writes and remove owned staging where possible. Report already committed work accurately. A private view clears frames and input immediately and requires fresh consent before sharing resumes. Headless builds retain provisioned access only and deny actions that require unavailable local confirmation.

## Implementation and acceptance

| Step | Work | Offline acceptance |
|---|---|---|
| 19A | Audit Callisto, current routes, build variants, manager ownership, browser assets, test coverage and baseline sizes. | Map every proposed action to an owner, permission, error path and reuse source. Record footprint before changes. |
| 19B | Establish a versioned capability and status model for S3, P4 and headless devices. Define stable errors, revisions and job states. | Missing, disabled, locked, busy, stale and unsupported produce distinct results. Existing clients still work. |
| 19C | Build the paired desktop launcher, loopback HTTPS fixture and deterministic state controls. | Start from a clean extraction, run without network or sibling sources, test isolated instances and close without leftover listeners or secrets. |
| 19D | Build the responsive browser shell and Overview first. Link metrics to details and expose a global job drawer. | Complete the first visual review at 360x800, 768x1024 and 1440x900. Verify keyboard, touch, zoom, contrast, stale data and reconnect. |
| 19E | Add the on-device Panel tool, Quick Controls status and local session manager. | Demonstrate prerequisites, LAN and AP availability, refusal, expiry, local Stop and return Home on small and large displays. |
| 19F | Reuse single-use QR and manual pairing patterns with local verification and bounded retry delays. | Reject duplicate, expired, canceled and wrong-session requests. Verify identity display and removal of tickets from navigation history, captures and logs. |
| 19G | Integrate scoped authorization, optional Vault-backed Panel credentials and owner-side checks. | Exercise every operation as unpaired, viewer, manager and revoked client. A remote request cannot approve itself. Test a delayed response after lock. |
| 19H | Implement idle pause, expiry, local extension, revocation and explicit reconnect. | Use virtual clocks across rollover, sleep, second tabs, IP changes and restart. No polling-based extension, stale approvals or replayed mutations. |
| 19I | Introduce bounded owner queues, progress, cancellation, expiry and duplicate-request handling. | Interrupt before and after commit, exhaust slots, drop responses and retry. Show one final outcome per action and release every lease. |
| 19J | Connect live device health, trend history, alerts and quick actions. | Simulate low battery, connectivity loss, memory pressure and recovery. Confirm mutations against owner readback and mark old samples stale. |
| 19K | Implement opt-in packet capture with changed regions, bounded refresh, orientation, pause and backpressure. | Compare static and changing frames on mono, portrait and landscape. Recover after a missed region. No capture cost when off beyond measured idle overhead. |
| 19L | Add separate time-limited remote gestures with local takeover. Enforce eg_shell_private before capture, transmission and input. | Test rotation, letterboxing, out-of-date frames, stuck pointers, local interruption and privacy transitions. Clear pending frames, canvas and input. No remote unlock, power or approval actions. |
| 19M | Integrate Settings and **Layout Manager** with live preview, reorder, undo, validation, apply and rollback. | Match device rendering and manager limits. Exercise simultaneous local edits, invalid layouts, save failure and restart persistence. |
| 19N | Integrate Tools Manager, Add-on Manager, Recents and automation review. | Filter private history. Test disabled tools, incompatible packages, dependency failures, dry runs and local approval. Deny arbitrary commands and scripts. |
| 19O | Add internal and SD browsing, metadata, constrained previews and scoped file operations. | Enforce allowed roots on the owner. Test aliases, malformed paths, reserved names, clipboard actions, read-only media, quota and collisions. Exclude credential stores and private staging. |
| 19P | Add verified chunked transfers, multi-selection, progress, cancel and safe retry. | Verify content before publication. Interrupt each boundary, swap media, expire a session and simulate a full destination. Never delete the source before successful move verification. |
| 19Q | Integrate GPS status, offline maps, package coverage and optional location sharing. | Default to redacted status. Test one synthetic browser-to-device location hint with permission, accuracy, expiry and clear. No automatic GPS export, provider calls or background tracking. |
| 19R | Integrate Diagnostics, Memory Details, resource pressure and redacted audit history. | Link a warning to its cause, recovery and job. Inspect exported support data for synthetic secret, location and identity markers. |
| 19S | Add versioned configuration backup and restore review. | Preview differences, validate target and schema, reject tampering and incompatible profiles, require local approval and recover from interrupted apply. Exclude keys, pairing state and private books. |
| 19T | Integrate approved update workflows through existing signed OTA and add-on owners. | Exercise synthetic valid and rejected packages, compatibility, progress, cancellation, trial and rollback status. No raw firmware write route or remote activation. |
| 19U | Apply Phase 13 category and per-tool grants to sessions, capture, queues, transfers, history and power holds. | Test 0/8/16/32 MiB PSRAM and varied flash. Reduce refresh and preview quality first. Preserve local UI, lock, cleanup and GPS logging under pressure. |
| 19V | Run browser, simulator and API regression suites with Callisto-derived cases. | Exercise five packet, four LVGL comparison and five headless profiles. Test both desktop and mobile browser layouts with real browser interaction and API assertions. Publish sanitized captures only. |
| 19W | Stress concurrent sharing, GPS logging, files, connectivity changes, lock cycles and slow clients. | Record p50/p95 input latency, frame rate, bytes, peak heap, largest block, queue depth, drops and recovery against sharing-off baselines. Require zero leaked private markers, orphaned grants or silent data loss. |
| 19X | Verify native isolation and release artifacts. Package desktop launcher, browser assets, tour, review images, manifest and results. | Compare compact, enhanced, headless and feature-disabled S3/P4 builds. Verify hashes, partitions, symbols and size budgets without relaxing existing gates. Reconcile full CI after authorized push. |

## Review and Phase 20 handoff

Checkpoint internally after 19D, 19L and 19T. At 19X report each step with evidence, unsupported profiles and unresolved risks. Distinguish browser simulation, shared owner tests, linked native services and physical qualification. Hand Phase 20 the capability matrix, reproducible workloads, measured limits, failure recovery instructions and deferred device checklist. Never count a mock success as a verified native operation.
