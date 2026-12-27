# Core settings and local serial console (0S–0U)

## Settings

Schema 1 is an explicit 8-byte wire record: ASCII EG, schema byte 1, length byte 8, safe-boot byte (0 normal, 1 safe), boot-report byte (0 hide detailed heap/capability report, 1 show), two reserved zero bytes. Never serialize compiler-dependent C struct padding. Defaults are normal boot and report on. Settings cannot change target, board, memory profile, routing policy or compiled modules.

A dedicated 12 KiB `eg_config` NVS data partition starts after the existing 1 MiB factory app (0x110000; size 0x3000). The existing default NVS, PHY and factory offsets/sizes are unchanged. Flash the new partition table along with firmware; verify any custom/manual flash layouts first. No secret storage or encryption is claimed; these flags are non-secret.

The configuration manager alone owns this partition. It mounts, opens read-only, loads and validates the single `core/settings` blob, closes, and unmounts before boot. Missing namespace/key uses defaults; boot performs no explicit settings save. Native NVS may initialize or recover its own page metadata. Invalid or unknown schema, unavailable partition, NVS failures or cleanup errors force safe boot and read-only protection. No automatic partition erase, repair, migration or overwrite of unknown records. A save validates and compares the candidate, writes only changed settings, commits, closes and unmounts. A save failure keeps the prior in-memory settings and prevents further writes until reboot; actual flash state after an I/O failure requires re-read. Native NVS handles integrity and wear leveling; SDK initialization can allocate temporary heap. No open NVS handle or deliberately resident NVS partition state between operations. Never share this dedicated partition with another component.

Safe mode starts required core managers only, including the configured diagnostic snapshot; it does not assume hardware is safe after failed cleanup. Setting changes apply on next reboot only. Missing settings do not require provisioning. An intentionally persisted safe request can be cleared using the console. Corrupt/unsupported data requires deliberate recovery outside this stage; there is no erase command.

## Local serial console

Enable explicitly at build time (the minimal build excludes the console and returns from app_main):

```sh
python tools/build.py --board generic-esp32s3 --feature serial-console
python tools/build.py --board generic-esp32p4 --feature serial-console
```

Use the SDK's **primary** console port (default UART, 115200 baud), not the output-only secondary USB Serial/JTAG port. Attach the appropriate board serial adapter or choose USB Serial/JTAG as the native SDK primary console for a compatible board; no pin or baud reconfiguration is done by ESPGeneric. The selected native UART or USB Serial/JTAG RX driver blocks in the existing app_main task, with a small SDK RX buffer; no extra REPL task, history, readline, shell, polling loop or network endpoint. The console retains the main task stack and SDK driver buffers until `exit` or an input error. USB Serial/JTAG uses an additional native TX buffer. The main task must be pinned to a core for native driver interrupt cleanup. Unsupported primary console selections fail compilation rather than silently providing a nonfunctional feature. Host transport-contract tests exercise both UART and USB Serial/JTAG using stubs; the native cross-target matrix covers default UART only. Real transports must be physically validated. Local terminal echo is optional; the firmware does not echo each character. Send CR or LF. The 64-byte line buffer supports backspace; overflow and invalid control bytes discard the entire line. No arbitrary command execution, pin control, reset or erase commands. Physical console access is the trust boundary, not authentication.

| Command | Effect |
| --- | --- |
| help | Exact command syntax |
| status | Board, target, boot mode, uptime and config |
| memory | On-demand native heap snapshot |
| capabilities | Silicon, board, compiled and ready masks |
| managers | Manager states and errors |
| resources | Allowed GPIO mask, claims and event drops |
| storage | Read-only volume status, handles and errors (only when storage is also selected) |
| connections | Read-only connection ownership, state, policy, errors and BLE counters (only when connectivity is also selected) |
| config show | Loaded and staged settings, schema and write availability |
| config boot normal / safe | Stage next boot policy |
| config report on / off | Stage next boot report setting |
| config save | Explicitly commit changed settings |
| config discard | Discard staged settings |
| exit | Stop console, release SDK driver and return from app_main |

Configuration status values: 0 defaults, 1 loaded, 2 invalid, 3 unsupported, 4 unavailable. Boot state values: 0 not started, 1 normal, 2 degraded, 3 safe. Console readiness is software capability bit 13, set after the driver installs when the capability registry is active and cleared when the console stops. Management console may be used in safe boot when selected. Invalid or failed settings never authorize optional managers. Core diagnostics remain available in all builds.

The optional storage command reports declared metadata and logical lifecycle only (not physical card presence). Volume kinds: 1 flash, 2 SDSPI, 3 SDMMC. States: 0 unavailable, 1 unmounted, 2 mounting, 3 mounted, 4 unmounting, 5 quarantined, 6 formatting. Capability bits: 1 read, 2 write, 4 removable. No media operation is issued by this command.

Host tests use an NVS API stub to exercise codec, load/save, failure protection and explicit writes; they do not emulate the native flash implementation or verify real serial behavior. CI builds with the console both excluded and included on S3/P4 and verifies partition table offsets, component and ELF inclusion.
