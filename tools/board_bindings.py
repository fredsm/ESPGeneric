"""Stage 1AÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“1C: host-only validation and generation of compact board bindings."""
# No ESP-IDF import or runtime JSON parser. All IDs are native controller indices.
LIMIT = 32
NONE = 255
# ESP-IDF v5.5.2 SoC caps; restrict to HP I2C/UART and general-purpose SPI.
CONTROLLERS = {
    "esp32s3": {"i2c": {0, 1}, "spi": {1, 2}, "uart": {1, 2}, "sdmmc": {0, 1}},
    "esp32p4": {"i2c": {0, 1}, "spi": {1, 2}, "uart": {1, 2, 3, 4}, "sdmmc": {0, 1}},
}
# Reserve UART0 and all SDK USB Serial/JTAG PHY pin alternatives.
CONSOLE_PINS = {"esp32s3": {19, 20, 43, 44}, "esp32p4": {24, 25, 26, 27, 37, 38}}
V2_KEYS = {"identity", "routing_reference", "input_only_pins", "interfaces", "devices"}
KIND = {"gpio": "EG_BOARD_GPIO", "i2c": "EG_BOARD_I2C",
        "spi": "EG_BOARD_SPI", "uart": "EG_BOARD_UART", "sdmmc": "EG_BOARD_SDMMC"}
SIGNALS = {"i2c": ("sda", "scl"), "spi": ("sclk", "mosi", "miso"), "uart": ("tx", "rx"),
           "sdmmc": ("clk", "cmd", "d0", "d1", "d2", "d3")}
