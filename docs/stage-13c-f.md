# Phase 13C–13F — Physical boards and firmware enablement

A physical board has one installed memory description. Two builds for the same N16R8 board can enable or disable its 8 MiB PSRAM and still refer to exactly the same hardware. The default is off.

## Migration

| Physical board ID | Installed flash / PSRAM in MiB | Named firmware configuration | Derived SDK label |
|---|---|---|---|
| `esp32-s3-devkitc-1-v1-1-n16r8` | 16 / 8 octal | `devkitc-s3-minimal` | `f16r0` |
| same | same | `devkitc-s3-psram` | `f16r8-octal` |
| `esp32-p4-function-ev-board-v1-5-2` | 16 / unknown | `function-ev-p4-minimal` | `f16r0` |
| `guition-jc4880p443c-i-w-y-rev0-1` | 16 / unknown | `guition-p4-bringup-rev0-1` | `f16r0-rev0-1` |
| `guition-jc4880p443c-i-w-y` | 16 / provisional 32 HEX | `guition-p4-bringup-rev3` | `f16r0-rev3` |
| same | same | `guition-p4-psram-rev3`, `guition-p4-services-rev3` | `f16r32-hex-rev3` |

**The bare Guition ID now defaults to rev3.** Previously it selected rev0–1. Select the suffixed board for early silicon. Old saved v1 requests and explicit `--memory f16r0-rev0-1` with the original ID resolve to that suffixed board. A bare selection cannot identify the connected chip. Both Guition profiles retain USB Serial/JTAG and deny GPIO activation. The early profile and the 32 MiB assumption remain provisional.

## Authoring and validation

- [Board v3](../schemas/board-v3.schema.json) requires a leaf ID, name and `installed_memory`. Put the P4 silicon family on that leaf when known. Create a separate file for a different module, revision or installed capacity. Record PSRAM as `specified`, `provisional` or `unknown`. Unknown requires null size and mode. Confirmed absence uses zero and `none`. Neither permits enablement. Provisional capacity allows offline checks only and requires hardware confirmation before use.
- [Shared fields](../schemas/board-shared-v1.schema.json) come from one optional `extends` key naming a file stem in [boards/shared](../boards/shared). Each parent contributes whole fields. The resolver rejects missing parents, cycles, chains over 32 parents and any repeated field, including arrays. It validates the merged profile for GPIO, device, controller and target conflicts. Unverified routing forbids assignable pins, bindings and mandatory drivers.
- [Firmware v2](../schemas/build-profile-v2.schema.json) selects a physical board and requires boolean `enable_psram`. Features and optional drivers remain firmware choices. See the [catalog](../profiles/firmware-configurations.json). Generic v1 development templates and synthetic v2 board fixtures keep their existing memory options. Fixtures remain excluded from publication.

Validate offline and save a reusable request with

```powershell
python tools/build.py --board esp32-s3-devkitc-1-v1-1-n16r8 --psram on --validate --save-profile build/devkitc.json
python tools/build.py --configuration guition-p4-bringup-rev3 --validate
```

## Compatibility and evidence

The hardware fingerprint covers the resolved v3 definition. Moving identical fields into a parent preserves it. Changing an inherited field changes it. PSRAM enablement selects SDK defaults, a distinct build directory, composition and OTA compatibility ID. The migration changes existing physical fingerprints. Rebuild physical artifacts and treat earlier OTA identities as incompatible. The generated header exposes the source schema and installed PSRAM separately from configured PSRAM. The driver binding interface remains version 2.

Offline checks covered the four raw and expanded physical files, shared definition, catalog, all 270 CI case resolutions, header generation for 21 physical CI rows and 11 named configurations, and native ESP-IDF v5.5.2 builds for S3 N16R8 with PSRAM and Guition rev3 without it. Both passed artifact, layout, composition and size checks. No physical validation, boot test or OTA transfer was performed. [Phase 12](stage-12.md) hardware qualification remains open.
