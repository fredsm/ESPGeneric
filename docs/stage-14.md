# Phase 14 — Desktop simulator, renderer evaluation and touch navigation

**Offline implementation reviewed 2026-12-31.** See [measurements and remaining checks](stage-14-results.md) and the [simulator guide](../simulator/README.md). Baseline is ESPGeneric `b041055` on main. The first deliverable is an interactive desktop preview of the existing firmware UI. The phase ends with a simulator and a working touch interface built from shared firmware code for S3 and P4.

## Delivery agreement

Treat 14A–14X as one implementation pass with internal checkpoints. Run the checks, resolve ordinary integration issues and choose the renderer using the criteria below without waiting for approval between letters. Provide one consolidated handoff per phase, with at most one bundled return for user decisions or corrections. Raise a genuine blocker early if it cannot wait. Apply this cadence through Phase 20.

Through Phase 20 use desktop simulation, host tests, native builds, artifact inspection and CI. Leave physical boards, ports, C6 firmware, factory backups and the installed Guition USB-primary image untouched. After Phase 20, schedule a separately authorized hardware session. Start with the unresolved [Guition normal-boot USB issue](stage-12.md) and verify power, memory, panel and touch routing before a display test.

## Porting approach

Use the local TWatchUltra Callisto checkout at `38e51cb` as the source reference. Its `simulator/CMakeLists.txt` and `platformio.ini` pin LVGL 9.5.0. Its optional SDL2 desktop and headless tests already exercise a 410 × 502 watch flow. Reuse portable code, behavior and test cases first. Track source revision, adapted files, notices, dependencies and differences. Preserve the MIT notice for copied code and check individual assets and dependencies separately. The build must work without a sibling checkout.

| Callisto source | ESPGeneric destination and adaptation |
|---|---|
| `simulator/`, its interaction tests and hardware controls | Desktop runner, deterministic inputs, synthetic devices and headless replay. Derive geometry from the selected profile. Keep debug controls outside the device viewport. |
| `src/edge_navigation.cpp`, `edge_gesture.h`, `screen_owner.cpp` | Existing UI Manager and input router own routes, focus, history, gesture priority and cancellation. No additional navigation manager. |
| `src/layout_config.h`, `shortcut_registry.cpp`, `tools_screen.cpp` | Stable tool IDs, ordered screens, favorites and grid settings. Phase 15 adds the full editor. |
| `src/quick_controls_screen.cpp`, `power_manager.cpp`, `recent_tools_usage.h` | Reuse control behavior and session history through current service, power and tool APIs. Remove watch-specific GPIO, radio and display assumptions. |

Keep ESPGeneric in charge of hardware, service lifetimes and [runtime resource grants](stage-13.md). No Arduino globals, fixed watch resolution, desktop dependencies in firmware or hidden second tool catalog. Preserve existing headless and serial-only behavior. Simulation must never mark an unverified physical binding as verified.

## 14A–14F — A usable simulator first

| Step | Work | Completion check |
|---|---|---|
| 14A | Inventory Callisto simulator adapters and establish the current UI baseline. | Record source mapping, licenses and the current Home → Uptime → Run and Wait → Input flows at 480 × 800. |
| 14B | Bring up a Windows desktop runner using SDL2 and the existing packet renderer. | One documented launch command opens a clickable window and runs the actual UI, tool and keyboard code without ESP-IDF or a board. |
| 14C | Add a deterministic clock, input injection and an off-screen display sink. | Mouse drag and touch use the same normalized events. Replay a saved sequence headlessly and capture frames and route transitions. |
| 14D | Add selectable device and capacity profiles. | Exercise RGB565 at 240 × 320, 410 × 502, 480 × 800 and 800 × 480, plus a 128 × 64 mono compatibility case. Label synthetic combinations. Map scaled pointer coordinates back to logical pixels. |
| 14E | Add a separate simulation control window and fault injection. | Change battery, charging, brightness, sleep, radios, GNSS fix, removable media and heap pressure without real I/O. Show unavailable controls honestly. Use a disposable filesystem and fake data. |
| 14F | Package the preview, scripted walkthrough and regression fixtures. | From a clean checkout, launch interactively and run headless tests. Save screenshots, event traces and a short usage guide. No dedicated review stop. |