DEVICE_KEYS = {
    "gpio": {"pin", "direction", "initial", "pull", "active_low"},
    "i2c": {"interface", "address"},
    "spi": {"interface", "cs", "clock_hz", "mode", "cs_active_high"},
    "uart": {"interface"},
    "sdmmc": {"interface"},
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

    if "companion" in board:
        require(verified and target == "esp32p4" and
                board["companion"] == "esp32c6-sdio-slot1" and
                {14, 15, 16, 17, 18, 19, 54} <= set(board["reserved_pins"]),
                "companion requires verified P4 C6 SDIO routing and reserved pins")
        require(all(i.get("instance") == 0 for i in board["interfaces"]
                    if isinstance(i, dict) and i.get("kind") == "sdmmc"),
                "companion reserves SDMMC slot 1")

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
        require(isinstance(entry, dict), "invalid interface")
        extra = {"width", "io_voltage_mv"} if entry.get("kind") == "sdmmc" else set()
        if extra and "io_ldo" in entry:
            require(target == "esp32p4" and entry.get("instance") == 0 and
                    type(entry["io_ldo"]) is int and entry["io_ldo"] == 4,
                    "only P4 SDMMC slot 0 supports the optional LDO4 supply")
            extra.add("io_ldo")
        exact_keys(entry, {"id", "kind", "instance", "pins", "rate"} | extra, "interface")
        name(entry)
        kind = entry["kind"]
        require(isinstance(kind, str) and kind in CONTROLLERS[target], "unsupported interface kind")
        instance = entry["instance"]
        require(type(instance) is int and instance in CONTROLLERS[target][kind],
                "controller instance unsupported or reserved")
        key = (kind, instance)
        if kind == "sdmmc":
            require(not any(k == "sdmmc" for k, _ in controllers),
                    "only one native SDMMC slot may be declared")
        require(key not in controllers, "duplicate controller instance")
        controllers.add(key)
        exact_keys(entry["pins"], set(SIGNALS[kind]), "interface pins")
        rate = entry["rate"]
        maximum = {"i2c": 400_000, "spi": 40_000_000, "uart": 4_000_000, "sdmmc": 20_000_000}[kind]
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
        elif kind == "sdmmc":
            require(type(entry["width"]) is int and entry["width"] in (1, 4),
                    "SDMMC supports 1- or 4-bit SD memory only")
            require(type(entry["io_voltage_mv"]) is int and entry["io_voltage_mv"] == 3300,
                    "SDMMC requires verified fixed 3.3V IO supply")
            require(rate >= 400_000, "SDMMC clock ceiling must permit 400kHz probing")
            width = entry["width"]
            require(all((p[k] is not None) == (width == 4) for k in ("d1", "d2", "d3")),
                    "SDMMC data pins do not match bus width")
            # P4 slot 0 is dedicated IOMUX; slot 1 and S3 slots use GPIO matrix.
            # Pinned SDK v5.5.2 driver/sdmmc_default_configs.h.
            if target == "esp32p4" and instance == 0:
                fixed = dict(clk=43, cmd=44, d0=39, d1=40, d2=41, d3=42)
                require(all(p[k] == fixed[k] for k in p if p[k] is not None),
                        "P4 SDMMC slot 0 requires fixed IOMUX pins")
            for signal in SIGNALS[kind]:
                pin(p[signal], True, signal in ("d1", "d2", "d3"))
        else:
            require(p["tx"] is not None or p["rx"] is not None, "UART needs a data signal")
            pin(p["tx"], True, True)
            pin(p["rx"], False, True)
        interfaces[entry["id"]] = entry

    sdspi_interfaces, sdmmc_interfaces, pwm_slots = set(), set(), set()
    for entry in board["devices"]:
        require(isinstance(entry, dict), "invalid device")
        kind = entry.get("kind")
        require(isinstance(kind, str) and kind in DEVICE_KEYS, "unsupported device kind")
        native = entry.get("driver")
        extra = {"pwm_slot", "frequency_hz"} if native == "pwm-native" else {"window_ms"} if native == "pulse-native" else (
            {"shunt_milliohms"} if native == "sensor-ina219" else
            {"input_mask", "output_mask", "initial_mask"} if native == "gpio-mcp23017" else set())
        exact_keys(entry, {"id", "kind", "driver"} | DEVICE_KEYS[kind] | extra | ({"peripheral"} if "peripheral" in entry else set()), "device")
        if native in ("sensor-sht31","sensor-bme280","sensor-bh1750","sensor-lis3dh","sensor-mpu6050","sensor-ina219","gpio-mcp23017","rtc-ds3231"):
            require(kind == "i2c" and entry.get("peripheral") is True,
                    "sensor requires marked I2C binding")
        if native in ("adc-native","pwm-native","pulse-native","sensor-ds18b20"):
            require(kind == "gpio" and entry.get("peripheral") is True, "native peripheral requires marked GPIO binding")
        if native == "gnss-nmea":
            require(kind == "uart" and entry.get("peripheral") is True, "GNSS requires marked UART binding")
        if native == "onewire-native":
            require(kind == "gpio" and not entry.get("peripheral", False),
                    "raw 1-Wire requires a dedicated unmarked GPIO binding")
        require(type(entry.get("peripheral", False)) is bool and
                ("peripheral" not in entry or kind != "sdmmc"), "invalid peripheral catalog marker")
        name(entry)
        require(slug(entry["driver"]), "invalid device driver ID")
        require(entry["driver"] != "storage-sdspi" or kind == "spi",
                "SDSPI requires an SPI device binding")
        require((entry["driver"] == "storage-sdmmc") == (kind == "sdmmc"),
                "native SDMMC requires storage-sdmmc device binding")
        if kind == "gpio":
            direction, initial, pull = entry["direction"], entry["initial"], entry["pull"]
            require(direction in ("input", "output"), "invalid GPIO direction")
            require((direction == "input" and initial is None) or
                    (direction == "output" and type(initial) is int and initial in (0, 1)),
                    "GPIO initial level must match direction")
            require(pull in ("none", "up", "down") and (direction == "input" or pull == "none"),
                    "invalid GPIO pull setting")
            require(type(entry["active_low"]) is bool, "invalid GPIO polarity")
            if native == "adc-native":
                adc1 = range(1,11) if target == "esp32s3" else range(16,24)
                require(type(entry["pin"]) is int and entry["pin"] in adc1 and entry["pin"] in input_only and
                        direction == "input" and pull == "none" and not entry["active_low"],
                        "native ADC requires dedicated noninverted ADC1 input")
            elif native == "pwm-native":
                slot, hz = entry["pwm_slot"], entry["frequency_hz"]
                require(direction == "output" and initial == int(entry["active_low"]) and
                        type(slot) is int and 1 <= slot <= 3 and slot not in pwm_slots and
                        type(hz) is int and 50 <= hz <= 20000,
                        "PWM requires unique slot 1-3, inactive initial level and 50-20000 Hz")
                pwm_slots.add(slot)
            elif native == "pulse-native":
                require(direction == "input" and pull == "none" and type(entry["window_ms"]) is int and
                        10 <= entry["window_ms"] <= 1000, "pulse requires input, external bias and 10-1000 ms window")
            elif native in ("onewire-native","sensor-ds18b20"):
                require(direction == "output" and initial == 1 and pull == "none" and
                        not entry["active_low"], "1-Wire requires released open-drain GPIO and external pull-up")
            pin(entry["pin"], direction == "output")
            continue
        interface = entry["interface"]
        require(slug(interface) and interface in interfaces and interfaces[interface]["kind"] == kind,
                "device references missing or incompatible interface")
        if native == "gnss-nmea":
            uart = interfaces[interface]
            require(uart["pins"]["rx"] is not None and uart["pins"]["tx"] is None and
                    4800 <= uart["rate"] <= 115200, "NMEA requires dedicated RX-only UART at 4800-115200 baud")
        if kind == "i2c":
            address = entry["address"]
            require(type(address) is int and 0x08 <= address <= 0x77, "invalid/reserved 7-bit I2C address")
            sensor_addresses = {"sensor-sht31": (0x44, 0x45),
                                "sensor-bme280": (0x76, 0x77),
                                "sensor-bh1750": (0x23, 0x5c),
                                "sensor-lis3dh": (0x18, 0x19),
                                "sensor-mpu6050": (0x68, 0x69),
                                "rtc-ds3231": (0x68,)}
            require(native not in sensor_addresses or address in sensor_addresses[native],
                    "invalid sensor address")
            if native == "sensor-ina219":
                shunt = entry["shunt_milliohms"]
                require(0x40 <= address <= 0x4f and type(shunt) is int and 1 <= shunt <= 1000,
                        "INA219 requires address 0x40-0x4f and explicit 1-1000 milliohm shunt")
            elif native == "gpio-mcp23017":
                i, o, initial = (entry[k] for k in ("input_mask","output_mask","initial_mask"))
                require(0x20 <= address <= 0x27 and all(type(v) is int and 0 <= v <= 65535 for v in (i,o,initial)) and
                        (i | o) != 0 and not (i & o) and not (initial & ~o),
                        "MCP23017 requires disjoint authorized masks and initial output levels")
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
                        "SDSPI requires full-duplex mode 0, active-low CS and 400kHzÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“20MHz")
                sdspi_interfaces.add(interface)
        elif kind == "sdmmc":
            require(not sdmmc_interfaces, "only one SDMMC device is supported")
            sdmmc_interfaces.add(interface)
        else:
            require(interface not in uart_devices, "UART interface already has a device")
            uart_devices.add(interface)
    if "ethernet" in board:
        eth = board["ethernet"]
        require(verified and isinstance(eth, dict), "Ethernet requires verified routing")
        kind = eth.get("kind")
        require(kind in ("ip101-rmii", "w5500-spi"), "unsupported Ethernet binding")
        if kind == "ip101-rmii":
            exact_keys(eth, {"kind", "pins", "phy_address"}, "Ethernet binding")
            require(target == "esp32p4", "RMII requires P4")
            signals = {"mdc", "mdio", "tx_en", "txd0", "txd1", "crs_dv", "rxd0", "rxd1", "clock", "reset"}
            require(type(eth["phy_address"]) is int and 0 <= eth["phy_address"] <= 31, "invalid PHY address")
            outputs = {"mdc", "mdio", "tx_en", "txd0", "txd1", "reset"}
        else:
            exact_keys(eth, {"kind", "pins", "instance", "rate"}, "Ethernet binding")
            signals = {"sclk", "mosi", "miso", "cs", "irq", "reset"}
            outputs = {"sclk", "mosi", "cs", "reset"}
            require(type(eth["instance"]) is int and eth["instance"] in CONTROLLERS[target]["spi"],
                    "invalid Ethernet SPI controller")
            require(("spi", eth["instance"]) not in controllers, "Ethernet requires exclusive SPI controller")
            require(type(eth["rate"]) is int and 1_000_000 <= eth["rate"] <= 20_000_000,
                    "Ethernet SPI clock outside limits")
        exact_keys(eth["pins"], signals, "Ethernet pins")
        for signal, gpio in eth["pins"].items():
            pin(gpio, signal in outputs, signal == "reset" and kind == "w5500-spi")

    if "battery_adc" in board:
        b = board["battery_adc"]
        exact_keys(b, {"pin", "divider_num", "divider_den", "max_mv", "low_mv", "critical_mv",
                       "external_pin", "external_active_low", "battery_on_inactive"}, "battery ADC")
        require(verified, "battery ADC requires verified routing")
        adc1_pins = range(1, 11) if target == "esp32s3" else range(16, 24)
        require(type(b["pin"]) is int and b["pin"] in adc1_pins and b["pin"] in input_only,
                "battery ADC requires dedicated input-only ADC1 GPIO")
        pin(b["pin"], False)
        require(all(type(b[k]) is int for k in ("divider_num", "divider_den", "max_mv", "low_mv", "critical_mv")),
                "battery voltage values must be integers")
        require(1 <= b["divider_den"] <= b["divider_num"] <= 1000 and
                1 <= b["critical_mv"] < b["low_mv"] < b["max_mv"] <= 30000,
                "invalid divider or battery threshold range")
        require(b["max_mv"] * b["divider_den"] <= 2450 * b["divider_num"] and
                b["critical_mv"] * b["divider_den"] >= 150 * b["divider_num"],
                "battery range exceeds conservative calibrated ADC input envelope")
        require(type(b["external_active_low"]) is bool and type(b["battery_on_inactive"]) is bool,
                "invalid external-source detection flags")
        if b["external_pin"] is None:
            require(not b["external_active_low"] and not b["battery_on_inactive"],
                    "source flags require an external sense GPIO")
        else:
            require(type(b["external_pin"]) is int and b["external_pin"] in input_only,
                    "external sense must be dedicated input-only GPIO")
            pin(b["external_pin"], False)

    if "lcd_spi" in board:
        lcd = board["lcd_spi"]
        exact_keys(lcd, {"panel", "transport", "instance", "rate", "width", "height",
                         "x_offset", "y_offset", "madctl", "invert", "pins", "init"}, "LCD SPI")
        require(verified, "LCD requires verified routing")
        require(lcd["panel"] in ("st7789", "st7735", "ili9341", "qspi-dcs"), "unsupported LCD panel")
        quad = lcd["transport"] == "qspi"
        require(lcd["transport"] in ("spi", "qspi") and quad == (lcd["panel"] == "qspi-dcs"),
                "QSPI DCS framing requires explicit compatible panel")
        require(type(lcd["instance"]) is int and lcd["instance"] in CONTROLLERS[target]["spi"],
                "invalid LCD SPI controller")
        require(("spi", lcd["instance"]) not in controllers and
                not ("ethernet" in board and board["ethernet"]["kind"] == "w5500-spi" and
                     board["ethernet"]["instance"] == lcd["instance"]), "LCD requires dedicated SPI controller")
        require(type(lcd["rate"]) is int and 1_000_000 <= lcd["rate"] <= 40_000_000, "LCD SPI rate")
        require(all(type(lcd[k]) is int for k in ("width", "height", "x_offset", "y_offset", "madctl")),
                "invalid LCD geometry")
        maximum = 1024 if quad else (162 if lcd["panel"] == "st7735" else 320)
        require(0 < lcd["width"] <= maximum and 0 < lcd["height"] <= maximum and
                0 <= lcd["x_offset"] <= maximum-lcd["width"] and
                0 <= lcd["y_offset"] <= maximum-lcd["height"] and
                0 <= lcd["madctl"] <= 255 and not (lcd["madctl"] & ~0xe8) and
                type(lcd["invert"]) is bool, "invalid LCD orientation or window")
        exact_keys(lcd["pins"], {"sclk", "d0", "d1", "d2", "d3", "cs", "dc", "reset"}, "LCD pins")
        for signal, gpio in lcd["pins"].items():
            expected = signal not in ("d1", "d2", "d3", "dc") or (quad == (signal != "dc"))
            require((gpio is not None) == expected, "LCD pins do not match transport")
            pin(gpio, True, not expected)
        init = lcd["init"]
        require(isinstance(init, list) and len(init) <= 32 and (not quad or bool(init)),
                "QSPI panel requires explicit verified initialization")
        for step in init:
            exact_keys(step, {"command", "data", "delay_ms"}, "LCD init step")
            require(type(step["command"]) is int and 0 <= step["command"] <= 255 and
                    isinstance(step["data"], list) and len(step["data"]) <= 16 and
                    all(type(v) is int and 0 <= v <= 255 for v in step["data"]) and
                    type(step["delay_ms"]) is int and 0 <= step["delay_ms"] <= 200,
                    "invalid LCD init step")
    def scanout_timing(t, dsi):
        fields = {"width", "height", "pclk_hz", "framebuffer_limit_bytes", "hsync_pulse",
                  "hsync_back", "hsync_front", "vsync_pulse", "vsync_back", "vsync_front"}
        exact_keys(t, fields, "scanout timing")
        require(all(type(t[k]) is int for k in fields), "scanout timing must be integers")
        require(4 <= t["width"] <= (1920 if dsi else 1024) and t["width"] % 4 == 0 and
                1 <= t["height"] <= (1200 if dsi else 1024) and
                1_000_000 <= t["pclk_hz"] <= (80_000_000 if dsi else 40_000_000) and
                (not dsi or (t["pclk_hz"] >= 10_000_000 and t["pclk_hz"] % 1_000_000 == 0 and
                             240_000_000 % t["pclk_hz"] == 0)), "invalid scanout geometry or clock")
        for axis, dim, limit in (("h", "width", 2048), ("v", "height", 1536 if dsi else 1024)):
            require(1 <= t[axis+"sync_pulse"] <= 64 and 1 <= t[axis+"sync_back"] <= 255 and
                    1 <= t[axis+"sync_front"] <= 255 and
                    t[dim]+sum(t[axis+"sync_"+k] for k in ("pulse","back","front")) <= limit,
                    "invalid scanout blanking interval")
        require(dsi or t["vsync_pulse"]+t["vsync_back"] <= 256, "RGB vertical back interval exceeds register")
        require(t["width"]*t["height"]*2 <= t["framebuffer_limit_bytes"] <= 4*1024*1024,
                "scanout framebuffer exceeds board budget")
        require(any(v["psram_mb"]*1024*1024 >= t["width"]*t["height"]*2+256*1024
                    for v in board["memory_variants"]), "no suitable PSRAM memory variant for scanout")

    if "lcd_rgb" in board:
        rgb = board["lcd_rgb"]
        flags = {"hsync_idle_low","vsync_idle_low","de_idle_high","pclk_active_neg",
                 "pclk_idle_high","disp_active_low"}
        exact_keys(rgb, {"timing", "data", "pclk", "hsync", "vsync", "de", "disp"} | flags, "RGB binding")
        require(verified and all(type(rgb[k]) is bool for k in flags), "RGB requires verified routing and polarity")
        scanout_timing(rgb["timing"], False)
        require(isinstance(rgb["data"], list) and len(rgb["data"]) == 16, "RGB565 requires 16 output pins")
        for gpio in rgb["data"]:
            pin(gpio, True)
        for signal in ("pclk","hsync","vsync","de","disp"):
            pin(rgb[signal], True, signal == "disp")
        require(rgb["disp"] is not None or not rgb["disp_active_low"], "RGB display polarity requires enable pin")

    if "lcd_dsi" in board:
        dsi = board["lcd_dsi"]
        exact_keys(dsi, {"timing","lanes","lane_mbps","reset","phy_ldo","init"}, "DSI binding")
        require(verified and target == "esp32p4", "DSI requires verified P4 routing")
        scanout_timing(dsi["timing"], True)
        require(type(dsi["lanes"]) is int and dsi["lanes"] in (1,2) and
                type(dsi["lane_mbps"]) is int and 100 <= dsi["lane_mbps"] <= 1000 and
                dsi["timing"]["pclk_hz"]//1_000_000*20 <= dsi["lanes"]*dsi["lane_mbps"],
                "DSI lane bandwidth below conservative scanout envelope")
        require(type(dsi["phy_ldo"]) is int and dsi["phy_ldo"] in (0,3),
                "DSI PHY requires verified external 2.5V or dedicated LDO3")
        pin(dsi["reset"], True)
        init = dsi["init"]
        require(isinstance(init,list) and 1 <= len(init) <= 32, "DSI requires verified DCS initialization")
        for step in init:
            exact_keys(step, {"command","data","delay_ms"}, "DSI init step")
            require(type(step["command"]) is int and 0 <= step["command"] <= 255 and
                    isinstance(step["data"],list) and len(step["data"]) <= 16 and
                    all(type(v) is int and 0 <= v <= 255 for v in step["data"]) and
                    type(step["delay_ms"]) is int and 0 <= step["delay_ms"] <= 200,
                    "invalid DSI init step")
    gpio_inputs = {d["id"] for d in board["devices"] if d["kind"] == "gpio" and
                   d["driver"] == "gpio" and d["direction"] == "input"}
    input_refs, key_codes = set(), set()
    def input_ref(ref):
        require(slug(ref) and ref in gpio_inputs and ref not in input_refs,
                "physical input requires unique verified GPIO input device")
        input_refs.add(ref)
    if "buttons" in board:
        buttons = board["buttons"]
        require(verified and isinstance(buttons,list) and 1 <= len(buttons) <= 4, "one to four verified buttons")
        for b in buttons:
            exact_keys(b, {"device","code","debounce_ms","hold_ms"}, "button")
            input_ref(b["device"])
            require(all(type(b[k]) is int for k in ("code","debounce_ms","hold_ms")) and
                    1 <= b["code"] <= 32767 and b["code"] not in key_codes and
                    5 <= b["debounce_ms"] <= 100 and (b["hold_ms"] == 0 or 300 <= b["hold_ms"] <= 5000),
                    "invalid or duplicate button code/timing")
            key_codes.add(b["code"])
    if "encoder" in board:
        enc = board["encoder"]
        exact_keys(enc, {"a","b","transitions","invert"}, "encoder")
        require(verified and type(enc["transitions"]) is int and enc["transitions"] in (2,4) and
                type(enc["invert"]) is bool, "invalid encoder configuration")
        input_ref(enc["a"])
        input_ref(enc["b"])
    touch_devices = [d for d in board["devices"] if d["driver"] in ("touch-capacitive","touch-xpt2046")]
    require(len(touch_devices) == int("touch" in board), "one explicit touch binding required")
    if touch_devices:
        t = board["touch"]
        fields = {"controller","device","width","height","x_min","x_max","y_min","y_max",
                  "swap_xy","invert_x","invert_y","pressure_min"}
        exact_keys(t, fields, "touch binding")
        require(verified and t["controller"] in ("ft6x36","gt911","xpt2046"), "invalid touch controller or routing")
        d = touch_devices[0]
        resistive = t["controller"] == "xpt2046"
        require(t["device"] == d["id"] and d["kind"] == ("spi" if resistive else "i2c") and
                d["driver"] == ("touch-xpt2046" if resistive else "touch-capacitive"), "touch device mismatch")
        require(all(type(t[k]) is int for k in ("width","height","x_min","x_max","y_min","y_max","pressure_min")) and
                all(type(t[k]) is bool for k in ("swap_xy","invert_x","invert_y")), "invalid touch calibration types")
        require(1 <= t["width"] <= 4096 and 1 <= t["height"] <= 4096 and
                0 <= t["x_min"] < t["x_max"] <= 4095 and 0 <= t["y_min"] < t["y_max"] <= 4095 and
                (1 <= t["pressure_min"] <= 4095 if resistive else t["pressure_min"] == 0),
                "invalid touch geometry, endpoints or pressure")
        require(sum(other.get("interface") == d["interface"] for other in board["devices"]) == 1,
                "touch requires a dedicated transport interface")
        if resistive:
            require(d["mode"] == 0 and not d["cs_active_high"] and 100_000 <= d["clock_hz"] <= 2_000_000 and
                    all(p is not None for p in interfaces[d["interface"]]["pins"].values()),
                    "XPT2046 requires full-duplex mode 0, active-low CS, 100kHz-2MHz")
        else:
            require(d["address"] in ((0x38,) if t["controller"] == "ft6x36" else (0x14,0x5d)),
                    "invalid capacitive controller address")
    oleds = [d for d in board["devices"] if d["driver"] == "oled-ssd1306"]
    require(len(oleds) <= 1, "one SSD1306 display binding is supported")
    if oleds:
        oled = oleds[0]
        require(oled["kind"] == "i2c" and oled["address"] in (0x3c, 0x3d),
                "SSD1306 requires I2C address 0x3c or 0x3d")
        require(sum(d.get("interface") == oled["interface"] for d in board["devices"]) == 1,
                "SSD1306 requires a dedicated I2C interface")
    for interface in sdspi_interfaces | sdmmc_interfaces:
        require(sum(d.get("interface") == interface for d in board["devices"]) == 1,
                "SD storage requires an exclusive interface")


