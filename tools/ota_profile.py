"""OTA v1 host identity; independent of release version and manifest implementation."""
import hashlib
import json

OTA_INITIAL_ARTIFACT = "ota_data_initial.bin"
OTA_SLOT_BYTES = 0x100000
OTA_DATA_OFFSET = 0x213000
OTA_DATA_BYTES = 0x2000
SINGLE_SLOT_BYTES = 0x300000
SINGLE_DATA_OFFSET = 0x393000
SINGLE_RECOVERY_BYTES = 0x80000
NET_RECOVERY_BYTES = 0x200000
NET_APP_OFFSET = 0x210000
NET_CONFIG_OFFSET = 0x510000
NET_DATA_OFFSET = 0x513000


def network_recovery(selection):
    return "firmware-recovery-https" in selection["selected"]


def recovery_network_binding(board, selected):
    from tools.board_profiles import require
    require(board["memory"]["flash_mb"] >= 8, "network recovery requires at least 8 MiB flash")
    if board["target"] == "esp32s3":
        require("wifi-native" in selected, "S3 network recovery requires native Wi-Fi")
        return {"kind": "wifi"}
    eth = board.get("ethernet")
    require("ethernet-native" in selected and eth and eth["kind"] == "ip101-rmii",
            "P4 network recovery requires a declared native IP101 RMII Ethernet binding")
    return {"kind": "ethernet", "pins": eth["pins"], "phy_address": eth["phy_address"]}


def layout_version(selection):
    return 2 if "ota-single" in selection["selected"] else 1

def slot_bytes(selection):
    if "layout" in selection:
        return selection["layout"]["slot"]
    return SINGLE_SLOT_BYTES if layout_version(selection) == 2 else OTA_SLOT_BYTES


def compatibility_id(selection):
    # Exact hardware binding and module identities, not source revisions, SDK
    # changes, requested preset aliases or module manifest implementation details.
    payload = {"schema": 1, "board": selection["board_fingerprint"],
               "target": selection["target"], "variant": selection["variant"],
               "layout": ("single-net-v1" if network_recovery(selection) else "single-v1") if layout_version(selection) == 2 else ("ab-v1-fat" if "storage-flash" in selection["selected"] else "ab-v1"),
               "modules": sorted(selection["selected"])}
    if "config" in selection.get("layout", {}):
        payload["layout"] = selection["layout"]
    return hashlib.sha256(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def artifact_paths(base, selection):
    return base + ((OTA_INITIAL_ARTIFACT,) if bool({"ota", "ota-single"} & set(selection["selected"])) else ())

def firmware_sd_device(board, selected):
    """Exactly one selected, dedicated, verified native SD device."""
    from tools.board_profiles import require
    drivers = set(selected) & {"storage-sdspi", "storage-sdmmc"}
    require(board.get("schema_version") in (2, 3) and board.get("routing_verified") and len(drivers) == 1,
            "firmware-sd requires exactly one verified native SD driver")
    devices = [d for d in board["devices"] if d["driver"] in drivers]
    require(len(devices) == 1, "firmware-sd requires exactly one declared SD device")
    device = devices[0]
    interface = next(i for i in board["interfaces"] if i["id"] == device["interface"])
    require(sum(d.get("interface") == interface["id"] for d in board["devices"]) == 1,
            "firmware-sd requires a dedicated SD bus")
    require(interface["kind"] == "spi" or
            (interface["kind"] == "sdmmc" and interface["io_voltage_mv"] == 3300),
            "firmware-sd requires fixed 3.3 V SDMMC or SDSPI")
    return device["id"]
