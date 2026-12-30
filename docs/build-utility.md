# ESPGeneric native build utility (Stage 0J–0L)

`tools/build.py` is a standard-library-only Python frontend over the board and composition resolver and the pinned ESP-IDF v5.5.2 toolchain. It does not implement another build engine, install SDKs, use PlatformIO, or add firmware code.

Run commands from the repository root.

## VS Code tasks (optional)

The shared `.vscode/tasks.json` calls the same `tools/build.py` frontend via PowerShell on Windows or Bash on Linux/macOS. Install ESP-IDF v5.5.2 and select it in **ESP-IDF: Select Current ESP-IDF Version** in the ESP-IDF extension; the tasks use that workspace's `idf.currentSetup`. Each task activates the selected SDK first. Set `IDF_TOOLS_PATH` in the environment before starting VS Code if your SDK tools are in a custom location. On Windows, the launcher recognizes the standard EIM tools root `C:\Espressif\tools` if present; otherwise it uses the SDK default. The local `.vscode/settings.json` remains ignored.

- **Ctrl+Shift+B** (Run Build Task): ESPGeneric interactive firmware selection and build.
- **Tasks: Run Task**: quick P4/S3 minimal build, Flash firmware, or Monitor firmware.
- Flash and Monitor require an explicit serial port (Windows `COM5`, Linux `/dev/ttyUSB0`, macOS `/dev/cu.usbmodem...`) and the matching board/firmware selection. Verify actual hardware and back up existing data before flashing. Monitoring requires a previously built matching ELF; it does not flash.

The tasks do not replace the native compiler, install SDKs, or change CI. The extension's default build icon does not automatically select an ESPGeneric composition; use the project tasks instead.

## Select a configuration

```sh
python tools/build.py
python tools/build.py --list-boards
python tools/build.py --list-features
python tools/build.py --list-drivers
python tools/build.py --list-presets
python tools/build.py --list-configurations
python tools/build.py --configuration s3-minimal
python tools/build.py --board generic-esp32s3
python tools/build.py --board generic-esp32p4 --memory f16r16-hex --mode generic-configurable --driver diagnostic-loopback
python tools/build.py --board generic-esp32s3 --preset diagnostics --exclude diagnostic-loopback
```

With no selection, the default interactive menu requires a terminal. Select a named configuration or customize a board, its memory variant, mode, preset and any additional features/drivers/exclusions. Non-interactive callers must explicitly select a board, target, profile or named configuration. `--interactive` explicitly requests the menu; `--target esp32s3` resolves the generic board. Options `--enable` (alias `--feature`), `--driver` and `--exclude` accept repeated flags or comma-separated IDs. The same dependency and compatibility checks are always used.

## Named firmware configurations (Stage 11A-11C)

`profiles/firmware-configurations.json` is an array of standalone build profile
objects. Each has a unique `id` and references a registered board and memory
variant. The interactive menu offers custom or catalog selection; custom is
the default. Non-interactive builds can use `--configuration ID` instead of
`--board`, `--target` or `--profile`. Selection overrides cannot be mixed with
named configurations. The complete catalog is validated on listing or selection;
unrelated custom/standalone builds do not depend on the catalog.

```sh
python tools/build.py --configuration p4-minimal --validate
python tools/build.py --configuration s3-diagnostics --validate --save-profile my-build.json
python tools/build.py --profile my-build.json
```

Copy any entry directly into a standalone profile or save it with the command
above. The generated build-profile.json preserves the complete selected object,
including its ID and array order (JSON formatting is not significant). Older
standalone profiles without IDs remain valid and retain canonical sorting. The ID is host-only and does not
affect resolved modules, native arguments, build directory or OTA compatibility.
Board definitions remain hardware-only; optional software features belong in
these configurations. The existing profile schema is shared by the catalog
schema; unique catalog IDs and semantic dependencies are checked by the resolver.

## Save or load portable profiles

```sh
python tools/build.py --board generic-esp32s3 --driver diagnostic-loopback --validate --save-profile my-build.json
python tools/build.py --profile my-build.json
```

Profiles contain the validated board, memory, mode, preset, explicit features, drivers and exclusions; not absolute paths, credentials or serial ports. They conform to `schemas/build-profile-v1.schema.json` and are revalidated on load. Profile inputs cannot be combined with selection overrides: edit or generate a new profile for a new configuration. Save never overwrites an existing file. Example profiles are in `profiles/examples/`.

## Output and actions

The default native action is build. Listing, validation and directory printing do not require ESP-IDF. Other actions require the active pinned SDK environment.

| Action | Behavior |
|---|---|
| --validate | Show resolved selection without configuring or compiling; save only if explicitly requested |
| --print-build-dir | Print repository-relative output path only, no writes |
| --configure | Native idf.py reconfigure; generate SDK configuration and profile |
| --size | Native idf.py size; update artifact report after success |
| --clean | Native idf.py clean for existing validated configuration |
| --flash --port PORT | Explicit native build/flash, only for verified compatible hardware |
| --monitor --port PORT | Native monitor for existing firmware; explicit serial port required |

Actions are mutually exclusive. Native arguments are passed as an argument list, not shell commands. Native errors propagate; the utility never automatically flashes. Before flashing, confirm physical flash size/mode, PSRAM, chip revision and board wiring. Generic profiles do not certify particular hardware. Physical flash and monitor have not yet been validated.

Build directories use `build/<board>/<variant>/<mode>-<preset>-<composition hash>`. Full fingerprints in the generated board and composition metadata reject mismatches even if a shortened path hash collides. The default output path does not follow symlinks. Repeated identical configurations reuse the directory, while modified selections get a separate configuration. The build tool invokes the native idf.py with explicit board, mode, feature and SDKCONFIG arguments.

Successful builds produce the native bootloader, partition table, application BIN/ELF, flasher_args.json, sdkconfig, generated board/composition selections, reusable build-profile.json and artifacts.json (relative paths, byte counts and SHA-256). The report is host-only; it is not a signature or proof of bit-for-bit reproducibility. A new native operation that can change build output invalidates the preceding report before running. A configure-only operation does not claim that binaries exist.

CI covers save/reload, both modes and targets, representative PSRAM configurations, native configure/build/size, and verifies actual component and ELF symbol composition. No firmware tasks or allocations are introduced by this host frontend.