## 14G–14L — Renderer decision

| Step | Work | Completion check |
|---|---|---|
| 14G | Define the smallest shared view and input interface needed by both renderers. | One application state, action dispatcher, timer source and display owner. UI events cannot launch a tool twice. |
| 14H | Measure the current renderer on the simulator and in matched S3/P4 builds. | Capture baseline sizes, buffers, redraw work, text quality and interaction results for the comparison scenes. |
| 14I | Adapt Callisto's LVGL 9.5.0 integration as an isolated optional candidate. | Run the same scenes through the existing display and input providers. Charge LVGL allocations and draw buffers to the correct pools. Avoid a second scanout framebuffer. |
| 14J | Compare desktop and native resource costs. | Publish per-target deltas, raw measurements, reproduction commands and any missing evidence. Verify minimal and headless builds exclude both optional GUI stacks. |
| 14K | Compare usability, porting effort and resilience. | Replay identical gestures, long labels, scrolling, keyboard entry, interrupted draws, pressure and teardown. Review side-by-side captures and document reusable Callisto components. |
| 14L | Select and document the production renderer for each supported display class. | Apply the decision rule below, record rejected options and integrate the choice. Keep a second backend only for a demonstrated coverage gap. |

### Comparison protocol

- Run the same Home, Quick Controls, scrolling Tools list, Recent Tools, tool detail, numeric keyboard and full keyboard scenes. Use a small representative slice of Callisto UI for the evaluation. Complete production screens after selection. Keep geometry, data, color format, input traces, compiler settings and enabled services equivalent.
- Compare minimal, current-renderer and LVGL builds on both targets. Include a constrained S3 profile without PSRAM where the selected display permits it, S3 with 8 MiB and the provisional P4 32 MiB profile. Use synthetic display bindings when necessary. Keep physical board profiles unchanged.
- Report native binary, image, linked DIRAM, compiler stack estimates, buffer counts and bytes. Separately measure simulated peak and retained allocations, largest allocation, bytes flushed, dirty regions, CPU time and median/p95 input-to-frame time. Record host, build flags, sample count and warm-up. Separate desktop window memory from emulated firmware usage. Physical FPS, heap, power and touch latency remain unmeasured.
- A candidate must pass required interactions, stay inside existing image limits and configured grants, respect reserved memory, recover from allocation refusal and return resources on teardown. Test small displays for readable fallback and preserve existing mono support. Reject silent feature loss and unbounded growth.
- Prefer one backend that passes across intended profiles. Favor LVGL for richer touch screens if it passes the constraints and demonstrates better usability or substantially reduces Callisto porting work. Retain the existing renderer on constrained profiles where it provides necessary coverage. If the comparison is inconclusive, keep the current default and identify the missing evidence. Never switch backends dynamically during a session.

## 14M–14R — Navigation, Home and Quick Controls

| Step | Work | Completion check |
|---|---|---|
| 14M | Integrate the touch interface into firmware startup and service scheduling. | Resolve the current `main/app_main.c` serial-owner exclusion. Provide explicit UI-first test compositions and test any supported console coexistence. Preserve serial recovery and safe boot. |
| 14N | Build Home with time, status indicators, shortcuts and configurable horizontal screens. | Home is distinct from Tools. Show only available data, restore a valid default when a screen disappears and support portrait and landscape. |
| 14O | Implement swipe navigation and Back in the existing router. | Apply the gesture table below. Verify modal priority, edge conflicts, release suppression and cancellation during route changes. |
| 14P | Implement Quick Controls as a dismissible overlay. | Controls reflect actual service state, permissions and pending or failed changes. Closing restores the previous route and focus. |
| 14Q | Integrate optional button actions, wake, screen-off and lock behavior. | No physical button is required to browse screens. A wake consumes its contact. A long or double press never also opens Recents. |
| 14R | Establish shared visual components and layout rules. | Reuse typography, icons, spacing, focus, touch targets, status, disabled states, feedback and dialogs. Verify no clipped labels or overlapping controls across the matrix. |

### Default input behavior

