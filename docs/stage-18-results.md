# Phase 18 offline results

2027-01-01, local work on main after 2ef7de8. [Plan and reuse map](stage-18.md) and [desktop walkthrough](../simulator/README.md#vault-and-idwallet-preview).

**Synthetic preview only.** The local tests exercise user flows, storage failures and build combinations. They do not establish production credential safety. No real identities, accounts, media, serial connections, flashing or hardware tests were used.

## Scope and evidence

| Step | Verified locally | Limits and further work |
|---|---|---|
| 18A | Reviewed Callisto 38e51cb. Reused portable linear, matrix and PDF417 sources, QR and Code 128 from LVGL. Adapted PIN, Vault and import behavior to C owners. | See risks below. Sibling sources are unnecessary at runtime. |
| 18B | IDs 12 and 13. Both targets resolve five optional combinations. Ten isolated shell objects compile without GPS. | Full linked images tested for combined profiles. |
| 18C | 66 commands from setup through lock and return Home. Fake stores and separate restart directories. | Use one interactive process per directory. |
| 18D | Snapshot gate, redraw, masked input, protected reveal and scan denial, redacted traces. | OS screenshots, external cameras, crash dumps and all residual renderer buffers are outside the verified boundary. |
| 18E | Setup, PIN challenge, persisted retry delay, failure after tamper and changed Vault phrase. | PIN cost on devices and power interruption remain unmeasured. |
| 18F | Protected boot, clock, explicit and screen-off lock, Home and re-entry. | Uses display timeout and fixed private deadlines. Exhaustive button and remote event ordering remains open. |
| 18G | Authenticated storage v1, altered record and wrong phrase rejection. Both crypto adapters compile. | OpenSSL and the ESP-IDF mbedTLS sources exchanged both book types in both directions on the host. Physical flash remains untested. |
| 18H | Separate NVS namespace and host files. Mutation rollback, truncation and recovery tests. | No physical crash consistency test or claim of anti-rollback. |
| 18I | Separate administrative and permitted access, lock epoch, passphrase rotation and restoration with original phrase. | The UI schedules derivation on a worker. Cancellation invalidates its output immediately. A running library call finishes before the slot is reused. |
| 18J | Eight Vault types with bounded fields, timed reveal, search, edits, deletion and generated key material hidden from views. | Custom uses the common fields. No hardware-backed key operations. |
| 18K | Exact ID, origin, kind, grant and epoch. Eight redacted events. 10,000 availability checks with stale and revoked requests. | One named grant per row. Automatic preferred matching and asynchronous revocation are open. |
| 18L | Offline Wi-Fi, Maps, Add-ons and Panel mock targets. Maps exercised through UI and service. | Callback binding assumes trusted firmware. Never expose this API to scripts. Live consumer integration remains separate. |
| 18M | Fixed 384-byte file limit. Confirmed and authenticated plaintext export, collision, simulated SD backup, authenticated internal restore to an empty store. | Manual snapshots only. No continuous mirror. Injected short write and failed rename left no published file. Retry skipped an abandoned staging file. Actual media removal remains untested. |
| 18N | Wallet editor, favorites, categories, expiry, color, search, move to first, rollback and reload. Optional 48x32 previews. | Two color choices. Imported images are reduced to monochrome. |
| 18O | Sensitive card placeholder and fresh PIN. Action, record, epoch and revision checked at confirmation. Images and flags use the encrypted book. | Presence and count can be visible to a PIN holder. |
| 18P | Nine linear formats independently decoded. | One positive public vector per format. |
| 18Q | QR, Aztec, Data Matrix and PDF417 independently decoded. Full-screen packet output, density checks, temporary light request and cleanup. | Verification reads synthetic module grids. Rotation, optics and physical brightness unqualified. |
| 18R | Bounded ZIP preparation, image matching, quoted CSV, preview, cancel, incremental commits and duplicate skips. | Input and staging copies remain plaintext. No all-or-nothing batch transaction. |
| 18S | Shell launch policy, Settings, Quick Controls and private exit cleanup. | Review every future automation and Panel entry. No remote private data or actions should be added. |
| 18T | Capacity-capped record allocation, transfer grants, import limits, pressure handling and four simulated memory sizes. | Phase 13 grants cover each book and its scratch allowance. Encoder admission uses a size estimate. Library allocator overhead is not instrumented. |
| 18U | Shutdown clears sessions, import drafts and scan buffers. Fault and restart tests fail closed on damaged PIN data. | Persistent media errors can leave staging files. No secure erase guarantee. |
| 18V | Nine desktop and five headless profiles passed. 234 review PNGs include setup screens only for private tools. | No screenshots of revealed values or scannable private cards. |
| 18W | Seven simulated unlock, parse and lock cycles during GPS, copy, pressure and connectivity changes per mixed run. | Parsing overlaps copy. Concurrent card writes are serialized. See timings below. |
| 18X | Windows archive, review archive, manifest, local IDF verification and host suite. | Track the full native run in the project handover. |

## Storage and privacy

Each book uses a 52-byte header with magic, book number, 16-byte salt, 12-byte nonce, revision and 16-byte tag. Authenticated data covers the header preceding the tag. Payload is a sequence of 1,012-byte fixed records. This version assumes the checked little-endian layout. OpenSSL and mbedTLS provide PBKDF2-HMAC-SHA256 at 120,000 iterations and AES-256-GCM. Changing a phrase encrypts the book again. Backups keep their earlier phrase. Retry counters live separately. File size reveals approximate count.

A copied book permits offline guessing, especially for a short PIN. Retry delays protect the normal UI only. Deletion, replacement with an older valid book, untrusted native code, and exposure of a live process remain risks. Review entropy, device binding, provisioning and rate limiting before considering real data. A lost secret has no bypass. Preserve the original encrypted files. A backup requires its original PIN or phrase and an empty destination. Never overwrite a live store to try recovery.

The simulator uses eg-private-0.bin through eg-private-5.bin for the wallet, Vault, two retry counters and two backup objects. Native storage uses eg_private in NVS. The User directory only handles explicit transfers, CSV and encrypted SD copies. Import leaves the source intact. Plaintext export uses User/vault-out.bin and a temporary file. Check the medium for .egprivate.tmp after interruption. The simulator capture predicate eg_shell_private is the starting point for Phase 19. Panel should return a private status without requesting pixels or forwarding input.

## Follow-up verification

The UI dispatches PBKDF2 for setup, unlock, reauthentication, restore and phrase changes to a single worker. The owner keeps control of storage and checks the epoch, salt, record identity and revision. The worker holds fixed buffers and never publishes an object. Cancellation invalidates the operation and releases the provisional grant. After the change, mixed copy rates ranged from 14.1 to 62.3 KiB/s across the nine profiles with no GPS or input losses. Lock cleanup took at most 145.7 microseconds per profile. The stress replay exercises 116 overlapping owner iterations per seven requests, including GPS and file transfer activity. It waits at explicit test checkpoints for reproducibility.

The optional firmware configuration field `resources.buffers.private` uses the same min, preferred percentage and maximum rules as other providers. The category uses the available memory snapshot. Each member uses the category target. By default the category requests 20 percent with a 16 KiB floor and a 256 KiB ceiling. IDWallet requests 60 percent and Vault 40 percent. Each requires at least 8 KiB. An insufficient grant denies the operation. A permitted Vault retains its charge until full lock. Example for a composition with both tools enabled

```json
{"buffers":{"private":{"min_bytes":16384,"preferred_percent":15,"max_bytes":98304,
 "members":{"vault":{"min_bytes":8192,"preferred_percent":40,"max_bytes":32768},
            "idwallet":{"min_bytes":8192,"preferred_percent":60,"max_bytes":65536}}}}}
```

The generated-rule host test uses 245760 available bytes, admits 36864 category bytes and checks the 14745 and 22118 byte member targets. For cross-provider testing run `python simulator/verify_private_exchange.py <IDF_PATH>/components/mbedtls/mbedtls build/18-mbed` with host CMake, Ninja and OpenSSL. Each provider writes both synthetic books. The other rejects modified ciphertext, opens both originals and rotates both phrases. The original writer verifies the rotated output. This tests library compatibility on the host without target execution.

SD publication skips existing staging files, verifies length and content, rechecks media identity and publishes only to an absent destination. If all eight staging slots are occupied, inspect the medium before cleaning abandoned .part files. Neither unrelated staging files nor a completed backup are overwritten. Failed internal restore and a failed update of a previous backup are covered in security.txt.

## Validation

Initial discovery passed 270 host tests and the Phase 13 regression covering 15 capacity profiles. The follow-up adds a generated-rule host test. Run host discovery with python -m unittest discover -s tests, then python -m tools.verify_phase13. Run simulator/check.py with a preview executable and separate results directory. Add --compare --desktop for the SDL and LVGL build. Run simulator/verify_symbols.py against the executable with Pillow and zxing-cpp. The suite uses private.txt, private-files.txt, private-workload.txt and security.txt. OpenSSL development files are required when building the preview.

Five packet sizes cover 128x64, 240x320, 410x502, 480x800 and 800x480. LVGL comparison covers the four color sizes. The extracted Windows archive passed nine launcher smoke tests and 16 repetitions per replay across 0, 8, 16 and 32 MiB simulated PSRAM. Archives and SHA-256 manifest are local under build/ESPGeneric-Phase18*.

Mixed desktop runs copied 8,192 bytes each with zero GPS gaps, receive losses or input drops. Peak pending samples ranged from 2 to 4. Maximum lock cleanup by profile ranged from 14.7 to 442.8 microseconds, excluding unlock. Estimated peak book workspace ranged from 24,392 to 48,680 bytes. Mixed copy throughput was 11.2-17.7 KiB/s versus 227.2-6,091.5 KiB/s in the GPS-only replay on this busy host. These wall-clock measurements include scheduling noise. These initial measurements preceded the worker change. Storage and authenticated publication still execute on the owner.

| ESP-IDF 5.5.2 combined fixture | Binary bytes | Image bytes | DIRAM bytes | Binary delta from GPS offline | DIRAM delta |
|---|---:|---:|---:|---:|---:|
| ESP32-S3 | 555440 | 555323 | 77755 | +82448 | +4020 |
| ESP32-P4 | 638704 | 638306 | 104420 | +105440 | +4708 |

Artifact digests, component selection, flash map and size limits passed. New non-publishing fixtures bring the catalog to 139 S3 and 141 P4 cases. Existing limits were preserved. No Guition or C6 changes were deployed.
