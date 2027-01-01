# Phase 13V–13X | Cross-board validation and release review

**Release on hold.** Local validation covers ESP32-S3 and ESP32-P4 with ESP-IDF v5.5.2. The clean full native CI run and physical qualification remain open. No flash writes, board probes or hardware tests were performed.

The 2026-12-31 working tree on main at f274088 passed the 259-test host run. The subsequent 22-test rerun included a new capacity-profile check, for 260 distinct tests in total. The board and firmware configuration schema checks and local documentation links passed.

## 13V | Regression coverage

Run `python -m tools.verify_phase13` from the repository root. It uses temporary build directories, resolves the CI catalog against its independent budgets, and checks the generated board and composition stamps, flash and PSRAM sizes, feature flags, budget source presence and OTA identifiers. Counts overlap where a named configuration is also exercised by CI.

- 134 S3 and 136 P4 CI selections include 76 non-publishable fixture cases. The named catalog has 17 configurations.
- The storage and A/B workload traverses all 15 declared board and memory selections. Each must round-trip through its firmware request, leave data space inside flash and have a distinct OTA compatibility ID. The generic S3 includes 2 MiB quad and 8 MiB octal PSRAM. Generic P4 includes 16 and 32 MiB HEX. Both include PSRAM-off choices.
- The C capacity test uses each target's generated SDK adapter harness. It crosses 4, 8, 16 and 32 MiB flash with 0, 2, 8 and 32 MiB PSRAM. These 16 synthetic pairs per harness do not imply physical support. With zero PSRAM the pool stays empty. With 2, 8 and 32 MiB usable the image target is 512, 1,024 and 2,048 KiB respectively. The test combines a 50% category capped at 8 MiB with a 25% member bounded to 512 KiB–2 MiB. It also rejects undersized flash and exhausted reserves.
- Separate partition tests validate 16 factory/A/B and FAT combinations, damaged tables, image growth limits and incompatible layout changes. Generation alone does not establish native linkability.

## 13W | Workload results

The owner loop is cooperative. Host tests interleave continuously due foreground and background tools, event bursts and simulated heap fragmentation. They model logical concurrency on one owner, with no simultaneous calls into non-thread-safe APIs.

| Per target | Observed result |
|---|---|
| 10,000 scheduler rounds, four events every fourth round | 10,000 FIFO deliveries, zero additional drops, maximum wait three dispatch intervals |
| Injected timer cost 2,100 µs against a 2,000 µs slice | One tool step per pump, 5,000 each, cumulative gap at most one step |
| 100 pressure episodes while both tools remain active | 100 delayed recoveries, two peak lanes, zero active lanes and owner mask after cancellation |
| Storage under pressure | 1,024-byte cache peak reclaimed, maximum read chunk reduced from 2,048 to 512 bytes, 32 removal/remount iterations |
| HTTPS, automation, power and OTA | Accept and reject trials per target, each with 1,440 simulated minutes including 24 injected automation timeouts, service restarts and OTA cancellations |

The authenticated service harness uses SDK stubs and overrides the HTTPS buffer range to exercise boundaries. It checks power lock balance, service cleanup and management quiescence. These are simulated intervals and logical byte counts. Physical throughput, actual TLS heap peaks, battery consumption, scheduling jitter and watchdog behavior require hardware.

### Native comparison

The four [13A](stage-13a.md) controls use generic 4 MiB flash, PSRAM off and the factory layout. Headless denotes `stage6-headless-complete`. Parentheses give changes in bytes from 13A. Margin uses the existing Stage 0 DIRAM limit.

| Target and build | Binary | Image | DIRAM | DIRAM margin |
|---|---:|---:|---:|---:|
| S3 minimal | 169808 (+544) | 169695 (+540) | 48951 (+16) | 1976 |
| S3 headless | 212928 (+528) | 212819 (+540) | 55111 (+16) | 8344 |
| P4 minimal | 177840 (+560) | 177520 (+550) | 66640 (+16) | 1976 |
| P4 headless | 230080 (+544) | 229748 (+550) | 74422 (+8) | 10252 |

All four passed artifact, flash map, composition and size checks. ELF inspection found capacity probing and excluded optional budget, work monitor and arena apply symbols. Replaying the native compile commands with `-fstack-usage` gave unchanged minimal `app_main` frames of 80/96 bytes (S3/P4) and unchanged headless frames of 128 bytes for `app_main` and 176 for `console_command` on both.

The service comparison uses each physical `workload-demo` twice, once with the entire optional `resources` field omitted. Both builds retain the same board, enabled PSRAM, 32 modules and A/B OTA identity. This isolates the cost of opting into adaptive service settings. The comparison does not include a physical network or display driver.

| Target | Control bin / image / DIRAM | Adaptive bin / image / DIRAM | Added bin / image / DIRAM |
|---|---:|---:|---:|
| S3 | 599632 / 599511 / 69039 | 605440 / 605331 / 69311 | 5808 / 5820 / 272 |
| P4 | 661936 / 661542 / 93982 | 668096 / 667706 / 94246 | 6160 / 6164 / 264 |

Both pairs passed native manifest digest, flash map, composition and symbol checks. The added DIRAM is under 0.4% of the corresponding service control on each target. The measured differences apply to these configurations only.

The adaptive service frames for S3/P4 were 272/320 bytes for `app_main`, 64/64 for `eg_work_pressure`, 80/64 for `eg_work_page` and 176/176 for `console_command`. Compiler frame sizes cannot establish task stack high-water marks. Linked DIRAM includes static data and code assigned to that class.

## 13X | Migration and release gates

1. Choose one [physical board definition](stage-13c-f.md) per installed variant. Use a v2 firmware request and explicit `enable_psram`. The bare Guition ID now means rev3. Early silicon has its own leaf. Keep unknown PSRAM disabled and treat Guition's 32 MiB as provisional.
2. Existing configurations may omit `resources`. Add [category and member settings](stage-13g-i.md) incrementally. Check reserves, simultaneous minimums and hard maxima. Preferred percentages guide runtime grants on usable capacity. Flash offsets and compile-time backing limits are fixed for the image.
3. Resolve with `python tools/build.py --configuration devkitc-s3-workload-demo --validate` or `guition-p4-workload-demo`. Build in the resulting isolated directory. Check generated partitions, flash arguments, image growth room and OTA compatibility before deployment. A change to runtime tuning can alter the build fingerprint while preserving OTA compatibility. A changed layout or board binding requires a separate migration and data preservation review.
4. Run the host suite and generation check, then run full native CI on the candidate commit. The two full-mode minimal jobs also compile and verify the matched service pairs. Check both matrix shards, including fixture and hosted cases. Keep the original Stage 0 budgets. No release artifact is approved by this report.
5. Separately resume hardware work only when authorized. Resolve Guition normal-boot USB disappearance first. Preserve the installed USB-primary build, private factory backups and C6. Verify installed capacities, cold starts, heap and stack watermarks, power transitions, SD and radio coexistence, mixed-load latency, recovery and OTA rollback on representative boards before deployment.

### Reproduction

Use a host C compiler with the repository test dependencies. Use the pinned ESP-IDF shell for native comparisons. Omit `--build` to inspect an existing pair. Rebuild from a clean candidate checkout for release evidence because an artifact digest alone cannot prove source freshness.

```sh
python -m unittest discover -s tests -v
python -m tools.verify_phase13
python -m tools.verify_phase13 --native esp32s3 --build
python -m tools.verify_phase13 --native esp32p4 --build
```
