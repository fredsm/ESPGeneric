# Stage 12: Guition JC4880P443C-I-W-Y hardware bring-up

## Scope and status (12A–12C)

Stage 11 Full CI passed on `339fdd1`. This stage adds a deliberately providerless Guition v2 board profile (16 MiB flash, DIO; PSRAM disabled) with an optional existing serial console. All GPIOs are reserved, no interfaces/devices are declared, and no driver is mandatory. It is not a full board support package or a qualified flashing image. No display, touch, C6 radio, SD card, audio, battery, or camera initialization is included. Boot/console/flash still use native SDK peripherals. No manager or firmware lifecycle change is needed.

### 12A — Identify and preserve the physical board

The manufacturer's [model list](https://www.guition.com/model-selection) identifies JC4880P443C_I_W_Y as the 480 x 800 capacitive touchscreen model with P4, C6, 16 MiB flash and 32 MiB PSRAM. The [manufacturer specification](https://www.guition.com/icms/upload/fb081940d6fc11f09850077a33e1404f/file/productmanager-productfile/5dfbe9a7c0fc44869270528bd2411b1e/Directory/JC4880P443C_I_W%20Specifications-EN-V1.0_1776241869964.pdf) lists its USB, UART and camera interfaces. These are model-level facts, not confirmation of the installed silicon revision or actual routing. Community [board notes](https://github.com/ultramcu/guition-jc4880p443c-i-w) are a useful cross-check for later peripheral integration, not a source of enabled pin bindings in this stage.

Before writing anything:

1. Record the PCB/module revision if visible, find the P4 USB serial/download port in your OS, and disconnect other ESP devices to avoid selecting the wrong target. Use a known data cable and stable power. Close other serial monitors. If needed use the vendor's documented P4 bootloader sequence; do not select the C6 processor or modify its firmware.
2. In the activated ESP-IDF v5.5.2 terminal, replace `COM5` with the identified P4 port. Read the chip/flash identity and security information (no persistent writes):

   ```powershell
   python -m esptool --chip esp32p4 --port COM5 flash_id
   python -m esptool --chip esp32p4 --port COM5 get_security_info
   ```

   Record chip revision and detected flash size. Stop if the target is not ESP32-P4 or the detected flash is not 16 MB, if secure boot/flash encryption/download restrictions are enabled or unclear, or if the chip is outside the supported revision ranges. Do not bypass security or force esptool's chip/revision checks. Do not rely on the model or directory name as proof of silicon revision.
3. Back up the **entire P4 flash** to a new private file outside Git (factory firmware/data can include credentials). Only after verifying 16 MiB and the security state, read from address zero, using a portable explicit byte count. Choose a fresh directory/name; do not overwrite an existing backup. Example for Windows:

   ```powershell
   $backupDir = Join-Path $env:USERPROFILE ('ESPGeneric-device-backups/guition-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
   New-Item -ItemType Directory -Path $backupDir -ErrorAction Stop | Out-Null
   $backup = Join-Path $backupDir 'factory-p4-16MiB.bin'
   python -m esptool --chip esp32p4 --port COM5 read_flash 0x0 0x1000000 $backup
   if ($LASTEXITCODE -ne 0 -or (Get-Item -LiteralPath $backup).Length -ne 16777216) { throw 'Backup failed or incomplete; do not flash' }
   Get-FileHash -LiteralPath $backup -Algorithm SHA256
   ```

   Record the digest and retain the backup. A hash checks file identity, not restorability; preferably read again to a separate file and compare SHA-256 hashes before first flash. Do not publish the raw backup or hashes associated with private device data. Secure/encrypted devices may require vendor-specific recovery; a raw read is not a guarantee of restoration. Stage 12 does not read or write the C6 flash.

### 12B — Select the matching first firmware

ESP-IDF v5.5.2 `components/esp_hw_support/port/esp32p4/Kconfig.hw_support` explicitly separates P4 revision 0.x/1.x from revision 3.x. A single binary cannot target both. The new opt-in silicon family is included in the board fingerprint so build directories cannot be reused across revision families. Existing profiles are unchanged.

| Detected P4 silicon revision | Named configuration | Flash | PSRAM |
| --- | --- | --- | --- |
| v0.1 through v1.99 | `guition-p4-bringup-rev0-1` | 16 MiB DIO | off |
| v3.0 through v3.99 | `guition-p4-bringup-rev3` | 16 MiB DIO | off |
| Other / unknown | **Stop; establish compatibility** | - | - |

The default board memory variant selects the earlier family for build selection only, not hardware detection. Choose the explicit named configuration after identifying the chip. No profile is certified as flashable before hardware identification. Do not flash the generic P4 image or choose the revision based on the listing's marketing claims. The named configurations opt into `serial-console` as their only optional module. The default SDK UART0 console remains primary; USB Serial/JTAG output may be available as the SDK's secondary console. Interactive commands require the actual primary console connection. If using an external adapter, verify the board's documented UART0 connector and 3.3 V logic levels, and do not connect an unverified pin or duplicate power supply.

### 12C — Build, inspect, and perform first flash only after 12A

From an activated SDK terminal in the repository root, set `$configuration` to the matching configuration from the table (example is v3, not a hardware assumption):

```powershell
$configuration = 'guition-p4-bringup-rev3'
python tools/build.py --configuration $configuration --validate
python tools/build.py --configuration $configuration
```

Or use VS Code **Ctrl+Shift+B**, select named configuration, and choose the correct Guition revision family. Verify successful compilation and generated `artifacts.json`. The image uses a 1 MiB factory partition with separate ESPGeneric NVS settings; it will replace the factory project's bootloader, partition table and application in flash. The manufacturer display may remain dark; this is expected. No erase-all operation is necessary. Stop if any identification, backup, security or compatibility check is unresolved.

After these conditions are met, use **Tasks: Run Task → ESPGeneric: Flash firmware**, enter the confirmed P4 COM port, and choose the same named configuration; alternatively:

```powershell
python tools/build.py --configuration $configuration --flash --port COM5
python tools/build.py --configuration $configuration --monitor --port COM5
```

Or select **ESPGeneric: Monitor firmware** for the same port and configuration. Close other monitors before flashing. Monitor at the SDK default 115200 baud. Use `Ctrl+]` to exit. Observe boot banner, target, configuration name, core readiness and heap reports; where the primary UART0 path is available send `help`, `status`, `memory`, `capabilities`, `managers` and `resources`. Do not set or save configuration during this first smoke test. Verify several cold starts and no recurring reset/watchdog/panic. The C6 and other board peripherals remain outside this composition. Keep original firmware until successful hardware testing and record the result before enabling PSRAM or display in 12D–12F.

## Validation gates

Both revision configurations have independent native CI cases in the foundation group. They are selected on board/catalog changes and by Full or targeted foundation CI, without increasing the permanent Fast CI matrix. Existing budgets are untouched. The new cases provisionally inherit the existing richer P4 configurable diagnostics image/bin/DIRAM reference envelope (200520/200848/72574 baseline, 208712/209040/74622 limit bytes), not new hardware measurements; record their actual CI usage when available. Host tests verify the profile has no physical bindings, distinct compiler guards, legacy target defaults, named selection and CI coverage. A successful compile and CI budget gate do not prove the physical board is functional. 12A physical identity, backup and 12C flash/boot test remain pending until the hardware operator actually performs and verifies them.
