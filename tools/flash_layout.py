"""Plan only before provisioning. Never move partitions on a live device."""
from tools.board_profiles import require, write_if_changed

MIB = 1 << 20
ALIGN = 1 << 16
FIELDS = {"application_bytes", "growth_bytes", "preferred_percent", "max_slot_bytes"}


def validate_flash(config):
    require(isinstance(config, dict) and config.keys() == FIELDS and
            all(type(v) is int and 0 <= v <= 0xffffffff for v in config.values()),
            "invalid flash layout parameters")
    require(config["application_bytes"] and config["preferred_percent"] <= 100 and
            config["application_bytes"] + config["growth_bytes"] <= config["max_slot_bytes"],
            "invalid flash image or growth allowance")


def plan(flash_mb, selected, config):
    validate_flash(config)
    total = flash_mb * MIB
    fat = "storage-flash" in selected
    ab = "ota" in selected
    need = config["application_bytes"] + config["growth_bytes"]
    if "ota-single" in selected:
        # Independent recovery binaries and manifests share this fixed ABI.
        from tools.ota_profile import NET_APP_OFFSET, SINGLE_SLOT_BYTES
        offset = NET_APP_OFFSET if "firmware-recovery-https" in selected else 0x90000
        require(not ab and not fat and offset + SINGLE_SLOT_BYTES + 0x5000 <= total and
                need <= SINGLE_SLOT_BYTES <= config["max_slot_bytes"],
                "incompatible single-slot recovery or insufficient flash")
        return {"slot": SINGLE_SLOT_BYTES, "recovery": offset - ALIGN}
    slots = 2 if ab else 1
    fixed = ALIGN + 0x3000 + (0x2000 if ab else 0)
    limit = (total - fixed - (MIB if fat else 0)) // slots
    if ab:
        limit = min(limit, 3 * MIB)  # shared firmware transfer ceiling
    high = min(config["max_slot_bytes"], limit) // ALIGN * ALIGN
    low = (need + ALIGN - 1) // ALIGN * ALIGN
    require(low <= high, "application, growth and data minima do not fit flash")
    preferred = total * config["preferred_percent"] // 100 // ALIGN * ALIGN
    slot = min(high, max(low, preferred))
    settings = ALIGN + slots * slot
    end = settings + 0x3000 + (0x2000 if ab else 0)
    return {"slot": slot, "config": settings, "alternate": ALIGN + slot if ab else 0,
            "otadata": settings + 0x3000 if ab else 0, "data": end if fat else 0,
            "data_bytes": total - end if fat else 0, "end": total if fat else end}


def entries(layout):
    result = {"nvs": (1, 2, 0x9000, 0x6000, 0), "phy_init": (1, 1, 0xf000, 0x1000, 0)}
    if layout["alternate"]:
        result["ota_0"] = (0, 16, ALIGN, layout["slot"], 0)
        result["ota_1"] = (0, 17, layout["alternate"], layout["slot"], 0)
    else:
        result["factory"] = (0, 0, ALIGN, layout["slot"], 0)
    result["eg_config"] = (1, 2, layout["config"], 0x3000, 0)
    if layout["otadata"]:
        result["otadata"] = (1, 0, layout["otadata"], 0x2000, 0)
    if layout["data"]:
        result["eg_data"] = (1, 0x81, layout["data"], layout["data_bytes"], 0)
    return result


def generate(layout, out):
    csv = out / "partitions.csv"
    lines = [f"{name},0x{typ:x},0x{sub:x},0x{offset:x},0x{size:x},"
             for name, (typ, sub, offset, size, _) in entries(layout).items()]
    write_if_changed(csv, "\n".join(lines) + "\n")
    write_if_changed(out / "sdkconfig.layout",
                     f'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="{csv.resolve().as_posix()}"\n')
    return [f"#define EG_LAYOUT_{k.upper()} 0x{v:x}u" for k, v in layout.items()]


def verify_image(selection, size):
    if "layout" in selection:
        require(0 < size <= selection["layout"]["slot"] - selection["resources"]["flash"]["growth_bytes"],
                "built image leaves insufficient growth space")
