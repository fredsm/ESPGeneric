# Stage 11 - Firmware configuration and universal keyboard framework

## 11A-11C - Named firmware configuration catalog

- `profiles/firmware-configurations.json` is a nonempty array of exact
  standalone build profile objects. Each entry has a unique slug `id`;
  the existing v1 profile accepts the optional ID, retaining compatibility
  with every older unnamed profile. The catalog schema references the
  shared object schema, and the same Python resolver verifies each entry.
- The board profile remains exclusively a hardware definition. No new
  board properties, SDK defaults, native dependencies or runtime state.
  The initial catalog contains minimal and diagnostics examples for both
  targets, using existing public generic profiles (unverified routing).
- `--list-configurations` and `--configuration ID` select named profiles.
  The interactive menu offers custom (default) or catalog selection.
  Ambiguous mixed selection and unknown IDs fail; standalone builds remain
  independent of catalog validity.
- Saved and generated named build-profile.json preserve the exact JSON object
  and array ordering, including ID. Formatting/object key order may differ;
  legacy unnamed profiles retain their previous canonical sorting.
  The ID is metadata, excluded from composition fingerprints, native
  arguments and OTA compatibility. No conversion or duplicate resolver.
- Host regressions exercise invalid catalogs, exact copy/reload, both
  processors, old profiles, and unchanged resolved identities. The existing
  minimal native CI cases additionally build through the named catalog,
  compare against the independent CI input and verify the generated object.
  All native cases and memory limits remain unchanged; exact reviewed
  frontend changes retain fast selection, unrelated changes fall back full.

## 11D-11F - Optional keyboard foundation (planned)

The keyboard is a framework service, not a tool. Its inclusion is controlled
by the firmware configuration, not the board definition. Text editing and
session contracts will be independent of display geometry and input devices.
Layout/presentation design must be reviewed before 11G; no keyboard code is
introduced by 11A-11C.