def generate_bindings(selection):
    """C initializer fragment. Empty arrays are never emitted."""
    interfaces = sorted(selection.get("interfaces", []), key=lambda x: x["id"])
    devices = sorted(selection.get("devices", []), key=lambda x: x["id"])
    index = {entry["id"]: n for n, entry in enumerate(interfaces)}
    masks = {kind: 0 for kind in ("i2c", "spi", "uart", "sdmmc")}
    for entry in interfaces:
        masks[entry["kind"]] |= 1 << entry["instance"]
    lines = ["#pragma once", "/* Generated immutable binding metadata, never hardware init. */",
             f"#define EG_BOARD_INTERFACE_COUNT {len(interfaces)}",
             f"#define EG_BOARD_DEVICE_COUNT {len(devices)}",
             f"#define EG_BOARD_INPUT_ONLY_MASK UINT64_C(0x{sum(1 << n for n in selection.get('input_only_pins', [])):x})"]
    for kind, mask in masks.items():
        lines.append(f"#define EG_BOARD_{kind.upper()}_MASK UINT16_C(0x{mask:x})")
    eth = selection.get("ethernet")
    lines.append(f"#define EG_BOARD_HAS_ETHERNET {int(eth is not None)}")
    if eth:
        rmii = eth["kind"] == "ip101-rmii"
        kind = "EG_BOARD_ETH_IP101" if rmii else "EG_BOARD_ETH_W5500"
        member = "rmii" if rmii else "spi"
        fields = ", ".join(f".{k} = {v if v is not None else 'EG_BOARD_NO_PIN'}" for k, v in sorted(eth["pins"].items()))
        extra = f".phy_address = {eth['phy_address']}" if rmii else f".instance = {eth['instance']}, .rate = {eth['rate']}"
        lines.append(f"static const eg_board_ethernet_t board_ethernet = {{.kind = {kind}, {extra}, .pins.{member} = {{{fields}}}}};")
    battery = selection.get("battery_adc")
    lines.append(f"#define EG_BOARD_HAS_BATTERY_ADC {int(battery is not None)}")
    if battery:
        fields = ", ".join(f".{k} = {int(v) if v is not None else 'EG_BOARD_NO_PIN'}"
                           for k, v in sorted(battery.items()))
        lines.append(f"static const eg_board_battery_adc_t board_battery_adc = {{{fields}}};")
    lcd = selection.get("lcd_spi")
    lines.append(f"#define EG_BOARD_HAS_LCD_SPI {int(lcd is not None)}")
    if lcd:
        if lcd["init"]:
            lines.append("static const eg_board_lcd_init_t board_lcd_init[] = {")
            for step in lcd["init"]:
                data = ", ".join(str(v) for v in step["data"]) or "0"
                lines.append(f"    {{.command={step['command']}, .length={len(step['data'])}, "
                             f".delay_ms={step['delay_ms']}, .data={{{data}}}}},")
            lines.append("};")
        fields = ", ".join(f".{k} = {v if v is not None else 'EG_BOARD_NO_PIN'}"
                           for k, v in sorted(lcd["pins"].items()))
        params = ", ".join(f".{k} = {int(lcd[k])}" for k in ("instance", "rate", "width", "height", "x_offset", "y_offset", "madctl", "invert"))
        panel = lcd["panel"].upper().replace("-", "_")
        init_ptr = "board_lcd_init" if lcd["init"] else "NULL"
        lines.append(f"static const eg_board_lcd_spi_t board_lcd_spi = {{.panel=EG_BOARD_LCD_{panel}, "
                     f".quad={int(lcd['transport']=='qspi')}, {params}, .pins={{{fields}}}, "
                     f".init={init_ptr}, .init_count={len(lcd['init'])}}};")
    def scanout_fields(t):
        return ", ".join(f".{k}={v}" for k,v in sorted(t.items()))
    rgb = selection.get("lcd_rgb")
    lines.append(f"#define EG_BOARD_HAS_LCD_RGB {int(rgb is not None)}")
    if rgb:
        fields = ", ".join(f".{k}={int(v) if v is not None else 'EG_BOARD_NO_PIN'}"
                           for k,v in sorted(rgb.items()) if k not in ("timing","data"))
        data = ", ".join(str(v) for v in rgb["data"])
        lines.append(f"static const eg_board_lcd_rgb_t board_lcd_rgb = {{.timing={{{scanout_fields(rgb['timing'])}}}, "
                     f".data={{{data}}}, {fields}}};")
    dsi = selection.get("lcd_dsi")
    lines.append(f"#define EG_BOARD_HAS_LCD_DSI {int(dsi is not None)}")
    if dsi:
        lines.append("static const eg_board_lcd_init_t board_dsi_init[] = {")
        for step in dsi["init"]:
            data = ", ".join(str(v) for v in step["data"]) or "0"
            lines.append(f"    {{.command={step['command']}, .length={len(step['data'])}, "
                         f".delay_ms={step['delay_ms']}, .data={{{data}}}}},")
        lines.append("};")
        fields = ", ".join(f".{k}={dsi[k]}" for k in ("lanes","lane_mbps","reset","phy_ldo"))
        lines.append(f"static const eg_board_lcd_dsi_t board_lcd_dsi = {{.timing={{{scanout_fields(dsi['timing'])}}}, "
                     f"{fields}, .init=board_dsi_init, .init_count={len(dsi['init'])}}};")
    touch = selection.get("touch")
    lines.append(f"#define EG_BOARD_HAS_TOUCH {int(touch is not None)}")
    if touch:
        fields = ", ".join(f".{k}={int(v)}" for k,v in sorted(touch.items()) if k not in ("controller","device"))
        lines.append(f'static const eg_board_touch_t board_touch = {{.device="{touch["device"]}", '
                     f'.controller=EG_BOARD_TOUCH_{touch["controller"].upper()}, {fields}}};')
    buttons = selection.get("buttons",[])
    lines.append(f"#define EG_BOARD_BUTTON_COUNT {len(buttons)}")
    if buttons:
        lines.append("static const eg_board_button_t board_buttons[] = {")
        for b in buttons:
            lines.append(f'    {{.device="{b["device"]}", .code={b["code"]}, .debounce_ms={b["debounce_ms"]}, .hold_ms={b["hold_ms"]}}},')
        lines.append("};")
    enc = selection.get("encoder")
    lines.append(f"#define EG_BOARD_HAS_ENCODER {int(enc is not None)}")
    if enc:
        lines.append(f'static const eg_board_encoder_t board_encoder = {{.a="{enc["a"]}", .b="{enc["b"]}", '
                     f'.transitions={enc["transitions"]}, .invert={int(enc["invert"])}}};')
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
                if entry["driver"] == "pwm-native":
                    fields += f', .native_slot = {entry["pwm_slot"]}, .native_setting = {entry["frequency_hz"]}'
                elif entry["driver"] == "pulse-native":
                    fields += f', .native_setting = {entry["window_ms"]}'
            elif kind == "i2c":
                fields = f'.address = {entry["address"]}'
                if entry["driver"] == "sensor-ina219":
                    fields += f', .shunt_milliohms = {entry["shunt_milliohms"]}'
                elif entry["driver"] == "gpio-mcp23017":
                    fields += (f', .expander = {{.inputs = {entry["input_mask"]}, '
                               f'.outputs = {entry["output_mask"]}, .initial = {entry["initial_mask"]}}}')
            elif kind == "spi":
                fields = (f'.cs = {entry["cs"]}, .clock_hz = {entry["clock_hz"]}, '
                          f'.mode = {entry["mode"]}, .cs_active_high = {int(entry["cs_active_high"])}')
            prefix = (f'    {{.id = "{entry["id"]}", .driver = "{entry["driver"]}", '
                      f'.kind = {KIND[kind]}, .interface_index = {n}')
            lines.append(prefix + (", .peripheral = true" if entry.get("peripheral") else "") +
                         (f", .config.{kind} = {{{fields}}}" if fields else "") + "},")
        lines.append("};")
    return "\n".join(lines) + "\n"
