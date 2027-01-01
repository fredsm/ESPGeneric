# Phase 17 GPS and GPS Tools — offline results

2027-01-01, local changes on main after `f33adbe`. **Offline validation.** [Run the simulator](../simulator/README.md#phase-17-walkthrough) to review the working flows. The [original acceptance table](stage-17.md#implementation-sequence) remains the scope reference. Nothing was flashed or tested on a device.

## What changed

Select `gps-offline` for the extended desktop feature set, or enable `gps-tools` to add GPS (tool 11) to an ESPGeneric manager build. The tool depends on the UI managers and storage API. Select an installed volume provider for files and `gnss-nmea` for wired input. Without a provider the GPS screen can show stored information but cannot start that provider. Existing GNSS Status (8) remains available separately. The GPS dashboard opens passively. Tapping Start, beginning a recording or requesting guidance starts acquisition.

The two synthetic combined fixtures use UART1 at 9600 baud with RX 47 on S3 and RX 5 on P4, no TX, no receiver enable line, internal flash storage, a touch panel and no radio. Neither describes the Guition board. The desktop substitutes two disposable volumes, a time source, connection events and a JSON fixture. Default launches use synthetic positions. An explicit snapshot option connects to a separately configured bridge.

## TWatch Ultra reuse

Adapted the local TWatch Ultra Callisto checkout at `38e51cb` under its [MIT notice](../simulator/CALLISTO-LICENSE.txt). The [offline component](../components/eg_geo) includes portable Callisto C++ readers, assistance validators and the PNG decoder. Other screens and algorithms are adapted to C. ESPGeneric retains its byte parser, platform owners and packet renderer. No build-time dependency on the sibling GPS code or map data.

| Callisto source under src | ESPGeneric implementation | Evidence |
| --- | --- | --- |
| gps_service, gps_snapshot, gps_idle, gps_nmea_diagnostics | [GPS state and acquisition](../components/eg_gps/eg_gps.c), [shared parser](../components/eg_gnss/stream.inc), [native adapter](../main/gps_adapter.inc) | [Service vectors](../tests/gps_service_test.c), overlapping clients, signal order, input loss |
| gps_external_protocol, gps_history_policy | [Bounded JSON subset](../components/eg_gps/external.inc), [checkpoint](../components/eg_shell/gps_files.inc) | Expiry, duplicate rejection, hybrid recovery, process restarts and failed writes |
| gps_navigation_screen, car_finder, map_saved_places, waypoint_groups, map_geometry, map_route | [Views](../components/eg_shell/gps_views.inc), [actions](../components/eg_shell/gps_actions.inc), [canvas](../components/eg_shell/gps_canvas.inc) | [GPS walkthrough](../simulator/gps.txt), antimeridian and parking replay |
| track_sampling, track_logger, track_export, map_playback | GPS service, file adapter and playback controls | Segment breaks, stationary reminder, export and import, interrupted tail and SD replacement |

## Acceptance by step

| Step | Implemented and exercised offline | Remaining or unsupported |
| --- | --- | --- |
| 17A | Compared manager and storage artifacts with Phase 16 and identified RX, UI and storage ownership. | No like-for-like board timing baseline. |
| 17B | Basic and extended GPS compositions for both targets. Provider-free selection, status isolation and manager visibility. | Maps and logger have runtime switches. Individual subview launchers remain open. |
| 17C | Cold start with walking, stationary, driving, periodic tunnel, disconnected and checksum scenarios feed synthetic bytes through the shared parser. | External source is simulated. |
| 17D | Shared acquisition, client mask, generation tokens, stale release rejection and balanced shutdown. | Synchronous shell actions use the direct client mask. Physical UART contention is untested. |
| 17E | RMC and GGA coherence, input invalidation, quality checks, parser counters and clocked polling. | No independent receiver-byte loss instrumentation. |
| 17F | GSA, completed GSV sequences merged across talkers, strongest 16 satellites, GST, aging and reduced detail under pressure. | Interleaved partial sequences can be discarded. |
| 17G | Dashboard, Quick Controls, Details, signal bars, sky plot and metric or US distance display. | Receiver preferences are session settings. |
| 17H | Optional UTC and source checkpoint, future screening and age when UTC is available, v1 migration, v2 checksum, failed-write rollback and confirmed clear. | No age estimate without a trusted clock. |
| 17I | Internal, External and Hybrid simulator modes. Authenticated-response flag, JSON and isolated NMEA parsing, stale and duplicate rejection and recovery. | Optional HTTPS bridge with signed snapshots. Native applications bind a nonblocking authenticated provider with `eg_gps_provider`. No endpoint or credentials are built into board profiles. |
| 17J | Simulated MGA prediction, receiver database backup and restore, invalid input, cancellation and missing acknowledgment. RX-only builds stay passive. | Volatile simulated backup. No physical receiver TX driver. |
| 17K | Display sleep releases foreground work. Manual and logging clients can continue. Optional GNSS time observation preserves manual time and recent SNTP. | Host clock tests cover RTC replacement, manual priority, stale samples and SNTP expiry. Native fixtures omit system time. Injected write failure retains pending points for shutdown retry. |
| 17L | North-up Mercator, pan controls, recenter, scale, uncertainty display, zoom 13–19 and track overlay. | No direct drag. |
| 17M–17N | EGM1, PNG folders, PMTiles v3, split archive, MVT line rendering, layer order, credit, zoom, constrained cache, staged installation and collision checks. | Up to nine cached tiles, grid beyond the available coverage. No compressed PMTiles directories or compressed tile payloads. Staging validates the requested tile only. |
| 17O | Six places, manual coordinates, naming, search, four groups, confirmed GPX replacement and rollback on malformed input. | No custom groups. GPX is limited to the emitted subset. |
| 17P–17Q | True bearing, parking restore, point guidance and nearest-segment progress in either direction. Wrapped longitude, 30 m lookahead, off-route above 30 m and arrival within 5 m of the line with at most 5 m remaining. Gaps separate segments. | No road graph or maneuver instructions. Position alone can be ambiguous at self-crossings. |
| 17R–17S | 1/5/15/30 s cadence, pause, gaps, stationary reminder, checked records, space check, recovery of intact prefix and media generation guard. | Extended capacity follows RAM and free space up to 2,048 points. The basic build retains 96 points. A full session pauses without overwriting its first point. |
| 17T | Four trip slots with file sizes, summary, playback, seek, 1/2/4/8×, staged GPX export and reimport. | Existing files block overwrite. |
| 17U | Tool management, Recents, client and queue counts, rejected input, cache and grant diagnostics. Shared storage transfer limits and pressure refusal. | Independent GPS RAM grant with recording priority and evictable map cache. File operations still respect shared transfer limits. |
| 17V | Five packet and four LVGL profiles with 24 captures each. PNG folder matches archive and split MVT differs. | Both comparison modes use the packet canvas. |
| 17W | Concurrent pan, logging, copy, connection events, sleep and pressure. Counted injected and received bytes, input drops, peak pending samples and host timings. | Synthetic traffic and memory. No physical C6, device stack or fragmentation measurements. |
| 17X | Local packaging, regression tests and native build checks below. | Automatic push CI is separate from the local checks recorded here. Hardware qualification remains deferred through Phase 20. |

## File contracts

- For extended tile sources provide `User/map.txt` with 1–23 printable ASCII bytes of attribution and no newline. Use `User/map.pmtiles`, the pair `User/map.pmtiles.001` and `User/map.pmtiles.002`, or `User/tiles/{z}/{x}/{y}.png`. PNG dimensions are capped at 256. Install `User/incoming.pmtiles` only with no active tile layer and no installed archive. Keep a backup of user-supplied files.
- `User/places.gpx` carries names, coordinates, groups and optional UTC. A confirmed import replaces the list. The simulator uses disposable volumes.
- `User/map.egm` contains EGM1, 24 bytes of NUL-terminated credit and 2–24 little-endian signed latitude/longitude pairs in ten-millionths of a degree. The simulator seeds a synthetic line on acquisition. A plain grid is available without a pack.
- `User/track.egt` contains EGT1 followed by native little-endian point records with a per-record checksum. This is a local recovery format. Recover reads intact records and preserves the source. Extended slots use the same formats with the stems trip2, trip3 and trip4.
- `User/track.gpx` uses the emitter's GPX 1.1 track structure, one point per line, UTC and optional elevation. Export stages a file before renaming and refuses an existing destination. Rename prior exports first. The local import subset requires this structure. These are location-bearing files visible in File Manager.

## Validation

[GitHub Actions 53193420107](https://github.com/fredsm/ESPGeneric/actions/runs/53193420107) passed on `f33adbe`. This follow-up passed 39 targeted host tests after fixing keyboard selection to retain both GPS compositions. The local catalog contains 278 cases. Full discovery and remote CI have not been repeated on these edits.

The [endurance replay](../simulator/endurance.txt) checks a second tile, a 130-point trip, failure to save during shutdown, retry and release, then EGT recovery and GPX round trip. The display samples a maximum of 96 track markers plus the cursor. Guidance and export use all points. The runtime GPS grant defaults to 20% of free memory in the larger pool, bounded by 32 KiB, 1 MiB and the largest free block. Up to one quarter funds track expansion. A failed expansion keeps the built-in 96-point buffer. Eviction drops tiles before releasing any trip data.

The [HTTPS bridge](../simulator/gps_bridge.py) is tested with mocked responses, including authentication errors, redirects and timeout. An independent signed snapshot test covers a bad key, successful fix and expiry. See [configuration](../simulator/README.md#optional-external-receiver). No live receiver, network request or physical board participates in these checks.

The 144-step walkthrough and 96-step [extended replay](../simulator/geo.txt) passed nine desktop profiles and five SDL-free Release profiles. They checked four samples, recovery of three after a torn tail, map rejection, pressure refusal, removal and replacement, external fallback and return, no nominal gaps, one injected gap with recovery and balanced shutdown. The service test exercised 10,000 polls. Independent restarts checked private acquisition, saved parking, interrupted writes, confirmed deletion, manual input, rename, group changes, search, legacy migration and checksum failure. Service tests include a disconnected route across the antimeridian with reversed travel and invalid coordinates.

The Windows package passed smoke checks using all nine launcher configurations with SDL dummy video. At each synthetic PSRAM setting the extracted app ran the GPS walkthrough, extended replay, endurance replay and workload four times each at 240×320. The workload verified 8,192 copied bytes, 140 iterations of connection activity, 10 saved samples and zero missed poll deadlines. Across the nine desktop runs all 2,920 generated bytes per workload reached the parser, with no input drops. Maximum observed pan latency was 24.3 ms. The 8 KiB in-memory copy measured 232–6,691 KiB/s during concurrent work. The simulated internal heap fell to 8,192 bytes free with a 256-byte largest block. These figures do not predict board performance. Peak queued samples were four at 0 MiB and two at 8, 16 and 32 MiB. The desktop GPS object occupied 3,984 bytes excluding canvas scratch and shared services. These settings model capacity and do not restrict the host process.

Local artifacts are `build/ESPGeneric-Phase17.zip` and `build/ESPGeneric-Phase17-review.zip`. The latter includes 216 PNGs, GPS, extended and workload logs, timings and the simulator report. The standard navigation benchmark includes host scheduling noise and measures the shell independently of the GPS workload.

### ESP-IDF 5.5.2 measurements in bytes before the final provider registration change

| Synthetic case | Image | Binary | DIRAM |
| --- | ---: | ---: | ---: |
| S3 GPS, RGB, flash | 446327 | 446448 | 73591 |
| P4 GPS, DSI, flash | 504936 | 505328 | 99576 |
| S3 GPS offline | 474399 | 474512 | 74231 |
| P4 GPS offline | 534682 | 535072 | 100208 |

All four local builds passed composition, partition, artifact digest and budget checks. Existing limits were preserved. The extended feature adds 28,064 binary bytes on S3 and 29,744 on P4. The basic P4 binary has 1,040 bytes remaining under its CI limit. This is a regression threshold, separate from partition capacity. The prior GNSS Status measurements were 272,288 binary bytes on S3 and 301,568 on P4.
