# Phase 20 | Offline acceptance report

2027-01-01, local candidate based on `346c0c9`. [Plan](stage-20.md) · [Desktop tour](../simulator/README.md#phase-20-desktop-review) · [Board checklists](stage-20-hardware.md)

**Decision.** Desktop acceptance passed. Use the comparison launcher for a synthetic review. Keep both physical boards on hold. The DevKitC reference is a candidate pending unit identification. The installed Guition USB-primary build still lacks normal-mode boot evidence. There was no board access, flash, radio test or factory backup operation.

## Desktop and capability matrix

The Windows package includes nine individual profiles, **Compare devices.cmd** and **Open Panel.cmd**. Comparison launches independent 240x320 and 480x800 packet instances with separate writable directories. The browser companion has its own simulated device. For source builds follow the [simulator setup](../simulator/README.md). The review archive opens locally at `index.html`.

| Surface | Exercised behavior | Boundary |
|---|---|---|
| 128x64, 0 MiB | Packet list, page controls, keyboard and compact diagnostics | No LVGL on mono. Dense content needs paging or a larger screen. |
| 240x320, 0 MiB | Packet and LVGL, touch and controls | Also used for the fixed-geometry 0/8/16/32 MiB sweep. |
| 410x502, 8 MiB | Both renderers, private flows and manager editing | Simulated watch geometry. |
| 480x800, 32 MiB and 800x480, 8 MiB | Both renderers, portrait and landscape walkthroughs | Panel stress separately uses 16 MiB portrait and 32 MiB landscape. |
| SDL-free host | Five packet replays and restricted Panel | A headless replay still renders synthetic frames. |
| S3 RGB and P4 DSI touch fixtures | Combined shell, managers, GPS, private tools, flash storage and Panel linked | Synthetic pin declarations, no physical network or display qualification. |
| Network Studio builds | S3 Wi-Fi and P4 Ethernet with authenticated management | No local display agent. No real network connection. |

### What is in the Tools drawer

All five full simulator geometries expose eight built-in entries before policy edits. IDs come from [the reference registry](../components/eg_reference_tools/include/eg_reference_tools.h). Smaller screens paginate. Optional native builds can expose fewer entries.

| ID | Tool | Requirement and behavior |
|---|---|---|
| 1 | Uptime seconds | Read the runtime clock when enabled. |
| 2 | Free heap bytes | Read the memory provider. The desktop uses a model. |
| 3 | Wait milliseconds | Valid duration, available execution slot and cancellation. |
| 9 | Diagnostics | Inspector, including Memory Details, tasks, events, crashes and reports. Missing counters must remain distinguishable from measurements. |
| 10 | File Manager | Inspector and storage. Unmounted, full or read-only media restrict actions. |
| 11 | GPS | GPS owner and a qualified source for live navigation. Includes logging, places and offline map views. |
| 12 | Vault | Private storage, lock and authorization. No Panel capture. |
| 13 | IDWallet | Private storage and authentication. Sensitive cards require renewed approval. |

Home, Favorites, System, Recents, Quick Controls and Manage are navigation surfaces. Settings, Layout Manager, Tools Manager and Add-on Manager live under management. The HTTPS Panel is a separate interface. None inflates the eight-tool count.

## Evidence by step

| Step | Result | Evidence and limits |
|---|---|---|
| 20A | Pass | Baseline [run 53230139368](https://github.com/fredsm/ESPGeneric/actions/runs/53230139368) reconciled against the catalog by target, variant and case. 275 host tests and 284 native jobs at the baseline. |
| 20B | Pass | [qualify.py](../simulator/qualify.py) runs independent directories, process timeouts, seeded input cadence, desktop, no-window, PSRAM and browser paths. The failing step retains its log and replay. |
| 20C | Pass | Home, horizontal screens, Quick Controls, Tools, Recents, long press, double press, wake, interrupted touch and keyboard modal routing. Each desktop profile ran 10,000 navigation actions plus 10,000 manager actions with zero rejected inputs or remaining owners. |
| 20D | Pass | 542 desktop scene checks matched Phase 19. 298 no-window checks. Compared routes, shared keyboard and GPS canvases. Reviewed representative mono, compact, portrait and landscape captures. Packet stays the default. A sample review cannot establish physical touch accuracy or sunlight contrast. |
| 20E | Pass | Manager edits, persistence, interrupted saves, cancellation, disabled invocation, add-on checks and private history restrictions. Deployment trust and external package distribution remain separate. |
| 20F | Pass | Extracted package exercised all nine launch configurations, two comparison slots, both walkthroughs, mixed private work and security replay. Used dummy SDL video for startup. No claim of interactive device operation. |
| 20G | Pass in model | Memory Details, pressure, task counters, events and reports exercised. Diagnostics read simulated heap and static stack information. Real per-task high water and fragmentation remain unknown. |
| 20H | Pass in model | Inspector and Panel replay verified file contents, collisions, media loss, cancellation, malformed paths, stale generation and altered digests. Browser and firmware owners have different roots and queue capacities. |
| 20I | Pass in model | Signed synthetic feed, expiry, map fixtures, GPX, trip recovery and recording alongside an 8,192-byte verified copy. No live receiver, assistance or external map service. |
| 20J | Pass in model | Protected restart, tamper rejection, private capture denial, grant checks, lock cancellation and synthetic record marker checks. No real PIN, card or key used. |
| 20K | Pass in model | The native fixture now shares the firmware operation list and calls submit, pump and query. Invalid lengths, raw remote source and denied groups fail before execution. Chrome exercised the binary owner and companion. Authentication for the owner fixture is simulated. |
| 20L | Pass in model | Automation and OTA trials use virtual time and disposable partitions. The trusted local installer is tested separately from the browser. Production identity, trust provisioning, physical staging and activation remain out of scope. |
| 20M | Pass offline | 17 named configurations, 15 capacity profiles and 89 fixtures resolved. Preserve the distinction between installed hardware and runtime enablement. |
| 20N | Pass in model | Category and member constraints, grant lifecycle and pressure tests. At fixed geometry the private workload reported 8,200 bytes peak at zero PSRAM and 48,680 bytes at 8/16/32 MiB. The configured ceiling limits growth. |
| 20O | Pass offline | Flash and recovery compatibility, reservations, transfer limits, CPU admission and sleep holds exercised by host tests. No live partition migration. |
| 20P | Pass offline | GPS, copying, Panel, lock, automation and media contention exercised in complementary workloads. Ten paired driver scenarios include 32 remounts under traffic and a masked SDK shutdown failure. See [paired SDK verification](#paired-sdk-verification). |
| 20Q | Pass in model | Adaptive service trials on both targets, each covering 1,440 virtual minutes. The 10,000-round pressure tests exercise 100 recoveries per target. These runs cannot measure day-long physical stability. |
| 20R | Measured | See timings below. Frame routes and transfer counts were checked before comparing latency. |
| 20S | Local pass | See the host and target results below. |
| 20T | Local checks | No existing limits changed. Synthetic images are excluded from deployment. |
| 20U | Prepared, hold | Exact S3 reference and stop criteria documented. User hardware has not been identified. |
| 20V | Prepared, hold | Archived UART-primary and USB-primary profiles have matching partition tables. This does not establish a cause for the USB failure. The A/B services table differs. |
| 20W | Pass | Bundled SDL, OpenSSL, LVGL and encoder notices. The review gallery has 144 public simulator views and 23 browser captures. Chrome decoded all images and checked three widths. |
| 20X | Candidate CI | The full selector covers 141 S3 and 144 P4 cases plus validation. Check the exact candidate SHA and all pages of jobs using the command below. |

## Performance

Panel gesture p95 ranged from 1.82 to 5.95 ms across nine desktop runs. Mixed iterations measured 4.61 to 13.68 ms p95. The Python broker peaked between 187,312 and 1,628,355 tracked bytes. The five SDL-free runs and nine desktop runs reported zero lost samples or dropped inputs. These numbers exclude real radio and display latency. The bounded-job test rejected the ninth concurrent job. The fixed-size memory sweep recorded no GPS gaps and at most three pending samples.

[compare.py](../simulator/compare.py) alternated the extracted Phase 19 and Phase 20 executables on the same host. Each renderer and geometry uses twelve rounds with ten warm-up actions discarded and 100 measured actions retained per round, per executable. Values below are microseconds per action. Scheduler jitter affects tail samples. These replay commands exercise the shared renderer without real presentation or touch hardware.

| Profile | Baseline median | Current median | Baseline p95 | Current p95 |
|---|---:|---:|---:|---:|
| packet-128x64 | 136.4 | 133.6 | 207.5 | 202.8 |
| packet-240x320 | 545.4 | 519.7 | 858.5 | 945.9 |
| lvgl-240x320 | 860.0 | 837.9 | 1630.3 | 1599.2 |
| packet-410x502 | 1336.9 | 1163.7 | 2150.9 | 2222.3 |
| lvgl-410x502 | 1703.4 | 1851.3 | 3083.6 | 3792.1 |
| packet-480x800 | 1802.3 | 1816.3 | 3139.3 | 3392.1 |
| lvgl-480x800 | 2107.3 | 2195.1 | 3913.8 | 3855.4 |
| packet-800x480 | 1807.4 | 2019.8 | 3640.7 | 3678.9 |
| lvgl-800x480 | 2346.3 | 2268.1 | 5134.3 | 5097.7 |

The initial loaded-host comparison showed substantial jitter. Repeating with builds and tests stopped produced the table above. A second run reversed the executable arguments (in reverse.json the baseline field is Phase 20). The 410x502 LVGL p95 increase fell from 708.5 microseconds to a 5.5 microsecond improvement. Its median remained higher by 54.2 microseconds on repeat. The 800x480 LVGL p95 varied from 5.10 to 7.09 ms on the candidate. Routes and byte counts agreed throughout. The replay does not execute the split-window layout or the stress-only timing changes. No consistent large regression was isolated. Retain packet for firmware and remeasure tail latency during future device qualification.

## Native evidence

Initial discovery passed all 277 tests, including two new CI receipt tests. Two more regression tests cover the paired native link. The new checks reject duplicate jobs, wrong commits, mixed attempts, incomplete matrices and skipped or failed cases.

Three pre-existing generic build directories contained mismatched application and ELF digests. Rebuilding both headless images and the minimal P4 image from their saved profiles restored manifest integrity. Reference S3 PSRAM and Guition bring-up products were checked from existing local artifacts. Existing compact Panel builds were inspected for Studio symbol isolation. The previous P4 GPIO run had just 16 binary bytes and 14 image bytes free under its limits. Recheck it on the candidate.

For both synthetic GPS UI profiles, a separate build adds `ota-local,ota-management` to the `studio-ui-fixture` features without selecting `ota-console`. This exercises the corrected local installer include. The binaries measured 870,016 bytes for S3 and 992,624 for P4. Both passed artifact, composition, partition and symbol checks. They are exploratory links without independent catalog size budgets. No trial was delivered.

The archived rev3 UART and USB-primary builds share the same partition digest. A different console setting cannot establish why normal USB enumeration was lost. The standalone rev3 bring-up verifier passed. The initial four-profile verifier found missing current build identities. After rebuilding those profiles, all four passed together. The table below covers 14 local catalog artifacts with verified composition, digest, layout and size checks.

| ESP-IDF 5.5.2 case | App bytes | Image bytes | DIRAM bytes |
|---|---:|---:|---:|
| esp32p4/guition-bringup-rev0-1 | 189328 | 189000 | 71064 |
| esp32p4/guition-bringup-rev3 | 190544 | 190202 | 71214 |
| esp32p4/guition-psram-rev3 | 202304 | 201952 | 80220 |
| esp32p4/guition-services-rev3 | 637552 | 637164 | 93758 |
| esp32p4/minimal | 177280 | 176970 | 66640 |
| esp32p4/paired-sd-c6 | 594272 | 593853 | 90508 |
| esp32p4/panel-studio | 680848 | 680484 | 83456 |
| esp32p4/stage6-headless-complete | 229504 | 229168 | 74422 |
| esp32p4/studio-ui-fixture | 973216 | 972826 | 109206 |
| esp32s3/panel-studio | 839616 | 839495 | 88711 |
| esp32s3/reference-minimal | 169488 | 169379 | 48951 |
| esp32s3/reference-psram | 176016 | 175899 | 52019 |
| esp32s3/stage6-headless-complete | 212432 | 212315 | 55111 |
| esp32s3/studio-ui-fixture | 852304 | 852183 | 82551 |

## Paired SDK verification

The nonpublishing [paired-sd-c6 fixture](../tests/fixtures/paired-sd-c6.json) combines SDMMC slot 0 with the C6 SDIO transport on slot 1. ESP-IDF 5.5.2 linked ESP-Hosted 3.1.0 and esp_wifi_remote 1.6.5 for P4. The synthetic configuration reserves the C6 pins, uses a 4-bit 20 MHz bus and leaves LDO4 with SD. Hosted startup before the application and automatic transport restart are disabled.

The [link check](../tools/verify_sdmmc_pair.py) inspects the P4 ELF disassembly and maps each driver's constant host table to the linked addresses. Both drivers must call the wrappers for slot setup, teardown and card negotiation. Their transaction and slot teardown callbacks must also resolve to wrappers. Global SDMMC teardown is excluded. The Hosted port in this SDK discards the slot teardown error. The new fault test simulates a plausible remaining slot count and an outer success while the inner call fails. Both slots must stop accepting transfers and retain ownership for recovery.

Use the existing CI fixture workflow with case `paired-sd-c6`. The host runtime uses synthetic media and events. The SDK check is a P4 native link only. No C6 image was built or deployed, and live SD, radio, timing and power behavior remain unverified.

## Repeat the checks

Use an ESP-IDF 5.5.2 Python environment and the matching host compiler and SDL dependencies. Start with a new output directory. Keep raw state files private. The review archive excludes credentials, device backups, session files and firmware images.

```text
python simulator/qualify.py build/sim/esp_preview.exe build/phase20 --headless build/19-headless/esp_preview.exe --chrome "<local Chrome executable>"
python simulator/compare.py "<baseline executable>" build/sim/esp_preview.exe build/phase20/desktop build/phase20/paired.json --rounds 12
python -m unittest discover -s tests -v
python -m tools.verify_phase13
python -m tools.ci_matrix --mode full
python -m tools.verify_guition
python -m tools.verify_phase20 <full-commit-sha> <merged-jobs.json>
```

Reproduce the native cases with the selection and verification steps in [CI validation](ci-validation.md). The job checker takes a JSON array of all pages from one run attempt. It checks commit identity, completion, validation and the exact case multiset. It does not authenticate a supplied file. Obtain the run from GitHub and verify the workflow conclusion independently. The Guition verifier requires matching local build identities. If a manifest fails, isolate the stale output, rebuild from its exact profile and rerun the checks. Never edit expected digests to fit existing binaries. For a failed simulator step, preserve the log, reproduce it with the same renderer and seed, fix the owner, then start a fresh acceptance run.
