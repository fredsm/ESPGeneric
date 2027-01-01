# Phase 18 - Device lock, Vault and IDWallet

**Plan finalized 2027-01-01. See [offline results and open work](stage-18-results.md).** Start from main `2ef7de8` and [Phase 17 CI](https://github.com/fredsm/ESPGeneric/actions/runs/53202476825). The baseline is 268 host tests, five headless profiles and 278 native cases across S3 and P4. See the [roadmap](stage-14.md#roadmap-through-phase-20).

Deliver 18A through 18X in one implementation pass with internal checkpoints and one consolidated review. Build the [desktop experience](../simulator/README.md) first. Use synthetic records, virtual clocks, disposable filesystems, test keys and mocked consumers. No real credentials, identity documents, live services, physical media, serial access, flashing or hardware testing. Leave Guition, C6 and backups untouched through Phase 20 and separate authorization.

## Desktop walkthrough to build first

1. Swipe down to Quick Controls. **Touch lock** keeps its existing hold gesture. **Lock device** opens setup when needed, then locks immediately. A locked clock accepts only wake, screen off and local PIN entry. Settings > Security manages the PIN, idle timeout and screen-off behavior.
2. Swipe up to Tools > **Vault**. Create a passphrase, add a credential, mask or briefly reveal it, then choose a named consumer under **Permitted tools**. Compare **Permitted lock** and **Full lock** using a simulated GPS provider. Show a reason for denial without displaying the credential.
3. Open Tools > **IDWallet**. Add a membership card, set a favorite, inspect a barcode, then mark a second card sensitive. Show a neutral placeholder until a fresh challenge succeeds. Import a synthetic Catima collection, review duplicates and cancel a second import.
4. Repeat with display sleep, Home, swipe navigation, Recents, a removed card and a restart. Return to a safe screen every time. No shortcut, back stack, long press or recent item may reopen revealed data or replay a write.

## Decisions and reuse

Use the local TWatch Ultra Callisto checkout at `38e51cb`. Review its `docs/vault-manager.md` and `docs/idwallet.md` alongside the source. Preserve applicable notices and provenance, including [Callisto's license](../simulator/CALLISTO-LICENSE.txt). Port portable code and tests directly where compatible. Keep the sibling tree optional after import.

| Callisto source | Adaptation in ESPGeneric |
|---|---|
| `src/pin_lock_screen.*`, `simulator/tests/pin_lock_test.cpp` | Reuse challenge, wake, cancel and protected-clock behavior through the existing shell and sensitive keyboard. |
| `src/vault_manager.*`, `vault_requirements.h`, `vault_screen.*`, `encryption_manager.*`, `encryption_sd.*` | Port record validation, references, grant revisions, requirements, session invalidation and backup flows. Replace direct storage, platform key calls, task ownership and LVGL widgets with existing owners. |
| `src/idwallet.*`, `idwallet_screen.*`, `scripts/prepare_catima_import.py` | Reuse card validation, index revisions, Catima parsing, image pairing, favorites and scan flow. Adapt the file paths, privacy boundary and memory ownership. |
| `src/idwallet_barcode.cpp`, `idwallet_matrix.*`, `idwallet_pdf417.*`, `idwallet_pdf417_table.h` | Port supported encoders and test vectors. Resolve QR and Code 128 dependencies and licenses separately. Draw through the packet renderer. LVGL remains a desktop comparison. |
| `simulator/tests/vault_test.cpp`, `vault_ui_test.cpp`, `vault_requirements_test.cpp`, `idwallet*_test.cpp` | Preserve positive and negative cases, record exclusions, and add ESPGeneric launch, storage, resource, restart and privacy regressions. |

### Access boundaries

| State | Local user | Tool or background request |
|---|---|---|
| Device locked | Protected clock and PIN only. Consume incidental gestures and buttons. | Deny new secret access. Revoke outstanding sensitive results. Unrelated background owners may continue. |
| Vault unconfigured or full lock | Explicit setup or passphrase challenge as appropriate. Manual full lock survives restart. | Deny all record access. Missing or damaged state cannot trigger provisioning. |
| Permitted lock | No browsing, editing or revealing Vault records. | Only an enabled, authenticated consumer with an exact record grant and matching purpose may use the requested value. |
| Vault unlocked | Time-limited local administration. Require renewed authorization for high-impact actions. | Keep explicit grants even while unlocked. An administrative session never grants another tool blanket access. |
| Sensitive card | A user-configured device PIN authorizes one card and action. Recheck on edit, delete or changing sensitivity. | No card access through add-ons, automation, remote input, screen sharing or diagnostic APIs. |

- Keep the device PIN, Vault passphrase and existing HTTPS management identity independent. No factory PIN, shared fallback, default allowlist or universal unlock. Device unlock alone cannot unlock Vault. Start in full lock after setup. Permitted access requires explicit opt-in and an eligible key provider. Resume it after reboot only when explicitly configured and the device is unlocked.
- IDWallet remains a separate optional tool. Share protected storage primitives without forcing Vault provisioning for ordinary cards. Require an eligible protected key provider and PIN for sensitive cards. Refuse sensitive operations when either is missing. Never silently save unprotected copies. Protect the card number, notes, barcode, images, titles and index metadata for sensitive cards.
- Use internal private storage as the authoritative store. Removable media is optional for import, encrypted backup and explicitly enabled verified mirrors. A mirror cannot replace a live store or silently become a portable backup. Document any plaintext import source that remains. Do not automatically migrate existing Wi-Fi, GPS, Panel or add-on credentials.
- Keep generic builds optional and board profiles factual. A simulator key provider is test-only. Record actual native key protection and unsupported configurations before enabling persistent background use. Never burn eFuses, provision real keys or change secure boot or flash settings in this phase.

## Implementation sequence

| Step | Deliverable | Offline acceptance |
|---|---|---|
| 18A | Audit Callisto source, test coverage, dependencies, licenses, ESPGeneric storage namespaces, launch paths and baseline costs. | Produce a reuse map and threat model covering lost device, copied media, untrusted imports, add-ons and remote viewing. Separate UI privacy from protection at rest. |
| 18B | Define optional device-lock, protected-storage, Vault, IDWallet and barcode components. Audit IDs 12 and 13 for Vault and IDWallet before assigning them. | Resolve minimal, lock-only, Vault-only, Wallet-only and combined profiles. Preserve existing IDs, manager preferences and builds without these tools. |
| 18C | Build the simulator walkthrough, synthetic accounts and cards, fake time, failure switches, disposable key store and restart fixtures. | Navigate the full flow at 240x320 and 128x64 first. Clearly identify mock states. Run without the sibling checkout, network or SD. |
| 18D | Centralize sensitive-view and input policy across shell, keyboard, packet output, simulator and future Panel capture. | Gate capture before composing sensitive pixels. Test pending frames, transitions, modals, previews, LVGL, screenshots and stale buffers with canaries. Never include raw secrets in traces. |
| 18E | Port PIN setup, confirmation, authenticated change, challenge, cancellation and retry delays to Settings. | Reject unset/default PIN authorization, mismatch, stale callbacks and rapid retries. Preserve retry state across restart. Test time rollback, damaged settings and interrupted change without erasing data. |
| 18F | Integrate lock on boot, explicit lock, inactivity, screen off, wake, power transitions, touch lock and button actions. | Exercise Home, Recents, shortcuts, notifications, remote input and held buttons. Wake consumes the triggering event. Clear partial PIN entry and return to the protected clock. |
| 18G | Specify a versioned protected record format, key-provider interface and recovery policy. Use established authenticated encryption, randomness and passphrase derivation libraries. | Verify host and native-format interoperability with published library vectors and synthetic files. Reject altered headers, wrong keys and truncated input. Calibrate cost within available grants. No custom cryptography. |
| 18H | Implement private internal records, authenticated index publication, storage generation checks and staged recovery. | Inject failures at every write, flush, rename and restart. Recover the last complete state or report recovery required. Block private paths and aliases from File Manager and web file access. |
| 18I | Implement Vault create, unlock, change passphrase, timed relock, permitted lock, persistent full lock and session epochs. | Cancel delayed unlock on exit or lock. Verify passphrase changes preserve records and older backups retain their original phrase. No silent reset or destructive recovery. |
| 18J | Port Vault list, search, create, edit, reveal, mask and confirmed delete for notes, credentials, Wi-Fi, API, codes, custom fields, files and key handles. | Check field limits, long input, duplicate names, canceled edits, low memory and timeout during reveal. Avoid truncating secrets. Keep raw keys out of the UI. |
| 18K | Implement explicit per-record tool grants, exact references, preferred selection, grant revision and bounded redacted audit history. | Deny forged caller IDs, disabled tools, stale sessions, broad origin matches and revoked grants, including during a pending operation. Clearing an allowed tool invalidates its pending output. |
| 18L | Port requirements and consumer adapters for Wi-Fi, GPS or maps, add-on downloads and the future Panel. | Use mock consumers for success, denial and missing configuration. Bind the actual consumer, origin and purpose. Never pass raw secrets to scripts or expose a general credential reader. |
| 18M | Add secure file import, explicit export, encrypted portable backup, optional mirror and restore to empty storage. | Check wrong phrase, interrupted restore, missing index, stale mirror, media replacement, full disk and collision. Verify before publishing. Explain remaining plaintext and never overwrite a live Vault. |
| 18N | Port IDWallet list, favorites, category, color, number, barcode, encoding, expiry, notes and optional front/back images. | Add, edit, reorder, search, remove and reload with and without SD. Handle missing images, duplicate labels, unknown dates and stale index revisions. |
| 18O | Protect sensitive cards independently of Vault administration. Bind PIN approval to card, revision, action and session. | Challenge again after leaving, sleep, lock, timeout or revision change. Verify protected index, image, mirror and backup contents. Refuse unsupported protection or a partial sensitivity change. |
| 18P | Port linear symbols for EAN-8/13, UPC-A/E, Code 39/93/128, ITF and Codabar. | Compare module patterns, check digits and quiet zones with known vectors. Independently decode rendered synthetic values on the host. Reject invalid characters and lengths. |
| 18Q | Port QR, Aztec, Data Matrix and PDF417. Implement full-screen scan, rotation where supported, temporary brightness and automatic exit. | Test independent decoding, encoding, contrast, integer scaling and margins. Report too dense or unsupported instead of clipping. Restore brightness and release buffers on every exit. |
| 18R | Adapt Catima v2 and legacy CSV preparation, image matching, preview, conflict handling and cancellable import. | Bound archive expansion, rows, fields and image dimensions. Reject traversal, malformed input and collisions. Verify quoted and multiline fields, media swap, retries, duplicate skips and accurate counts. |
| 18S | Integrate Tools Manager, Add-on Manager, Layout Manager, Settings, Quick Controls, Recents and local automation policy. | Enforce the same gate at every entry point. Hide sensitive history and thumbnails. Disabling or uninstalling a consumer revokes its use without deleting user records. |
| 18T | Apply Phase 13 category and per-tool minimum, preferred percentage and maximum grants to buffers, indexes, image decode, import and background work. | Test synthetic 0/8/16/32 MiB PSRAM and varied flash quotas. Shed previews first. Preserve lock and cleanup capability, deny excess work and never weaken protection under pressure. |
| 18U | Integrate sleep, shutdown, cancellation, redacted diagnostics and crash recovery across storage and UI owners. | Interrupt each long operation. Clear sensitive buffers and pending input, release grants and handles, restore screen state, and confirm no unexpected unlocked restart or leaked data. |
| 18V | Replay Callisto-derived vectors and the end-to-end workflows on five packet and four LVGL desktop profiles plus five headless profiles. | Check 128x64, 240x320, 410x502, 480x800 and 800x480. Publish only safe UI captures. Verify capture denial separately from local barcode decoding. |
| 18W | Stress concurrent GPS logging, file transfers, card import, simulated connectivity, lock cycles and repeated unlock/cancel requests. | Measure lock response, queue peaks, polling gaps, memory, storage throughput and cleanup. Compare with Phase 17. Require no silent losses, orphaned leases, unredacted output or stuck elevated brightness. |
| 18X | Build S3 and P4 isolation and combined fixtures. Produce a Windows simulator, sanitized review bundle, results, manifest, size comparison and handover. | Run host discovery, headless and desktop suites, extracted launchers, artifact, symbol, partition and size checks. Preserve existing limits. After authorized push, reconcile full native CI against the updated catalog and resolve failures. |

## Completion and Phase 19 handoff

Record each step as passed, unsupported on named profiles, or open with evidence. A preview, an unverified encoder or a mocked provider cannot establish native readiness. Document which data is visible while locked, what survives restart, what a lost PIN or passphrase means, and which backups are recoverable. Do not claim physical scan performance, secure key provisioning or hardware qualification.

Hand Phase 19 a shared capture-denial check, remote-input restrictions, redacted status and purpose-bound consumer interface. Panel must be able to show that a screen is private without receiving its contents. Keep live Panel expansion in Phase 19 and hardware qualification after Phase 20.
