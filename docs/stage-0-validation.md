# Stage 0 validation and qualification

Stage 0V–0X consolidates the foundation and distinguishes software acceptance from physical board qualification. The default configuration remains minimal and native ESP-IDF v5.5.2. No new application tasks, active peripheral drivers, heap allocations or polling are introduced by final validation. The NVS and optional serial transport use native SDK facilities as documented.

## Automated gates

1. Host Python and portable C/C++ tests: board/memory selection and all current manifest combinations; build identity, lifecycle failures, retained dependencies on failed cleanup, event re-entry/overflow, resources, capabilities, configuration format and NVS adapter, UART and USB Serial/JTAG transport adapter contracts, artifact/budget checks.
2. Six isolated native builds: each target minimal/no PSRAM, generic-configurable with diagnostics/loopback/console, and PSRAM diagnostics preset. Host selection tests cover every declared memory variant; the six native builds cover representative variants, not every variant or physical chip revision.
3. Verify actual SDK components and ELF symbols, flash/partition layout, required artifacts, SHA-256 and byte counts. Verify that flashing only writes bootloader, partition table and factory image (no settings image).
4. Record size and fail CI if the explicit per-variant ceilings are exceeded. The validator reads the pinned SDK's size report and actual binary length; an absent or ambiguous size measurement fails rather than silently skipping.

