# ESPGeneric desktop preview

## Phase 20 desktop review

Extract to a writable folder. Open **Compare devices.cmd** for two independent synthetic displays. The left window uses 240x320 without PSRAM. The right uses 480x800 with 32 MiB simulated PSRAM. Both use the packet renderer. Keep each device with its own control window. Changes survive in separate preview-left and preview-right folders. Close the pair before launching another comparison. Use synthetic data only.

1. Swipe down for Quick Controls and up from Home for Tools. Swipe sideways between screens. Tap Space for Recents, hold Space for Home and press F4 for display power.
2. Change the layout on the right only. Save, close both devices and reopen Compare devices. Check that the left retained its own settings.
3. On each device open Diagnostics, then Memory Details. Review the available memory and pressure display. Try GPS recording and File Manager using the virtual volumes described below. Removal replaces the simulated SD contents.
4. Use **Open Panel.cmd** for a separate loopback session. The browser connects to its own simulator instance. It cannot control the pair.

For repeatable regression from the source tree use \`python simulator/qualify.py build/sim/esp_preview.exe build/phase20 --headless build/19-headless/esp_preview.exe --chrome "path-to-chrome"\` with Playwright and cryptography available. Choose a new report directory for every run. Only the review gallery is intended for sharing. Keep raw test directories private.

## Phase 19 Panel tour

Extract the Windows archive. The nine normal launchers work independently. For the HTTPS companion use Python 3.10+ with the cryptography package available in that interpreter. Run `python -m pip install cryptography` once if needed. Open **Open Panel.cmd** or run `python panel.py` from the extraction. From this repository use `python simulator/panel.py build/sim/esp_preview.exe`. Use only synthetic data.

* The companion opens a temporary device and a browser on the same PC. Compare the loopback address and temporary certificate fingerprint with the terminal before accepting the local certificate. Do not install the certificate. The QR code is for the same computer. A separate phone cannot reach loopback.
* Focus the simulator. F12 cycles the session and idle minutes before pairing. F3 offers viewer access, F5 offers management. Enter the eight characters in the simulator sidebar within 60 seconds. F10 stops the session. F11 resumes after idle or extends an active session.
* In Display, request sharing and press F9 locally. Request control separately and approve again. Sharing lasts two minutes and control lasts one minute. The Wi-Fi row switches simulated LAN and AP connectivity and ends an existing session. F4 toggles the display. Swipe from the browser and touch the simulator to reclaim control. Open a private tool locally and check that the canvas clears.
* In Workspace try reordering screens, applying and undoing. In Files open Internal / Tracks, select Ridge.gpx and copy it to SD/Copy.gpx. Cancel from the queue and retry. Only the disposable Panel workspace is accessible. Backups cover layout and quick controls for the current process.
* For the mock update, approve the signed fixture with F9 and press Y to keep the simulated trial or N to roll back. No firmware is written.
* Close the simulator to end the server. Restart with `python panel.py --size 800x480 --psram 32` for P4, `--size 128x64 --psram 0` for small S3 or `--headless` to restrict commands. Add `--lvgl` on color profiles for comparison. No device, internet connection or TWatch checkout is required to run the extracted preview.

The browser's rich controls exercise local simulations. Native Panel Studio uses provisioned HTTPS. On touch builds, arm Panel in Quick Controls, compare the browser code and approve locally. Viewing, control and files have separate grants. Tap Panel stop to disconnect. Never use a production token in the simulator.


Extract the Windows x64 archive and double-click **Packet 480x800.cmd** or **esp_preview.exe**. Open **LVGL 480x800.cmd** for comparison when included. Each window pair runs its own synthetic session. Close either window to exit. No board, port, account or ESP-IDF installation is needed.

## Vault and IDWallet preview

Use **synthetic data only**. Run one interactive instance per extracted directory. The Windows preview saves encrypted objects and retry counters in eg-private-0.bin through eg-private-5.bin in its working directory. A second instance shares those files. Use a fresh extraction for a clean trial. The simulated filesystems and SD card are temporary.

1. Swipe up, then select **Vault**. Create a 12-64 character test passphrase and enter it a second time. Use Add record, Name, Secret and Save. Tap the name to reveal for ten seconds. Tap the revealed value to page through long fields.
2. To exercise the simulated Maps consumer, set the type to API, enter a dummy secret, set the exact origin to `maps` and cycle Permit to Maps. Save, open and select Test mock access. Change the origin to see denial. Other fixtures use Wi-Fi with `demo`, API with `addons`, or Credential with `panel`. Permitted lock clears the administrative key and retains approved entries in RAM. Full lock clears them. No network calls occur.
3. Open **IDWallet** and enter the same new 6-12 digit device PIN twice. Add a name and a barcode value, cycle the symbol and save. Select Sensitive to require the PIN again when opening the card. Tap a barcode to exit. Dense formats may need a larger simulated screen.
4. Swipe down and select Lock device. Enter the PIN to return Home. Touch lock is independent. Change a PIN from Settings > Security using the old PIN and the new PIN twice. Screen off also locks a configured device. Restart to test persistence. During Checking, key derivation runs in the background. Leaving the private view or locking cancels approval. There is no forgotten PIN or passphrase reset.
5. For a disposable automated tour run `esp_preview.exe --size 240x320 --replay private.txt` from the extracted directory. This prints timings and writes two setup images. Replays use in-memory test storage unless explicitly given --state. Never point a replay at personal data.

For synthetic Catima ZIPs run `python prepare_catima_import.py sample.zip catima.csv` (Pillow for image previews), then `esp_preview.exe --catima catima.csv`. Open IDWallet and choose Import Catima. Use small batches. Review counts before accepting. Cancellation keeps previously completed rows. The staging CSV and exported vault-out.bin are plaintext. Remove them after testing. Internal encrypted backup uses the same PIN or passphrase as at backup time. Restore is offered only on empty storage. An SD backup in this preview disappears with its virtual media.

## Navigation

- Drag down on Home for Quick Controls. Swipe up to dismiss. Use the page arrow for touch lock and screen off. Hold the unlock tile to release the touch lock.
- Drag up on Home for Tools. Tap Uptime or Free Heap and then Run. For Wait choose Input, enter 1500 and tap ENT. Run it again to try Cancel. A long hold on a tool opens options for pinning.
- Swipe horizontally from Home to see Favorites and System. Inside a detail view start near the middle of the top or bottom edge for controls or tools. Swipe inward from the left edge for Back. Tap the heading on nested screens for Home.
- Tap Space for Recent Tools after 300 ms, hold for Home, double-tap to blank the screen. Wake with one touch or press. Escape returns Home outside a modal. F4 toggles the display. F2 saves preview.ppm outside masked entry.
- Use the second window for simulated battery, charging, brightness, display, radio states, GPS scene, disposable SD presence, memory pressure, a failed display write, and two keyboard demos. The action key also accepts a mouse hold. These controls never call device drivers. Rotation and timeout are sample settings only. Choose portrait or landscape at launch.
- The 128x64 profile tests mono fallback and paging. PSRAM sizes inform synthetic memory readings. They do not impose OS memory limits. The synthetic clock starts at 08:42. No saved preferences or actual personal data are needed.

## Phase 15 walkthrough

Open the Tools drawer and tap **Manage** in the header. Quick Controls also has a **Settings** shortcut. Swipe up or left for the next page, use the page button, or swipe down or right to go back one page. The heading is a Home shortcut. Repeat an action when prompted to confirm. Cancel discards a draft. Save persists one scope. Apply for session is on the last page of an editor. Each launch reads preferences from the current working folder. Use separate writable folders for independent instances.

1. **Layout Manager** cycles the Home screen stack, start screen, grid, list mode and gesture directions. Cycle the first Quick Control or select a tool with the arrow to pin, hide or move it to the front. Save, then reopen Tools. Hidden tools remain available to authorized callers. The Manage button is protected.
2. **Saved layouts** has three slots. Copy the current layout, rename it with the keyboard and save. Load a saved copy into the editor to review before applying. To duplicate a saved layout, apply it, then copy the current layout to another slot. On very small displays use the default slot names when the keyboard cannot fit.
3. **Settings** lets you preview brightness, choose standby, set power saving and change supported input options. Tap a row to cycle values. Test standby by choosing five seconds and saving. Wake with one press. Device details show synthetic heap values, compiled inventory and preference status.
4. **Tools Manager** cycles filters and tools. Choice shows your draft. Live shows effective availability. Open tool uses the current policy. Try disabling Uptime, then disabling and re-enabling Diagnostics in **Add-on Manager**. The separate Uptime choice survives.
5. **Add-on Manager** switches between built-in groups. The Packages view offers a signed offline display card. Inspect, review, then tap Install twice. Inspect again for v2. Try Update, Roll back and Remove. Supply a different local test card with `--card <path>`. Only cards signed by the fixture signer are accepted. The private key is not shipped.

**Storage and fault injection.** Interactive Windows sessions create eg-preview-0.bin through eg-preview-7.bin as needed alongside the executable when run via the shortcuts. Keep the folder writable. F6 toggles a simulated interrupted write, F7 corrupts the next sample signature while enabled and F8 toggles a small write quota. Press the key again to clear a fault. Use the SD present switch for SD exchanges. Layouts now use the simulated User folder. The desktop still reads eg-preview-8.bin as a fallback for SD slot 1. Import only stages the layout. Apply or Save explicitly.

For a Callisto layout, run `python import_layout.py layout.txt` to review skipped entries first. Add `--output eg-preview-8.bin` to create an exchange file in an empty slot. The converter accepts the three reference tool names, supported Home targets, vertical swipe pair, grid, Quick Control ordering, favorites and hidden tools. Watch-only destinations have no generic counterpart yet. Imported files cannot change execution permissions.

For deterministic testing, run `esp_preview.exe --replay managers.txt` from an extracted folder. Scripted sessions use disposable RAM unless `--state` is specified. Run untrusted layouts only through the data importer. Replay scripts are developer input.

## Build from the repository root

Use CMake 3.20+, Ninja, GCC, Python 3, OpenSSL with Ed25519 support and the SDL2 development package. On Windows the examples use MSYS2 UCRT64 and an unpacked SDL2 2.32.10 MinGW package and the matching UCRT64 OpenSSL package. The packet build is independent of Callisto and LVGL.

```powershell
$env:Path = "C:\msys64\ucrt64\bin;$env:Path"
cmake -S simulator -B build/desktop14 -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$(Resolve-Path build/SDL2-2.32.10/x86_64-w64-mingw32)"
cmake --build build/desktop14
.\build\desktop14\esp_preview.exe --size 410x502 --psram 8
```

For both backends configure a separate build directory with the extra option `-DLVGL_SOURCE=<absolute path to LVGL 9.5.0>`. Run that binary with `--lvgl` for the comparison. The optional path is local and no dependency is fetched. To package that build run `python simulator/package.py build/sim build/SDL2-2.32.10 build/ESPGeneric-Phase15.zip --lvgl <LVGL-directory> --crypto-license <OpenSSL-license-file>`.

## Automated replay

```sh
cmake -S simulator -B build/preview -DDESKTOP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/preview
python simulator/check.py build/preview/esp_preview build/preview/report
```

Append .exe on Windows. With a desktop comparison binary add `--desktop --compare` to check.py. This runs SDL through its dummy driver. For one replay run `esp_preview.exe --replay walkthrough.txt` in a writable folder. Capture names are overwritten. Use only trusted scripts. Trace fields are step, operation, route, transferred bytes and elapsed microseconds. Only the benchmark omits screenshot writes from timings. See docs/stage-14-results.md in the repository for measurements, scope and limitations.

## Phase 16 walkthrough

1. Swipe up and choose Diagnostics. Use the footer page control or swipe to see more rows. Open Memory Details, set a baseline, inject memory pressure, then sample again. Check free memory, the largest block and the change since the baseline. Clear pressure before continuing.
2. In Tasks & Resources, compare the transfer budget and the buffer cap. Events shows recent bus activity. Crash History starts with two synthetic records. The diagnostic report preview lists every field written to diagnostics.txt.
3. Enable SD in the simulator controls. Open File Manager from Tools. Choose Internal storage, then hello.txt for a text or hex preview. Back returns to the entry actions. Choose Copy to, SD card, then Copy here twice to confirm. Check the result and reopen the copy.
4. Try sample.bin for a longer transfer. Pressure pauses copying. Return Home and use File transfer to reattach. Cancel or disconnect simulated SD to check that the source survives. Reconnecting gives a fresh card. Neither disk maps to host folders. The desktop disks are discarded on exit.
5. Create a folder, open it and create a file. On 128x64, cycle the current letter and add it. Page forward to erase or save. On larger profiles use the existing touch keyboard. Deletion requires confirmation and only empty directories can be deleted.
6. In Layout Manager choose Internal or SD and a file slot before exporting. To export a saved profile, load it as a draft first. Import reads a draft for review. Existing files are never replaced. Rename or delete the old export explicitly to reuse a slot.

Use the bundled inspector.txt replay in a writable directory for deterministic captures and fault checks. It runs entirely against synthetic data. Input and rendering tests use the same dispatcher as interactive sessions.

## Phase 17 walkthrough

1. Launch **Packet 480x800.cmd**, swipe up and open **GPS**. Tap **Start** and allow about three simulated seconds for the cold start. Scroll the dashboard for coordinates and UTC. Tap **Satellite details** then **Satellite sky**. The top of the sky plot is north. Tap the canvas for the next page.
2. In the control window cycle **GPS scene** through cold start with walking, stationary, driving, tunnel, disconnected and bad checksum. Watch fix quality and the diagnostics counters. With acquisition stopped, **Receiver settings** cycles Internal, External and Hybrid. All three use synthetic positions. Hybrid can switch to a local JSON fixture when the internal stream disappears.
3. With an internal fix, open **Map Packages** and load the internal vector pack. Tap the map to reach zoom, recenter and pan buttons. The sample grid illustrates projection only. Use **Waypoints** to save a fix and tap its name to edit. Use **Enter lat,lon** to enter a signed decimal pair with a comma, for example `37.75,-122.41`. Switch between digits and symbols for punctuation. Manual positions have no fix timestamp. Tap **Group** to cycle General, Home, Work and Travel. **Next in group** visits another saved slot. **Search by name** matches a case-sensitive substring. Save parking in **Car Finder**, switch to driving and use **Find car** to see straight-line distance and bearing.
4. Open **Track Logger**, choose a volume and cadence, then record. Use **SD present** before choosing SD. Blank the display and wake it, pause, resume and stop. Play the recording, step to a point, or guide to it. Tap **Mode** to select Forward or Reverse and **Follow track** to see progress along the nearest continuous segment. Guidance looks 30 metres ahead and warns when you are more than 30 metres off the line. A break in the recording ends the segment. Confirm export to create `User/track.gpx`. Clear the in-memory session to recover `User/track.egt` or reimport the exported track. When the session is empty, tap **Trip slot** to cycle through four slots. Use an empty slot or move existing files in File Manager before recording or exporting again. The logger shows the current capacity. The extended build can grow from the 96-point fallback to 2,048 points with sufficient memory and space.
5. **History** starts off. Turning it on stores a last-known fix. Interactive sessions keep saved places, parking and optional history in `eg-preview-9.bin` alongside the executable. Files on virtual internal and SD volumes last for the session. Removing SD replaces its contents. A paused recording with unsaved samples can still be exported to internal storage after stopping.

6. Start a fresh session, choose the stationary GPS scene and tap **Start**. At the initial zoom, use **Map Packages** to compare **Open PMTiles**, **Open PNG folder** and **Open split archive**. The first two show the same synthetic tile. The split archive shows vector lines. The cache starts with the center tile and loads up to eight adjacent tiles as the GPS memory grant allows. Panning outside the sample or changing zoom can reveal the grid. Close the tile layer before removing a package. A staged archive needs a free destination.
7. In **Waypoints**, export `places.gpx`. **Replace from GPX** replaces the saved list after confirmation. Use **Assistance** with the internal simulator to try prediction, backup and restore. The backup lives only in memory. Native receive-only profiles cannot send these commands.

Run `esp_preview.exe --size 240x320 --psram 8 --replay gps.txt` from a writable extracted folder for the automated walkthrough. It creates local PPM captures and uses disposable preferences. The script also exercises malformed input, delayed polling, interrupted storage and recovery. Use `--replay geo.txt` for tile comparisons, staging, waypoint exchange, assistance failures and a second trip. Use `--replay gps-workload.txt` to combine recording, panning, display sleep, memory pressure, an 8 KiB file copy and connection events. No live service or physical receiver participates.

## Optional external receiver

Ordinary launches and all CI runs use offline fixtures. For an explicitly configured HTTPS receiver, the Windows preview accepts an authenticated local snapshot. The optional bridge requires Python 3.10 or newer. Use a private writable directory outside the repository and a receiver you trust.

1. Give the bridge process `EG_GPS_URL` (HTTPS URL without credentials, query or fragment), `EG_GPS_TOKEN` (bearer credential) and `EG_GPS_KEY` (a random 32-byte key encoded as 64 hexadecimal characters). Give only the shared key to the preview process. Keep these values out of scripts and logs.
2. Start `python gps_bridge.py receiver.bin` and `esp_preview.exe --gps-snapshot receiver.bin` in that directory. Each update must be a Callisto v1 JSON fix or complete matching RMC/GGA sentences, at most 384 bytes. The bridge uses system CA verification, a two-second socket timeout, no redirects and atomic file replacement.
3. Open GPS and press Start. The preview uses host UTC and starts in External mode. Hybrid mode combines the external feed with the synthetic internal receiver. The snapshot is authenticated but contains readable location data. Stop the bridge and remove the file after use. History and saved places can persist separately.

Run `--replay endurance.txt` for a two-tile viewport, a 130-point recording, a failed shutdown write, successful retry, recovery and GPX round trip. No receiver or network access is required.
