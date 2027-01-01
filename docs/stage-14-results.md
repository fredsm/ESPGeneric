# Phase 14 | Offline touch interface review

2026-12-31, main based on b041055. [Launch the simulator](../simulator/README.md) or review the [14A–14X plan](stage-14.md). **Retain the packet renderer on S3 and P4.** Keep LVGL 9.5.0 available as a desktop experiment. Leave production board profiles unchanged.

## 14A–14F | What is running

The desktop starts on Home. The previous UI opened the reference catalog directly. Uptime → Run and Wait → Input still use the firmware tools, input manager and keyboard. Both renderers use one C shell, one owner loop, one synthetic display and the same gesture stream. The SDL2 window and the off-screen runner share these adapters. The side window is separate from the device image.

Callisto 38e51cb supplied the two-window simulator pattern, LVGL configuration, edge behavior, shortcut ordering, recent/frequent ranking and interaction examples mapped in the plan. The [MIT notice](../simulator/CALLISTO-LICENSE.txt) accompanies the adaptations. The watch-specific C++ screen owners, Arduino calls, assets and pin assignments were left out. This is a behavioral port onto ESPGeneric's C interfaces. The comparison used the local Callisto LVGL cache. Neither the default simulator nor firmware needs a sibling repository.

## 14G–14L | Measurements and decision

Native ESP-IDF 5.5.2, production optimization flags, synthetic presentation fixtures. The S3 fixture uses 8 MiB PSRAM and P4 uses 16 MiB. Minimal and headless targets use no PSRAM. The LVGL row reuses the shell fixture's link inputs with an alternate draw function and the comparison sources. These are experimental links for size inspection only. They bypass firmware packaging and must never be installed.

| Target and build | Binary bytes | Image bytes | Linked DIRAM bytes |
|---|---:|---:|---:|
| S3 minimal | 169328 | 169219 | 48951 |
| S3 complete headless | 212432 | 212315 | 55111 |
| S3 keyboard | 287056 | 286947 | 59671 |
| S3 packet shell | 294304 | 294195 | 60927 |
| S3 LVGL experiment | 584656 | 584511 | 135319 |
| P4 minimal | 177280 | 176970 | 66640 |
| P4 complete headless | 229504 | 229168 | 74422 |
| P4 keyboard | 318864 | 318508 | 85130 |
| P4 packet shell | 326656 | 326298 | 86386 |
| P4 LVGL experiment | 623312 | 623264 | 160770 |

The shell adds 1,256 bytes of DIRAM over the matched keyboard fixture on each target. LVGL adds another 74,392 bytes on S3 and 74,384 on P4, plus 290,352 and 296,656 binary bytes respectively. Both exceed the new shell regression margins of 2,048 DIRAM and 8,192 binary/image bytes. Those margins are CI thresholds. They do not grant runtime memory. The optional experiment uses a fixed 65,536-byte LVGL pool and one 8,192-byte strip. No second scanout is needed. It lacks Phase 13 grant admission and graceful pool refusal, so it also fails the runtime integration criterion.

For the object probe use `python simulator/probe.py <shell-build-directory> <lvgl-directory>` in the IDF environment. The allocator and candidate objects together reserve 73,881 BSS bytes on each chip. Largest individual compiler stack frames in shell / candidate / allocator were 320 / 80 / 32 bytes on S3 and 304 / 96 / 48 on P4. These estimates exclude callees. The 64-bit host shell occupies 1,200 bytes and reuses 512 bytes of scratch, reduced to 128 for pressure redraws. The 480 × 800 LVGL walkthrough reported 11,488 bytes of peak allocator use and a largest free block of 51,248 bytes before teardown. Host display memory is separate, including two bytes per pixel for the preview sink and SDL textures.

### Windows x64 host replay

GCC 16.2 UCRT64, CMake Release, SDL2 2.32.10 dummy driver for smoke tests. The comparison library uses size optimization. The repeating sequence opens Quick Controls, toggles Wi-Fi, dismisses, opens Tools and returns. Discard ten warm-up actions, then time 100 using the host performance counter. Values are median / p95 microseconds from synthetic action to off-screen completion and mean payload bytes per action. Concurrent host work changes timings. The simulated clock advances independently.