`profiles/stage-0-budgets.json` stores measured reference values from [Stage 0U CI](https://github.com/fredsm/espgeneric/actions/runs/52041870870). Each final run publishes the actual measurements, limits and pass/fail in `budget-report.json` with the firmware artifacts. Ceilings allow 8 KiB above reference linked image and binary size, and 2 KiB above linked DIRAM. These are regression guardrails, not claims about available heap or hard silicon limits. Do not automatically increase them; review any growth and keep minimal builds minimal. DIRAM is the SDK's linked memory-region usage, not runtime heap, peak stack, NVS allocation high-water mark or a measure of all RAM types.

| Processor / variant | Reference linked image (B) | Reference flash bin (B) | Reference linked DIRAM (B) |
| --- | ---: | ---: | ---: |
| S3 / f4r0 minimal | 168843 | 168960 | 48879 |
| P4 / f4r0 minimal | 176598 | 176912 | 66568 |
| S3 / f4r0 configurable | 187619 | 187728 | 53495 |
| P4 / f4r0 configurable | 200520 | 200848 | 72574 |
| S3 / f8r8-octal diagnostics | 175127 | 175248 | 51947 |
| P4 / f16r16-hex diagnostics | 188990 | 189328 | 75362 |

## Physical qualification — NOT YET RUN

Use a spare/test board or otherwise authorized hardware. Do not flash a generic profile solely because CI passed. Consult the board vendor schematic and module markings, record chip revision, flash technology/size, PSRAM mode/capacity, power and primary SDK serial routing. Verify the chosen profile and settings partition do not overwrite an existing custom layout. Back up existing firmware/data where appropriate. Do not erase NVS or all flash as part of ordinary validation. If hardware is incompatible, stop and create an accurate board profile instead of forcing a flash.

### Procedure (repeat for each target and actual board)

1. Activate ESP-IDF v5.5.2, list boards and validate an explicit board/memory selection. Start with the f4r0 no-PSRAM selection only when the actual flash configuration is compatible; it disables use of PSRAM, not proof that PSRAM is absent.
2. Build and inspect the resolved profile and artifact manifest. Flash only after verifying the actual port and board, using the native frontend with `--flash --port <actual-port>`. This is an explicit operation and includes the partition table. Use `--monitor --port <actual-port>` on the same profile. Capture boot logs. The primary console is the SDK default UART unless deliberately configured otherwise; secondary USB Serial/JTAG may provide output but no command input.
3. Confirm correct target/board/variant/SDK, normal boot with absent/valid-normal configuration, no unverified GPIO assignments or real peripherals, and internal heap diagnostics. On non-PSRAM profiles PSRAM heap is zero. Check no unsolicited reboot/reset loop. Device identity is reported as available/unavailable, not the raw factory ID.
4. Test the console build (`--feature serial-console` plus `--driver diagnostic-loopback` if desired). Confirm `help`, `status`, `memory`, `capabilities`, `managers`, `resources`, `config show` operate over the primary port. Verify invalid and overlong lines do not execute commands, console exits cleanly and a subsequent reset reopens it. Verify no radio/peripheral activation. Repeat for USB Serial/JTAG primary when a compatible actual board and an isolated native SDK configuration are available; this path is host-stub tested but not native-matrix qualified.
5. Stage `config boot safe`, `config save`, power-cycle and verify safe boot skips optional diagnostics/loopback. Console remains available in its selected build. Stage `config boot normal` and save, reset and verify optional diagnostics resume. Test `config report off` and restore on; verify unsaved settings are discarded on reset, unchanged save is refused as a no-op, and at least three cold boots preserve committed values. Do not intentionally corrupt or erase a production partition. Invalid schema/NVS fault tests are covered by mocked API tests; destructive flash fault injection requires separately authorized lab hardware.
6. For a verified PSRAM-compatible module, select the matching memory variant, build/flash with the same precautions and verify registered PSRAM heap is nonzero. Compare observed heap capacity with the actual module and SDK configuration; do not assume the full physical RAM is heap-available. Configured but unavailable PSRAM and SDK boot failures are qualification failures.
7. Record boot-time and on-demand internal/PSRAM free, minimum free and largest block. Record peak/stack measurements from a suitable debug or measurement build if needed; the current firmware does not include continuous instrumentation. Repeat resets and console load/save cycles with valid data, check the heap does not show a persistent downward trend, record driver-retained stack/memory while console is active separately. No numeric runtime heap commitments until measurements exist.
8. Preserve serial logs, artifact IDs, commit, build profile, and actual hardware details. Only promote a board to verified routing when its pin/controller ownership and electrical wiring have been independently checked and recorded. Stage 0 does not bring up real board-specific peripherals.

Example commands (replace board, variant and serial port with verified values):

```sh
python tools/build.py --board generic-esp32s3 --memory f4r0 --validate
python tools/build.py --board generic-esp32s3 --memory f4r0
python tools/build.py --board generic-esp32s3 --memory f4r0 --flash --port <actual-port>
python tools/build.py --board generic-esp32s3 --memory f4r0 --monitor --port <actual-port>
```

### Qualification record (blank until tested)

| Field | S3 actual board | P4 actual board |
| --- | --- | --- |
| Board/model/revision / chip revision | Pending | Pending |
| Flash / PSRAM / primary console | Pending | Pending |
| Commit / artifact / profile fingerprint | Pending | Pending |
| Minimal boot / console boot / PSRAM boot | Pending | Pending |
| NVS save, cold-boot persistence, safe-mode recovery | Pending | Pending |
| Internal free / minimum / largest block | Pending | Pending |
| PSRAM free / minimum / largest block | Pending | Pending |
| Runtime/stack measurements / log references | Pending | Pending |
| Routing/electrical review | Unverified | Unverified |
| Qualified by / date / result | Pending | Pending |

## Deferred by design

Board-specific hardware bring-up, shared-bus arbitration, DMA/interrupt ownership, cross-task/ISR event bridge, dynamic manager activation/recovery, crash-loop counters, secret storage, OTA/repartitioning and UI/network stacks. The optional console retains the SDK main task while open, with native driver buffers; minimal builds return after boot. Cleanup failures retain transitive dependencies and require operator recovery; a software safe-boot state is not a promise that hardware has been stopped. A license remains an owner decision. Stage 0 software foundation can close after CI; physical board qualification remains pending until the above checks are performed on each actual board.
