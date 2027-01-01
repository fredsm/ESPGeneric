# Phase 17 GPS and GPS Tools — offline results

2027-01-01, preview pushed to main at `949b7c0`, with a follow-up covering waypoints, checkpoint migration and track guidance. **Partial acceptance.** [Run the simulator](../simulator/README.md#phase-17-walkthrough) to review the working flows. The [original acceptance table](stage-17.md#implementation-sequence) remains the scope reference. Nothing was flashed or tested on a device.

## What changed

Enable `gps-tools` to add GPS (tool 11) to an ESPGeneric manager build. The tool depends on the UI managers and storage API. Select an installed volume provider for files and `gnss-nmea` for wired input. Without a provider the GPS screen can show stored information but cannot start that provider. Existing GNSS Status (8) remains available separately. The GPS dashboard opens passively. Tapping Start, beginning a recording or requesting guidance starts acquisition.

The two synthetic combined fixtures use UART1 at 9600 baud with RX 47 on S3 and RX 5 on P4, no TX, no receiver enable line, internal flash storage, a touch panel and no radio. Neither describes the Guition board. The desktop substitutes two disposable volumes, a time source, connection events and a JSON fixture. The simulation does not request live location.

## TWatch Ultra reuse

Adapted the local TWatch Ultra Callisto checkout at `38e51cb` under its [MIT notice](../simulator/CALLISTO-LICENSE.txt). These are C adaptations of selected algorithms and screen flows. ESPGeneric retains its byte parser, platform owners and packet renderer. No build-time dependency on the sibling GPS code or map data.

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
| 17B | Optional composition, two combined cases, provider-free selection, status-only isolation and managed tool visibility. | Maps and logger are bundled inside GPS. Independent bundle switches and subview shortcuts remain open. |
| 17C | Cold start with walking, stationary, driving, periodic tunnel, disconnected and checksum scenarios feed synthetic bytes through the shared parser. | External source is simulated. |
| 17D | First and last client control acquisition. Manual, mapping, navigation, parking and recording share a bitmask. Status can observe the active snapshot. | No per-request generation tokens. Native UART conflict testing remains open. |
| 17E | RMC and GGA coherence, input invalidation, quality checks, parser counters and clocked polling. | No independent receiver-byte loss instrumentation. |
| 17F | GSA used count, GSV sequence with strongest 16, HDOP and horizontal GST estimate. | One talker sequence at a time. Multi-constellation merging and complete uncertainty aging remain open. |
| 17G | Dashboard, Quick Controls, Details, satellite list and sky plot. Recording redirects Quick Controls to GPS for confirmed stop. | Metric units, numeric signal levels, limited Quick Controls detail. |
| 17H | Opt-in last position with UTC and source, five-minute checkpoints, v1 read compatibility, v2 checksum, failed-write rollback and confirmed clear. | Future-date screening and age against trusted UTC remain open. |
| 17I | Internal, external and hybrid simulator paths. Reject malformed, stale and duplicate fixture updates. | No authenticated network client, external NMEA transport or real provider. |
| 17J | Assistance shows passive RX-only status. | Receiver-specific aiding, prediction data, database transfers and simulated acknowledgments are deferred. |
| 17K | Sleep suspends foreground leases. Manual acquisition and explicit recording can continue. | Full time-source arbitration and power-policy transition coverage remain open. |
| 17L | North-up Mercator overlay, zoom 13–19, directional pan, recenter, live and stored markers and sampled track points. | No scale bar, direct drag or uncertainty circle. |
| 17M–17N | Load, validate, credit and deactivate one local EGM1 polyline. A failed load keeps the previous geometry. | Folder tiles, PMTiles, raster decoding, vector tiles, split archives, cache grants, catalog, staging, layers and rollback are open. |
| 17O | Six named slots, manual lat/lon, four fixed groups, case-sensitive search and duplicate-name checks within a group. | Custom group management and waypoint GPX exchange remain open. |
| 17P–17Q | True bearing, parking restore, point guidance and nearest-segment progress in either direction. Wrapped longitude, 30 m lookahead, off-route above 30 m and arrival within 5 m of the line with at most 5 m remaining. Gaps separate segments. | No road graph or maneuver instructions. Position alone can be ambiguous at self-crossings. |
| 17R–17S | 1/5/15/30 s cadence, pause, gaps, stationary reminder, checked records, recovery of complete prefix, media generation guard. | Fixed 96-point limit, no rolling archive, quota reservation or long-running journal. |
| 17T | One trip summary, play, pause, seek, 1/2/4/8×, staged GPX export and constrained reimport. | No trip catalog or general-purpose GPX reader. |
| 17U | Shell, tool policy, Recents, storage, diagnostics and pressure checks. GPS file reads and writes now respect the current transfer grant. | Fixed arrays remain. Per-tool adaptive grants, attribution and complete pressure metrics are open. |
| 17V | Five packet and four LVGL comparison profiles, 18 GPS captures each. | The packet renderer draws both canvases. The comparison checks matching map and sky image hashes at each color size. |
| 17W | Concurrent map, copy, logging, connection events, sleep and memory pressure. | No C6 transport, native latency, heap fragmentation, stack high-water or sustained throughput measurements. |
| 17X | Local packaging, regression tests and native build checks below. | Automatic push CI is separate from the local checks recorded here. Hardware qualification remains deferred through Phase 20. |

## File contracts

- `User/map.egm` contains EGM1, 24 bytes of NUL-terminated credit and 2–24 little-endian signed latitude/longitude pairs in ten-millionths of a degree. The simulator seeds a synthetic line on acquisition. A plain grid is available without a pack.
- `User/track.egt` contains EGT1 followed by native little-endian point records with a per-record checksum. This is a local recovery format. Recover reads intact records and preserves the source. Move the previous file before starting another trip.
- `User/track.gpx` uses the emitter's GPX 1.1 track structure, one point per line, UTC and optional elevation. Export stages a file before renaming and refuses an existing destination. Rename prior exports first. The local import subset requires this structure. These are location-bearing files visible in File Manager.

## Validation

The initial host run encountered catalog errors before the two new cases existed. Adding those rows exposed a keyboard selection count change. Both new rows are now explicitly required. A clean targeted run covered the affected cases, with **265 distinct passing tests** across discovery and reruns. The catalog loads 276 native cases. Existing limits are unchanged.

The 144-step walkthrough passed nine desktop profiles and five SDL-free Release profiles. It checked four samples, recovery of three after a torn tail, map rejection, pressure refusal, removal and replacement, external fallback and return, no nominal gaps, one injected gap with recovery and balanced shutdown. The service test exercised 10,000 polls. Independent restarts checked private acquisition, saved parking, interrupted writes, confirmed deletion, manual input, rename, group changes, search, legacy migration and checksum failure. Service tests include a disconnected route across the antimeridian with reversed travel and invalid coordinates.

The Windows package passed smoke checks using all nine launcher configurations with SDL dummy video. At each synthetic PSRAM setting the extracted app ran the GPS walkthrough and workload four times at 240×320. The workload verified 8,192 copied bytes, 140 iterations of connection activity, 10 saved samples and zero missed poll deadlines. Peak queued samples were four at 0 MiB and two at 8, 16 and 32 MiB. The desktop GPS object occupied 3,640 bytes excluding canvas scratch and shared services. These settings model capacity and do not restrict the host process.

Local artifacts are `build/ESPGeneric-Phase17.zip` and `build/ESPGeneric-Phase17-review.zip`. The latter includes 162 PNGs, GPS and workload logs, timings and the simulator report. The standard navigation benchmark includes host scheduling noise and measures the shell independently of the GPS workload.

### ESP-IDF 5.5.2 measurements in bytes

| Synthetic case | Image | Binary | DIRAM |
| --- | ---: | ---: | ---: |
| S3 GPS, RGB, flash | 444687 | 444800 | 73271 |
| P4 GPS, DSI, flash | 503062 | 503456 | 99256 |
| S3 peripheral tools including GNSS Status | 272159 | 272288 | 59475 |
| P4 peripheral tools including GNSS Status | 301220 | 301568 | 81002 |

All four native fixtures passed composition, partition, artifact hash and budget checks. GNSS Status has 496 DIRAM bytes remaining under its effective S3 limit and 504 on P4.

Compared with the [Phase 16 storage fixtures](stage-16-results.md), combined binaries grew by 45,968 bytes on S3 and 57,680 on P4. This also includes the GNSS provider and peripheral tooling. Before release, prioritize the missing offline providers, resource limits, checkpoint age checks and time/power integration above.