| Viewport | Synthetic PSRAM MiB | Packet µs | Packet bytes | LVGL µs | LVGL bytes |
|---|---:|---:|---:|---:|---:|
| 128 × 64 mono | 0 | 139 / 175 | 1619 | — | — |
| 240 × 320 | 0 | 540 / 609 | 218718 | 605 / 1002 | 125389 |
| 410 × 502 | 8 | 1160 / 1704 | 581654 | 990 / 1522 | 335882 |
| 480 × 800 | 32 | 1452 / 1985 | 1104530 | 1307 / 2017 | 628593 |
| 800 × 480 | 8 | 1548 / 2291 | 1062562 | 1457 / 2451 | 622731 |

LVGL has smoother lettering, rounded controls and about 43% lower payload at 480 × 800. The packet renderer often repaints the background under tiles on route changes. Both sent 70,964 bytes for a single Wi-Fi change at that size. Keyboard views match pixel for pixel because both use the same firmware modal. A future LVGL trial should first bound fonts, pool and buffer grants and measure allocation refusal. No backend switches during a session.

## 14M–14U | Firmware and interaction boundaries

Select `ui-shell` explicitly. The synthetic `ui-shell-fixture` rows in [the CI catalog](../profiles/ci-build-cases.json) include presentation power, touch and display drivers. No new physical board binding is asserted. A normal boot with active UI and providers gives the shell foreground ownership. A serial-enabled recovery boot keeps console priority. There is no concurrent console reader. Shared startup logging was condensed and UI errors deduplicated to recover image space.

The [shell contract](../components/eg_shell/include/eg_shell.h) exposes screen order, service values, writable and pending masks, callback, private tools, bounded history, time and button timing. Home, Favorites and System are horizontal screens. Down opens Quick Controls and up opens Tools. The dispatcher gives modals priority, consumes wake contacts and keeps interior swipes inside tool views. Long hold opens tool options. Grid, list, pages, pins, Back, running state, cancellation and session history use the existing catalog. Six recent and six additional frequent slots are available by default. Only three tools are registered in this demo. Category is shown in detail. There is no separate category browser or resumable reference tool.

The firmware adapter currently exposes available brightness and power saving, screen blanking and touch lock. Time falls back to uptime. Unsupported services stay hidden. Touch lock is an accidental-input guard. The desktop action key and simulated radio, battery, media, volume, rotation and timeout states do not establish native bindings. No BOOT, reset or battery key was assigned. Phase 15 should connect the screen order, tool IDs, pins and button choices to validated persistent settings and management views. Keep tool identity stable when reordering the catalog.

## 14V–14X | Evidence and limits

- Nine 10,000-action runs produced 9,000 checked Uptime launches, zero rejected inputs and zero active tool owners at the end. The runner samples paints during stress. It also checks cancellation on lost contact, lock, wake, double/long press, removed screens, edge priority, private history and pressure. The expanded replay exercises grid/list, pinning, numeric and text input, suppressed masked capture, Wait completion and cancellation, and recovery after one injected display error per run.
- All four color route traces matched across renderers. Repeated 480 × 800 captures were deterministic for both. The final run produced 109 PNGs. Nine extracted Windows launcher profiles passed dummy-window startup. Headless packet replay also passed without SDL or LVGL. CI now runs the packet replay in the profile job.
- The host suite initially passed 259 of 260. The old planner-count assertion was corrected to require both shell fixtures. All 27 focused keyboard, planner and budget checks passed on rerun. Profile validation resolved 135 S3 and 137 P4 cases, 15 capacity profiles and 17 named configurations. Four keyboard/shell builds passed composition, artifact hash, flash layout and size checks. Four minimal/headless rebuilds excluded shell, UI renderer and LVGL entry points in their maps. Existing limits were preserved.
- The previous [Phase 13 CI run](https://github.com/fredsm/ESPGeneric/actions/runs/53074302596) had seven size failures. The P4 keyboard fixture now passes locally with 480 bytes of binary headroom. Other affected jobs and a fresh full hosted run remain open. The phase changes are local.
- Synthetic capacity affects the memory readings. A native no-PSRAM touch build, native 32 MiB P4 display build, shell-plus-console recovery exercise, per-allocation tracing, exhaustive label and accessibility checks, sustained device scheduling, OTA round trip and physical timing remain unverified. No physical testing or flashing through Phase 20. The Guition normal-boot USB issue remains open.

Reproduce the desktop report with [the simulator commands](../simulator/README.md). The local review archive includes the PNGs, CSV-style traces, report JSON, native size reports and the Windows link experiment script. The latter expects trusted ESP-IDF fixture builds under build/n, the comparison Ninja build in build/sim and a clean build/link-<target> output directory.
