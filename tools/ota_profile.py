"""OTA v1 host identity; independent of release version and manifest implementation."""
import hashlib
import json

OTA_INITIAL_ARTIFACT = "ota_data_initial.bin"
OTA_SLOT_BYTES = 0x100000
OTA_DATA_OFFSET = 0x213000
OTA_DATA_BYTES = 0x2000


def compatibility_id(selection):
    # Exact hardware binding and module identities, not source revisions, SDK
    # changes, requested preset aliases or module manifest implementation details.
    payload = {"schema": 1, "board": selection["board_fingerprint"],
               "target": selection["target"], "variant": selection["variant"],
               "layout": "ab-v1-fat" if "storage-flash" in selection["selected"] else "ab-v1",
               "modules": sorted(selection["selected"])}
    return hashlib.sha256(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def artifact_paths(base, selection):
    return base + ((OTA_INITIAL_ARTIFACT,) if "ota" in selection["selected"] else ())
