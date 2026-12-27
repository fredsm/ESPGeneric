"""Stage 1A–1C: host-only validation and generation of compact board bindings."""
# No ESP-IDF import or runtime JSON parser. All IDs are native controller indices.
LIMIT = 32
NONE = 255
# ESP-IDF v5.5.2 SoC caps; restrict to HP I2C/UART and general-purpose SPI.
CONTROLLERS = {
    "esp32s3": {"i2c": {0, 1}, "spi": {1, 2}, "uart": {1, 2}},
    "esp32p4": {"i2c": {0, 1}, "spi": {1, 2}, "uart": {1, 2, 3, 4}},
}
# Reserve UART0 and all SDK USB Serial/JTAG PHY pin alternatives.
CONSOLE_PINS = {"esp32s3": {19, 20, 43, 44}, "esp32p4": {24, 25, 26, 27, 37, 38}}
V2_KEYS = {"identity", "routing_reference", "input_only_pins", "interfaces", "devices"}
KIND = {"gpio": "EG_BOARD_GPIO", "i2c": "EG_BOARD_I2C",
        "spi": "EG_BOARD_SPI", "uart": "EG_BOARD_UART"}
SIGNALS = {"i2c": ("sda", "scl"), "spi": ("sclk", "mosi", "miso"), "uart": ("tx", "rx")}
DEVICE_KEYS = {
    "gpio": {"pin", "direction", "initial", "pull", "active_low"},
    "i2c": {"interface", "address"},
    "spi": {"interface", "cs", "clock_hz", "mode", "cs_active_high"},
    "uart": {"interface"},
}


def validate_bindings(board, require, exact_keys, slug):
    target = board["target"]
    verified = board["routing_verified"]
    exact_keys(board["identity"], {"manufacturer", "model", "revision"}, "board identity")
    for value in board["identity"].values():
        require(isinstance(value, str) and 0 < len(value.strip()) <= 80 and len(value) <= 80,
                "invalid board identity text")
    reference = board["routing_reference"]
    require(isinstance(reference, str) and len(reference) <= 256 and
            (not verified or bool(reference.strip())), "verified routing requires a reference")
    allowed = set(board["assignable_pins"])
    restricted = board["input_only_pins"]
    require(isinstance(restricted, list) and
            all(type(pin) is int and pin in allowed for pin in restricted),
            "input-only pins must be assignable GPIOs")
    require(len(set(restricted)) == len(restricted), "duplicate input-only GPIO")
    input_only = set(restricted)
    for field in ("interfaces", "devices"):
        require(isinstance(board[field], list) and len(board[field]) <= LIMIT,
                f"{field}: expected at most {LIMIT} entries")
    if not verified:
        require(not board["interfaces"] and not board["devices"],
                "unverified routing cannot declare physical bindings")
    else:
        require(CONSOLE_PINS[target] <= set(board["reserved_pins"]),
                "reserve default SDK UART and USB debug GPIOs")

    names, pins, controllers, interfaces = set(), set(), set(), {}
    addresses, uart_devices = set(), set()

    def name(entry):
        ident = entry["id"]
        require(slug(ident) and ident not in names, "invalid or duplicate logical binding ID")
        names.add(ident)

    def pin(value, output, optional=False):
        if value is None and optional:
            return
        require(type(value) is int and value in allowed, "binding GPIO is not board-assignable or reserved")
        require(not output or value not in input_only, "output uses input-only GPIO")
        require(value not in pins, "GPIO already bound to another signal/device")
        pins.add(value)

    for entry in board["interfaces"]:
        exact_keys(entry, {"id", "kind", "instance", "pins", "rate"}, "interface")
        name(entry)
        kind = entry["kind"]
        require(isinstance(kind, str) and kind in CONTROLLERS[target], "unsupported interface kind")
        instance = entry["instance"]
        require(type(instance) is int and instance in CONTROLLERS[target][kind],
                "controller instance unsupported or reserved")
        key = (kind, instance)
        require(key not in controllers, "duplicate controller instance")
        controllers.add(key)
        exact_keys(entry["pins"], set(SIGNALS[kind]), "interface pins")
        rate = entry["rate"]
        maximum = {"i2c": 400_000, "spi": 40_000_000, "uart": 4_000_000}[kind]
        require(type(rate) is int and 0 < rate <= maximum, "interface rate outside schema limits")
        p = entry["pins"]
        if kind == "i2c":
            pin(p["sda"], True)
            pin(p["scl"], True)
        elif kind == "spi":
            pin(p["sclk"], True)
            require(p["mosi"] is not None or p["miso"] is not None, "SPI needs a data signal")
            pin(p["mosi"], True, True)
            pin(p["miso"], False, True)
        else:
            require(p["tx"] is not None or p["rx"] is not None, "UART needs a data signal")
            pin(p["tx"], True, True)
            pin(p["rx"], False, True)
        interfaces[entry["id"]] = entry

    sdspi_interfaces = set()
    for entry in board["devices"]:
        require(isinstance(entry, dict), "invalid device")
        kind = entry.get("kind")
        require(isinstance(kind, str) and kind in DEVICE_KEYS, "unsupported device kind")
        exact_keys(entry, {"id", "kind", "driver"} | DEVICE_KEYS[kind], "device")
        name(entry)
        require(slug(entry["driver"]), "invalid device driver ID")
        require(entry["driver"] != "storage-sdspi" or kind == "spi",
                "SDSPI requires an SPI device binding")
        if kind == "gpio":
            direction, initial, pull = entry["direction"], entry["initial"], entry["pull"]
            require(direction in ("input", "output"), "invalid GPIO direction")
            require((direction == "input" and initial is None) or
                    (direction == "output" and type(initial) is int and initial in (0, 1)),
                    "GPIO initial level must match direction")
            require(pull in ("none", "up", "down") and (direction == "input" or pull == "none"),
                    "invalid GPIO pull setting")
            require(type(entry["active_low"]) is bool, "invalid GPIO polarity")
            pin(entry["pin"], direction == "output")
            continue
        interface = entry["interface"]
        require(slug(interface) and interface in interfaces and interfaces[interface]["kind"] == kind,
                "device references missing or incompatible interface")
        if kind == "i2c":
            address = entry["address"]
            require(type(address) is int and 0x08 <= address <= 0x77, "invalid/reserved 7-bit I2C address")
            key = (interface, address)
            require(key not in addresses, "duplicate I2C address on interface")
            addresses.add(key)
        elif kind == "spi":
            pin(entry["cs"], True)
            require(type(entry["clock_hz"]) is int and 0 < entry["clock_hz"] <= interfaces[interface]["rate"],
                    "SPI device clock exceeds interface limit")
            require(type(entry["mode"]) is int and 0 <= entry["mode"] <= 3, "invalid SPI mode")
            require(type(entry["cs_active_high"]) is bool, "invalid SPI CS polarity")
            if entry["driver"] == "storage-sdspi":
                require(not sdspi_interfaces, "only one SDSPI device is supported")
                require(entry["mode"] == 0 and not entry["cs_active_high"] and
                        400_000 <= entry["clock_hz"] <= 20_000_000 and
                        all(p is not None for p in interfaces[interface]["pins"].values()),
                        "SDSPI requires full-duplex mode 0, active-low CS and 400kHz–20MHz")
                sdspi_interfaces.add(interface)
        else:
            require(interface not in uart_devices, "UART interface already has a device")
            uart_devices.add(interface)
    for interface in sdspi_interfaces:
        require(sum(d.get("interface") == interface for d in board["devices"]) == 1,
                "SDSPI requires an exclusive SPI interface")


