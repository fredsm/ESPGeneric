# ESPGeneric desktop preview

Extract the Windows x64 archive and double-click **Packet 480x800.cmd** or **esp_preview.exe**. Open **LVGL 480x800.cmd** for comparison when included. Each window pair runs its own synthetic session. Close either window to exit. No board, port, account or ESP-IDF installation is needed.

- Drag down on Home for Quick Controls. Swipe up to dismiss. Use the page arrow for touch lock and screen off. Hold the unlock tile to release the touch lock.
- Drag up on Home for Tools. Tap Uptime or Free Heap and then Run. For Wait choose Input, enter 1500 and tap ENT. Run it again to try Cancel. A long hold on a tool opens options for pinning.
- Swipe horizontally from Home to see Favorites and System. Inside a detail view start near the middle of the top or bottom edge for controls or tools. Swipe inward from the left edge for Back. Tap the heading on nested screens for Home.
- Tap Space for Recent Tools after 300 ms, hold for Home, double-tap to blank the screen. Wake with one touch or press. Escape returns Home outside a modal. F4 toggles the display. F2 saves preview.ppm outside masked entry.
- Use the second window for simulated battery, charging, brightness, display, radio states, GPS fix, disposable SD presence, memory pressure, a failed display write, and two keyboard demos. The action key also accepts a mouse hold. These controls never call device drivers. Rotation and timeout are sample settings only. Choose portrait or landscape at launch.
- The 128x64 profile tests mono fallback and paging. PSRAM sizes inform synthetic memory readings. They do not impose OS memory limits. The synthetic clock starts at 08:42. No saved preferences or actual personal data are needed.

## Build from the repository root

Use CMake 3.20+, Ninja, GCC, Python 3 and the SDL2 development package. On Windows the examples use MSYS2 UCRT64 and an unpacked SDL2 2.32.10 MinGW package. The packet build is independent of Callisto and LVGL.

```powershell
$env:Path = "C:\msys64\ucrt64\bin;$env:Path"
cmake -S simulator -B build/desktop14 -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$(Resolve-Path build/SDL2-2.32.10/x86_64-w64-mingw32)"
cmake --build build/desktop14
.\build\desktop14\esp_preview.exe --size 410x502 --psram 8
```

For both backends configure a separate build directory with the extra option `-DLVGL_SOURCE=<absolute path to LVGL 9.5.0>`. Run that binary with `--lvgl` for the comparison. The optional path is local and no dependency is fetched. To package that build run `python simulator/package.py build/sim build/SDL2-2.32.10 build/ESPGeneric-Phase14.zip --lvgl <LVGL-directory>`.

## Automated replay

```sh
cmake -S simulator -B build/preview -DDESKTOP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/preview
python simulator/check.py build/preview/esp_preview build/preview/report
```

Append .exe on Windows. With a desktop comparison binary add `--desktop --compare` to check.py. This runs SDL through its dummy driver. For one replay run `esp_preview.exe --replay walkthrough.txt` in a writable folder. Capture names are overwritten. Use only trusted scripts. Trace fields are step, operation, route, transferred bytes and elapsed microseconds. Only the benchmark omits screenshot writes from timings. See docs/stage-14-results.md in the repository for measurements, scope and limitations.
