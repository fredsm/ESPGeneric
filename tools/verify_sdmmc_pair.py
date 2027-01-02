"""Offline SDMMC checks for the pinned P4 and Hosted C6 transport."""
import re
import subprocess

from tools.board_profiles import require


def check_settings(settings):
    required = {
        "IDF_TARGET": '"esp32p4"', "SLAVE_IDF_TARGET_ESP32C6": "y",
        "ESP_WIFI_REMOTE_ENABLED": "y", "ESP_WIFI_REMOTE_LIBRARY_HOSTED": "y",
        "ESP_HOSTED_HOST_FEAT_WIFI": "y", "ESP_HOSTED_HOST_TRANSPORT_BUS_SDIO": "y",
        "ESP_HOSTED_HOST_SDIO_SLOT": "1", "ESP_HOSTED_HOST_SDIO_BUS_WIDTH": "4",
        "ESP_HOSTED_HOST_SDIO_CLK_KHZ": "20000", "ESP_HOSTED_HOST_RESET_GPIO": "54",
    }
    for signal, pin in zip(("CLK", "CMD", "D0", "D1", "D2", "D3"), (18, 19, 14, 15, 16, 17)):
        required["ESP_HOSTED_HOST_SDIO_PIN_" + signal] = str(pin)
    lines = set(settings.splitlines())
    for key, value in required.items():
        require(f"CONFIG_{key}={value}" in lines, f"paired transport requires {key}={value}")
    for key in ("ESP_HOSTED_SD_PWR_CTRL_LDO_INTERNAL_IO", "ESP_HOSTED_AUTO_CALL_INIT_BEFORE_APP_MAIN",
                "ESP_HOSTED_HOST_TRANSPORT_RESTART_ON_FAILURE"):
        require(f"# CONFIG_{key} is not set" in lines, f"unsafe paired transport setting: {key}")


def check_calls(disassembly):
    """Check linked targets, separately from the indirect transaction callback."""
    functions = ("sdmmc_host_init_slot", "sdmmc_host_deinit_slot", "sdmmc_card_init",
                 "sdmmc_host_do_transaction")
    calls = {name: set() for name in functions}
    raw = set()
    source = ""
    for line in disassembly.splitlines():
        if "<" not in line:
            continue
        label = re.match(r"^[0-9a-f]+ <([^>]+)>:$", line.strip())
        if label:
            source = label[1].split(".")[0]
            continue
        ref = re.search(r"<(__wrap_)?(sdmmc_host_init_slot|sdmmc_host_deinit_slot|"
                        r"sdmmc_card_init|sdmmc_host_do_transaction|sdmmc_host_deinit)>", line)
        if not ref:
            continue
        wrapper, target = ref.groups()
        if source == target or source == "__wrap_" + target:
            if source != target and not wrapper:
                raw.add(target)
            continue
        require(wrapper and target in calls, f"unguarded SDMMC reference: {source} -> {target}")
        calls[target].add(source)
    require(raw == set(functions), f"missing underlying SDMMC calls: {set(functions)-raw}")
    for target, sources in calls.items():
        if target == "sdmmc_host_do_transaction":
            continue
        require(any(s.startswith("eh_host_port_sdio_") for s in sources) and
                any(s.startswith("mmc_") for s in sources),
                f"missing SD or Hosted guard for {target}: {sorted(sources)}")


def check_tables(regions, addresses):
    """GCC emits SDMMC_HOST_DEFAULT as a constant copied into each host."""
    transaction = "sdmmc_host_do_transaction"
    stop = "sdmmc_host_deinit_slot"
    guarded = addresses["__wrap_" + transaction] + addresses["__wrap_" + stop]
    for obj in ("eh_host_port_sdio.c.obj", "eg_storage_sdmmc.c.obj"):
        data = regions.get(obj, b"")
        require(guarded in data, f"missing wrapped SDMMC callback pair in {obj}")
        require(addresses[transaction] not in data and addresses[stop] not in data,
                f"raw SDMMC callback in {obj}")


def verify_callbacks(build):
    from elftools.elf.elffile import ELFFile

    regions = {}
    addresses = {}
    with (build / "espgeneric.elf").open("rb") as stream:
        elf = ELFFile(stream)
        table = elf.get_section_by_name(".symtab")
        for name in ("sdmmc_host_do_transaction", "sdmmc_host_deinit_slot"):
            for prefix in ("", "__wrap_"):
                symbol = prefix + name
                entries = table.get_symbol_by_name(symbol)
                require(entries and len(entries) == 1, f"ambiguous SDMMC symbol: {symbol}")
                addresses[symbol] = entries[0]["st_value"].to_bytes(4, "little")
        # Match only live input sections in the linker map, excluding discarded
        # sections at zero and debug data that may mention the same addresses.
        pattern = re.compile(r"\s+\.rodata\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+"
                             r".*\((eh_host_port_sdio\.c\.obj|eg_storage_sdmmc\.c\.obj)\)\s*$")
        with (build / "espgeneric.map").open(encoding="utf8", errors="replace") as linker_map:
            for line in linker_map:
                match = pattern.match(line)
                if not match:
                    continue
                addr, size = int(match[1], 16), int(match[2], 16)
                if not addr or not size:
                    continue
                offset = next(elf.address_offsets(addr, size), None)
                require(offset is not None, f"unmapped SDMMC data: {match[3]}")
                stream.seek(offset)
                regions[match[3]] = stream.read(size)
    check_tables(regions, addresses)


def verify_pair(build, objdump, symbols):
    check_settings((build / "sdkconfig").read_text(encoding="utf-8"))
    require("sdmmc_host_deinit" not in symbols, "global SDMMC teardown linked in paired build")
    require({"sdmmc_read_sectors", "sdmmc_write_sectors", "sdmmc_io_read_bytes",
             "sdmmc_io_write_bytes", "eg_sd_media_mount", "eg_sd_media_detach"} <= symbols,
            "missing SD or SDIO data path")
    result = subprocess.run([str(objdump), "-d", str(build / "espgeneric.elf")],
                            text=True, errors="replace", capture_output=True, check=True)
    check_calls(result.stdout)
    verify_callbacks(build)