def generate_bindings(selection):
    """C initializer fragment. Empty arrays are never emitted."""
    interfaces = sorted(selection.get("interfaces", []), key=lambda x: x["id"])
    devices = sorted(selection.get("devices", []), key=lambda x: x["id"])
    index = {entry["id"]: n for n, entry in enumerate(interfaces)}
    masks = {kind: 0 for kind in ("i2c", "spi", "uart")}
    for entry in interfaces:
        masks[entry["kind"]] |= 1 << entry["instance"]
    lines = ["#pragma once", "/* Generated immutable binding metadata, never hardware init. */",
             f"#define EG_BOARD_INTERFACE_COUNT {len(interfaces)}",
             f"#define EG_BOARD_DEVICE_COUNT {len(devices)}",
             f"#define EG_BOARD_INPUT_ONLY_MASK UINT64_C(0x{sum(1 << n for n in selection.get('input_only_pins', [])):x})"]
    for kind, mask in masks.items():
        lines.append(f"#define EG_BOARD_{kind.upper()}_MASK UINT16_C(0x{mask:x})")
    if interfaces:
        lines.append("static const eg_board_interface_t board_interfaces[] = {")
        for entry in interfaces:
            kind = entry["kind"]
            fields = ", ".join(f".{signal} = {entry['pins'][signal] if entry['pins'][signal] is not None else 'EG_BOARD_NO_PIN'}"
                               for signal in SIGNALS[kind])
            lines.append(f'    {{.id = "{entry["id"]}", .kind = {KIND[kind]}, .instance = {entry["instance"]}, '
                         f'.rate = {entry["rate"]}, .pins.{kind} = {{{fields}}}}},')
        lines.append("};")
    if devices:
        lines.append("static const eg_board_device_t board_devices[] = {")
        for entry in devices:
            kind = entry["kind"]
            n = "EG_BOARD_NO_INTERFACE" if kind == "gpio" else index[entry["interface"]]
            fields = ""
            if kind == "gpio":
                fields = (f'.pin = {entry["pin"]}, .output = {int(entry["direction"] == "output")}, '
                          f'.initial = {entry["initial"] if entry["initial"] is not None else "EG_BOARD_NO_LEVEL"}, '
                          f'.pull = EG_BOARD_PULL_{entry["pull"].upper()}, .active_low = {int(entry["active_low"])}')
            elif kind == "i2c":
                fields = f'.address = {entry["address"]}'
            elif kind == "spi":
                fields = (f'.cs = {entry["cs"]}, .clock_hz = {entry["clock_hz"]}, '
                          f'.mode = {entry["mode"]}, .cs_active_high = {int(entry["cs_active_high"])}')
            prefix = (f'    {{.id = "{entry["id"]}", .driver = "{entry["driver"]}", '
                      f'.kind = {KIND[kind]}, .interface_index = {n}')
            lines.append(prefix + (f", .config.{kind} = {{{fields}}}" if fields else "") + "},")
        lines.append("};")
    return "\n".join(lines) + "\n"
