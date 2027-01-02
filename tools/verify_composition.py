"""Inspect the actual ESP-IDF component list and ELF symbols (CI host only)."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import struct
import sys

from tools.board_profiles import read_json, require
from tools.build_selection import load_modules, csv, power_sleep_supported


def verify_server_isolation(built, symbols, expected):
    http = "management-http" in expected
    https = "management-https" in expected
    hosted = "wifi-hosted" in expected
    # The pinned hosted Wi-Fi dependency graph includes esp_http_server
    # even without management. Permit that graph edge only for hosted Wi-Fi,
    # but require actual server entry points to be absent from its ELF.
    require(("esp_http_server" in built) if http else
            (hosted or "esp_http_server" not in built),
            "unexpected native HTTP server dependency")
    require(("esp_https_server" in built) == https,
            "unexpected native HTTPS server dependency")
    for group, enabled in (
        ({"httpd_start", "httpd_stop", "httpd_register_uri_handler", "httpd_resp_send"}, http),
        ({"httpd_ssl_start", "httpd_ssl_stop"}, https),
    ):
        require((group <= symbols) if enabled else not (group & symbols),
                f"unexpected native server linkage: {sorted(group)}")


def verify_partitions(table, flash, flash_mb, ota=False, single=False, net_recovery=False, layout=None):
    # Pinned SDK v5.5.2 uses a 0xC00-byte partition table with a required
    # MD5 record followed by erased padding. Validate all bytes, not just
    # the prefix before the first non-entry marker.
    require(len(table) == 0xC00, "invalid partition table length")
    entries = {}
    checksum = False
    for start in range(0, len(table), 32):
        magic, typ, subtype, offset, size, label, flags = struct.unpack_from("<HBBII16sI", table, start)
        if magic != 0x50AA:
            require(table[start:start + 16] == b"\xeb\xeb" + b"\xff" * 14,
                    "missing or invalid partition checksum marker")
            require(table[start + 16:start + 32] == hashlib.md5(table[:start]).digest(),
                    "partition checksum mismatch")
            require(table[start + 32:] == b"\xff" * (len(table) - start - 32),
                    "non-erased data after partition checksum")
            checksum = True
            break
        name = label.rstrip(b"\x00").decode("ascii")
        require(name not in entries, "duplicate partition label")
        entries[name] = (typ, subtype, offset, size, flags)
    require(checksum, "partition checksum not found")
    require(entries.get("nvs") == (1, 2, 0x9000, 0x6000, 0),
            "default NVS layout changed")
    require(entries.get("phy_init") == (1, 1, 0xf000, 0x1000, 0),
            "PHY layout changed")
    if layout and not single:
        from tools.flash_layout import entries as planned
        require(layout["slot"] > 0 and layout["slot"] % 0x10000 == 0 and
                (not ota or layout["slot"] <= 0x300000) and
                (not flash or layout["data_bytes"] >= 1048576), "invalid generated slot size")
        end = 0
        for typ, _, offset, size, _ in sorted(entries.values(), key=lambda e: e[2]):
            require(size > 0 and offset >= end and size % 4096 == 0 and
                    offset % (4096 if typ else 65536) == 0, "invalid partition geometry")
            end = offset + size
        require(end == layout["end"] and entries == planned(layout) and bool(layout["alternate"]) == ota and
                bool(layout["data"]) == flash and layout["end"] <= flash_mb * 1048576,
                "generated partition layout mismatch")
        return
    labels = {"nvs", "phy_init", "factory", "eg_config"}
    if single:
        require(not ota and not flash and flash_mb >= (8 if net_recovery else 4), "incompatible single-slot layout")
        from tools.ota_profile import NET_RECOVERY_BYTES, NET_APP_OFFSET, NET_CONFIG_OFFSET, NET_DATA_OFFSET
        require(entries == {
            "nvs": (1,2,0x9000,0x6000,0), "phy_init": (1,1,0xf000,0x1000,0),
            "recovery": (0,0,0x10000,NET_RECOVERY_BYTES if net_recovery else 0x80000,0),
            "ota_0": (0,0x10,NET_APP_OFFSET if net_recovery else 0x90000,0x300000,0),
            "eg_config": (1,2,NET_CONFIG_OFFSET if net_recovery else 0x390000,0x3000,0),
            "otadata": (1,0,NET_DATA_OFFSET if net_recovery else 0x393000,0x2000,0),
        }, "invalid single-slot recovery partition layout")
        return
    if ota:
        labels = (labels - {"factory"}) | {"ota_0", "ota_1", "otadata"}
        require(entries.get("ota_0") == (0, 0x10, 0x10000, 0x100000, 0) and
                entries.get("ota_1") == (0, 0x11, 0x220000, 0x100000, 0) and
                entries.get("otadata") == (1, 0, 0x213000, 0x2000, 0) and
                0x320000 <= flash_mb * 1024 * 1024, "invalid OTA slot or metadata layout")
    if flash:
        labels.add("eg_data")
        require(entries.get("eg_data") == (1, 0x81, 0x113000, 0x100000, 0),
                "internal flash data partition missing or unexpected")
        require(0x213000 <= flash_mb * 1024 * 1024, "data partition exceeds flash")
    require(set(entries) == labels, "unexpected partition layout")
    if not ota:
        require(entries.get("factory") == (0, 0, 0x10000, 0x100000, 0),
                "factory layout changed")
    require(entries.get("eg_config") == (1, 2, 0x110000, 0x3000, 0),
            "core settings partition missing or unexpected")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--expect", default="")
    parser.add_argument("--mode", required=True)
    args = parser.parse_args()
    try:
        modules = load_modules()
        board = read_json(args.build / "generated/board/selection.json")
        selection = read_json(args.build / "generated/composition/selection.json")
        project = read_json(args.build / "project_description.json")
        expected = set(csv(args.expect))
        require(set(selection["selected"]) == expected, "unexpected resolved module selection")
        require(selection["mode"] == args.mode, "unexpected build mode")
        require(project["target"] == board["target"] == selection["target"], "target mismatch")
        require(board["fingerprint"] == selection["board_fingerprint"] and
                board["memory"]["id"] == selection["variant"], "board or memory identity mismatch")
        built = set(project["build_components"])
        require({"eg_board", "eg_platform", "eg_system", "eg_lifecycle", "eg_events",
                 "eg_resources", "eg_driver", "eg_memory", "eg_capabilities", "eg_config", "nvs_flash"} <= built,
                "missing core components")
        table = (args.build / "partition_table/partition-table.bin").read_bytes()
        flash = "storage-flash" in expected
        sdspi = "storage-sdspi" in expected
        sdmmc = "storage-sdmmc" in expected
        removable = sdspi or sdmmc
        adc = bool(expected & {"battery-adc", "adc-native"})
        scanout = bool(expected & {"lcd-rgb", "lcd-dsi"})
        if "layout" in selection:
            from tools.flash_layout import plan, verify_image
            require(selection["layout"] == plan(board["memory"]["flash_mb"], expected,
                                                selection["resources"]["flash"]), "layout plan changed")
            verify_image(selection, (args.build / "espgeneric.bin").stat().st_size)
        verify_partitions(table, flash, board["memory"]["flash_mb"], "ota" in expected, "ota-single" in expected, "firmware-recovery-https" in expected, selection.get("layout"))
        if "ota-single" in expected:
            require("app_update" in built, "missing single-slot boot selection dependency")
        if "ota" in expected:
            require("app_update" in built, "missing OTA SDK dependency")
        declared = {m["component"] for m in modules.values()}
        selected_components = {modules[ident]["component"] for ident in expected}
        require(built & declared == selected_components, "unexpected optional ESP-IDF components")
        native_storage = {"fatfs", "wear_levelling", "sdmmc",
                          "esp_driver_sdspi", "esp_driver_sdmmc"}
        # Pinned ESP-IDF fatfs has unconditional SD component dependencies.
        # Check linked provider symbols separately; do not select SD providers.
        require("spiffs" not in built, "unexpected SPIFFS dependency")
        network = "network" in expected
        ble = "ble-native" in expected
        net_components = {"esp_netif", "lwip", "esp_event"}
        require((net_components <= built) if network or ble else not (net_components & built),
                "unexpected native IP stack component membership")
        wifi = "wifi-native" in expected
        hosted = "wifi-hosted" in expected
        require(("esp_wifi" in built) == (wifi or hosted or ble), "unexpected Wi-Fi component")
        radio_deps = {"esp_hosted", "esp_wifi_remote"}
        actual_radio = {n.split("__")[-1] for n in built} & radio_deps
        require(actual_radio == (radio_deps if hosted else set()),
                "unexpected companion dependencies")
        ethernet = bool({"ethernet-native", "ethernet-spi"} & expected)
        # Wi-Fi Remote's EPPP dependency includes esp_eth and bt in the
        # IDF component graph even when their functionality is not selected.
        # Keep the stricter ELF symbol checks for actual linked providers.
        require(("esp_eth" in built) == (ethernet or hosted), "unexpected native Ethernet component")
        require(("bt" in built) == (hosted or ble), "unexpected Bluetooth dependency")
        require(("eg_storage_fat" in built) == (flash or removable), "unexpected shared FAT adapter")
        require(("eg_storage_sd_media" in built) == removable, "unexpected shared SD adapter")
        if flash or removable:
            require({"fatfs", "wear_levelling"} <= built, "missing native FAT dependencies")
            if sdspi:
                require({"sdmmc", "esp_driver_sdspi", "esp_driver_spi"} <= built,
                        "missing native SDSPI dependencies")
            if sdmmc:
                require({"sdmmc", "esp_driver_sdmmc"} <= built, "missing native SDMMC dependencies")
        else:
            require(not (built & (native_storage - ({"sdmmc", "esp_driver_sdmmc", "esp_driver_sdspi"} if hosted or adc or scanout else set()))), "unexpected native storage dependency")
        require(("esp_psram" in built) == bool(board["memory"]["psram_mb"]),
                "unexpected PSRAM component inclusion")
        compiler = Path(project["c_compiler"])
        suffix = ".exe" if compiler.suffix == ".exe" else ""
        name = compiler.stem if suffix else compiler.name
        require(name.endswith("gcc"), "unexpected compiler name")
        nm = compiler.with_name(name[:-3] + "nm" + suffix)
        output = subprocess.run([str(nm), "-g", "--defined-only",
                                 str(args.build / "espgeneric.elf")],
                                check=True, capture_output=True, text=True)
        symbols = {line.split()[-1] for line in output.stdout.splitlines() if line.split()}
        verify_server_isolation(built, symbols, expected)
        shared = {"eg_sdmmc_bind", "eg_sdmmc_transition", "eg_sdmmc_complete",
                  "__wrap_sdmmc_host_init_slot", "__wrap_sdmmc_host_deinit_slot",
                  "__wrap_sdmmc_card_init", "__wrap_sdmmc_host_do_transaction"}
        require(shared <= symbols if hosted and sdmmc else not (shared & symbols),
                "unexpected or incomplete shared SDMMC lifecycle")
        if hosted and sdmmc:
            from tools.verify_sdmmc_pair import verify_pair
            verify_pair(args.build, compiler.with_name(name[:-3] + "objdump" + suffix), symbols)
        if "ota-single" in expected:
            require({"esp_ota_set_boot_partition", "esp_ota_mark_app_valid_cancel_rollback"} <= symbols,
                    "missing single-slot boot selection")
            require(not ({"esp_ota_begin","esp_ota_write","esp_ota_end"} & symbols),
                    "single-slot application must not link native write operations")
        if "ota" in expected and "ota-activation" not in expected:
            require({"esp_ota_begin", "esp_ota_write", "esp_ota_end", "esp_ota_abort",
                     "esp_ota_get_running_partition", "esp_ota_get_boot_partition",
                     "esp_ota_get_next_update_partition", "esp_image_get_metadata"} <= symbols,
                    "missing native OTA staging operations")
            require(not ({"esp_ota_set_boot_partition", "esp_ota_resume", "esp_ota_write_with_offset",
                          "esp_ota_mark_app_valid_cancel_rollback", "esp_ota_mark_app_invalid_rollback_and_reboot"} & symbols),
                    "OTA staging must not link activation, resume or rollback operations")
        panel_console = {"web-panel", "serial-console"} <= expected
        require(("eg_ota_manage_public_status" in symbols) == ({"ota-management", "web-panel"} <= expected),
                "unexpected OTA web status linkage")
        if "ota-activation" in expected:
            require({"esp_ota_begin", "esp_ota_write", "esp_ota_end", "esp_ota_abort",
                     "esp_ota_get_running_partition", "esp_ota_get_boot_partition",
                     "esp_ota_get_next_update_partition", "esp_image_get_metadata",
                     "esp_ota_set_boot_partition", "esp_ota_get_state_partition",
                     "esp_ota_mark_app_valid_cancel_rollback", "esp_ota_mark_app_invalid_rollback",
                     "esp_ota_check_rollback_is_possible", "esp_partition_read"} <= symbols,
                    "missing native OTA activation or trial operations")
            require(not ({"esp_ota_resume", "esp_ota_write_with_offset",
                          "esp_ota_mark_app_invalid_rollback_and_reboot"} & symbols),
                    "activation must not add resume or immediate rollback reboot")
        elif "ota" in expected:
            require("esp_ota_mark_app_invalid_rollback" not in symbols,
                    "staging-only build must not link trial rejection")
        if "ota" in expected:
            require({"mbedtls_ecdsa_verify", "mbedtls_sha256_update", "esp_ota_get_partition_description"} <= symbols,
                    "missing native OTA authentication linkage")
        if {"ota-https", "firmware-update"} & expected:
            require("esp_http_client" in built and
                    {"esp_http_client_init", "esp_http_client_open", "esp_http_client_read",
                     "esp_http_client_cleanup", "esp_http_client_fetch_headers"} <= symbols,
                    "missing native HTTPS OTA download linkage")
        elif "ota" in expected and "wifi-hosted" not in expected:
            require("esp_http_client_init" not in symbols, "OTA-only build must not link HTTP client")
        require(("eg_ota_https_stream_image" in symbols) == ("firmware-sd" in expected),
                "unexpected SD firmware image stream linkage")
        panel_symbols = {"eg_panel_console_line", "eg_panel_console_wait", "eg_panel_console_close"}
        require((panel_symbols <= symbols) if panel_console else not (panel_symbols & symbols),
                "unexpected physical panel console linkage")
        require(("ledc_channel_config" in symbols) == bool(expected & {"backlight-pwm", "pwm-native"}),
                "unexpected native LEDC linkage")
        if expected & {"backlight-pwm", "pwm-native"}:
            require({"ledc_timer_config","ledc_channel_config","ledc_set_duty","ledc_update_duty","ledc_stop"} <= symbols,
                    "missing native PWM provider")
        if "power" in expected:
            require({"esp_pm_configure", "esp_pm_lock_create", "esp_pm_lock_acquire",
                     "esp_pm_lock_release", "esp_pm_lock_delete"} <= symbols,
                    "native power governor or locks missing")
            if power_sleep_supported(expected) and not board["memory"]["psram_mb"]:
                require({"esp_light_sleep_start", "esp_deep_sleep_try_to_start",
                         "esp_sleep_enable_timer_wakeup", "esp_sleep_enable_ext1_wakeup_io",
                         "esp_sleep_disable_ext1_wakeup_io", "rtc_gpio_hold_dis",
                         "rtc_gpio_deinit", "esp_timer_get_next_alarm"} <= symbols, "explicit sleep backend missing")
            else:
                require("esp_deep_sleep_try_to_start" not in symbols,
                        "unavailable explicit sleep backend retained in mixed composition")
        require(("esp_lcd" in built) == scanout, "unexpected native scanout component")
        if expected & {"display", "touch", "input"}:
            require(not {n for n in built if n.split("__")[-1] in {"esp_lcd_touch", "lvgl"}},
                    "unexpected native touch or UI component")
            require(not ({"esp_lcd_panel_draw_bitmap", "esp_lcd_new_panel_io_spi",
                          "lv_init", "esp_lcd_touch_read_data"} & symbols),
                    "unexpected native bitmap-copy, SPI LCD or touch provider")
        for driver, group in (
            ("lcd-rgb", {"esp_lcd_new_rgb_panel", "esp_lcd_rgb_panel_get_frame_buffer"}),
            ("lcd-dsi", {"esp_lcd_new_dsi_bus", "esp_lcd_new_panel_dpi",
                         "esp_lcd_new_panel_io_dbi", "esp_lcd_dpi_panel_get_frame_buffer",
                         "esp_ldo_acquire_channel"}),
        ):
            require((group <= symbols) if driver in expected else not ((group - {"esp_ldo_acquire_channel"}) & symbols),
                    "unexpected native scanout provider: "+driver)
        if scanout:
            require({"esp_lcd_panel_init", "esp_lcd_panel_del", "esp_cache_msync"} <= symbols,
                    "missing scanout lifecycle or cache writeback")
        require(("eg_input_submit_pair" in symbols) == ("input-gestures" in expected),
                "unexpected atomic gesture edge linkage")
        if expected & {"input-buttons","input-rotary"}:
            require({"gpio_config","gpio_get_level","eg_gpio_open","eg_gpio_read","eg_gpio_close"} <= symbols,
                    "physical input must reuse verified native GPIO")
        if expected & {"sensor-sht31", "sensor-bme280", "sensor-bh1750", "sensor-lis3dh", "sensor-mpu6050", "sensor-ina219", "gpio-mcp23017", "rtc-ds3231"}:
            require({"i2c_new_master_bus", "i2c_master_bus_add_device",
                     "i2c_master_transmit", "i2c_master_receive",
                     "i2c_master_transmit_receive"} <= symbols, "sensor native I2C transport missing")
        if "gnss-nmea" in expected:
            require({"uart_driver_install", "uart_read_bytes", "uart_driver_delete"} <= symbols, "GNSS native UART transport missing")
        if "onewire-native" in expected:
            require({"gpio_config", "gpio_get_level", "gpio_set_level"} <= symbols, "1-Wire native GPIO transport missing")
        if "touch-capacitive" in expected:
            require({"i2c_new_master_bus", "i2c_master_transmit_receive", "i2c_master_transmit"} <= symbols,
                    "native capacitive touch transport missing")
        if "touch-xpt2046" in expected:
            require({"spi_bus_initialize", "spi_device_queue_trans", "spi_device_get_trans_result"} <= symbols,
                    "native resistive touch transport missing")
        require(("eg_touch_transform" in symbols) == bool(expected & {"touch-capacitive","touch-xpt2046"}),
                "unexpected touch calibration linkage")
        if "lcd-spi" in expected:
            require({"spi_bus_initialize", "spi_bus_add_device", "spi_device_queue_trans",
                     "spi_device_get_trans_result"} <= symbols, "LCD native SPI transport missing")
        if "oled-ssd1306" in expected:
            require({"i2c_new_master_bus", "i2c_master_bus_add_device", "i2c_master_transmit"} <= symbols,
                    "OLED native I2C transport missing")
        adc_symbols={"adc_oneshot_new_unit", "adc_oneshot_get_calibrated_result",
                     "adc_cali_create_scheme_curve_fitting", "adc_oneshot_del_unit"}
        if adc:
            require("esp_adc" in built and adc_symbols <= symbols, "missing calibrated ADC backend")
        else:
            require("adc_oneshot_get_calibrated_result" not in symbols, "unexpected calibrated ADC sampling backend")
        require("adc_continuous_new_handle" not in symbols, "unexpected continuous ADC backend")
        pcnt_symbols = {"pcnt_new_unit", "pcnt_new_channel", "pcnt_unit_start",
                        "pcnt_unit_stop", "pcnt_unit_get_count", "pcnt_del_unit"}
        require((pcnt_symbols <= symbols) if "pulse-native" in expected else not (pcnt_symbols & symbols),
                "unexpected native pulse counter linkage")
        require({"eg_system_init", "eg_lifecycle_boot", "eg_events_dispatch",
                 "eg_resources_init", "eg_memory_snapshot", "eg_capabilities_init",
                 "eg_config_load"} <= symbols,
                "missing linked core symbols")
        net_symbols = {"esp_netif_init", "tcpip_init", "esp_event_loop_create_default"}
        require((net_symbols <= symbols) if network else not (net_symbols & symbols),
                "unexpected native network symbols")
        wifi_symbols = {"esp_wifi_init", "esp_wifi_start", "esp_wifi_connect", "esp_wifi_scan_start",
                        "esp_wifi_scan_get_ap_record", "esp_wifi_clear_ap_list"}
        require((wifi_symbols <= symbols) if wifi or hosted else not (wifi_symbols & symbols),
                "unexpected Wi-Fi provider symbols")
        hotspot = "wifi-hotspot" in expected
        require(("eg_wifi_hotspot_start" in symbols) == hotspot, "unexpected hotspot adapter")
        require(hosted or ("esp_netif_attach_wifi_ap" in symbols) == hotspot, "unexpected native AP adapter")
        require(("esp_eth_driver_install" in symbols) == ethernet, "unexpected native Ethernet symbols")
        require(("esp_eth_mac_new_w5500" in symbols) == ("ethernet-spi" in expected), "unexpected W5500 provider")
        require(("esp_eth_mac_new_esp32" in symbols) == ("ethernet-native" in expected), "unexpected EMAC provider")
        ble_symbols = {"nimble_port_init", "esp_bt_controller_init", "ble_gap_disc", "ble_gap_adv_start"}
        require((ble_symbols <= symbols) if ble else not (ble_symbols & symbols),
                "unexpected native BLE symbols")
        require("esp_bluedroid_init" not in symbols, "unexpected Bluedroid stack")
        native_groups = [
            ({"wl_mount", "f_mkfs"}, flash),
            ({"f_mount", "eg_fat_fs_ops"}, flash or removable),
            ({"sdmmc_card_init", "sdmmc_read_sectors", "sdmmc_write_sectors",
              "eg_sd_media_mount", "eg_sd_media_detach"}, removable),
            ({"sdspi_host_init", "sdspi_host_init_device"}, sdspi),
            ({"sdmmc_host_init", "sdmmc_host_init_slot", "sdmmc_host_deinit_slot",
              "sdmmc_host_get_state"}, sdmmc),
        ]
        for group, enabled in native_groups:
            if hosted and ("sdmmc_host_init" in group or "sdmmc_card_init" in group):
                if not removable:
                    require(not symbols & {"eg_sd_media_mount", "eg_sd_media_detach"}, "unexpected SD storage adapter")
                continue
            require((group <= symbols) if enabled else not (group & symbols),
                    f"unexpected native storage symbols: {sorted(group)}")
        forbidden_sd = {"esp_vfs_fat_sdmmc_mount", "esp_vfs_fat_sdspi_mount", "ff_diskio_register_sdmmc"}
        if not hosted:
            forbidden_sd.add("sdmmc_host_deinit")
        require(not (symbols & forbidden_sd),
                "unexpected linked VFS, global SDMMC deinit, or SDK SD diskio provider")
        for ident, module in modules.items():
            for symbol in module["link_symbols"]:
                enabled = (ident in expected or (hosted and ident == "wifi-native" and symbol != "eg_wifi_provider")
                           or ({"ota-console","firmware-update"} & expected and symbol == "eg_console_run_cooperative")
                           or ((panel_console or {"automation-dispatch", "serial-console"} <= expected) and symbol == "eg_console_run_cooperative"))
                require((symbol in symbols) == enabled,
                        f"unexpected ELF symbol state: {symbol}")
        print(f"Verified {args.mode}: {', '.join(sorted(expected)) or 'no optional components'}")
        return 0
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"Composition verification failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