| Context | Action | Result |
|---|---|---|
| Home or a configured screen | Swipe left / right | Next / previous enabled screen in the configured order. No button-based screen cycling. |
| Home or a configured screen | Swipe down / up | Quick Controls / Tools respectively. Replace the old global swipe-up-to-Home behavior for this interface. |
| Inside a tool | Swipe from the top edge / bottom edge | Quick Controls / Tools when allowed. Interior gestures stay with the tool for maps, lists and editors. |
| Quick Controls / Tools | Swipe up / down to dismiss | Restore the underlying screen. A scrolled list must reach its boundary first. |
| Nested screen | Left-edge swipe or visible Back | Return one level. A visible Home action provides a touch-only escape. Respect unsaved work. |
| Screen asleep | Short press on a supported wake input | Wake to the appropriate lock or active screen without passing the release through. |
| Screen awake | Short press / long press on the action button | Recent Tools / Home. Suppress shortcuts when locked. |
| Screen awake | Dedicated display key, or double press on a shared action key | Turn the screen off. With a shared key, defer the single-press action until the double-press window closes. |

The board describes available inputs. Firmware selects mappings and timing. Never assume BOOT, RESET or a battery power key can be repurposed. Preserve optional accessibility inputs and legacy non-touch configurations. A modal keyboard, lock or confirmation owns its interaction until dismissed. One contact produces at most one navigation action.

Quick Controls initially covers supported brightness, volume, display timeout, rotation, lock, power status, battery, connectivity, GPS and Panel status. Include radio controls such as Bluetooth, NFC or LoRa only where an authorized service exists. Use the existing dynamic power manager. Show no fictitious success on unsupported hardware.

## 14S–14X — Tools, recovery and integration

| Step | Work | Completion check |
|---|---|---|
| 14S | Port the Tools launcher and favorites using the selected catalog. | Support categories, grid/list layouts, paging, pinning and tool options. Hide unavailable entries or explain why they are disabled. Retain the existing three reference tools as working examples. |
| 14T | Port Recent Tools and frequent-use history. | Start from Callisto's six recent and six frequent slots. Bound history by configuration, avoid duplicates and distinguish running, resumable and stopped tools. Clear history and suppress sensitive previews. |
| 14U | Integrate tool detail, results, cancellation and keyboard flows. | Launch Uptime, Free Heap and Wait. Test numeric, text and masked entry. Restore focus after completion or cancellation and preserve active background ownership. |
| 14V | Exercise pressure, recovery, sleep and repeated navigation. | Replay at least 10,000 mixed actions per representative target. Check missed or duplicate actions, latency, starvation, cleanup, cache recovery and private data exposure. |
| 14W | Integrate regression checks and native build coverage. | Run the host suite, headless replay, screenshot comparisons, profile generation and matched S3/P4 builds. Check linked symbols, firmware size, OTA identity and headless isolation. Record CI results separately from local results. |
| 14X | Deliver the phase review and simulator package. | Provide launch instructions, screenshots, gesture walkthrough, renderer decision, resource measurements, test results and known gaps. Document the interfaces Phase 15 will use. |

## Roadmap through Phase 20

| Phase | Deliverable |
|---|---|
| 14 | Desktop simulator, renderer selection, touch navigation, Home, Quick Controls, Tools and Recent Tools. |
| 15 | Layout Manager with screen order, shortcuts, gesture and control customization, Settings, Tools Manager and Add-on Manager. Separate compiled bundles from installable packages. |
| 16 | Diagnostics including Memory Details, task and resource monitoring, crash history and File Manager for internal storage and SD. |
| 17 | Shared GPS service and GPS Tools including status, satellite data, history, assistance, external receivers, maps, map packages, waypoints, track logging and Car Finder. |
| [18](stage-18.md) | Vault, device lock and IDWallet with per-tool access, protected cards, barcodes, import and sensitive-screen handling. |
| [19](stage-19.md) | Improved HTTPS Panel with responsive dashboard, scoped control, opt-in screen sharing, layout editing, file management, diagnostics and authorized updates. Keep sensitive views private. |
| [20](stage-20.md) | Cross-board integration, stress and recovery, performance budgets, full native CI, release review and a separate physical qualification checklist. |

Phase 14 establishes integration points for later tools. Simulated states and previews do not count as completed services. Hardware qualification begins only after Phase 20 and explicit authorization.
