"""Offline release checks for Guition products, including wrong-family images."""
import hashlib
import struct
import unittest

from tools.board_profiles import ProfileError
from tools.verify_guition import CASES, check_header, check_image, check_sdk


def sdk(low, high, ram=False, ota=False):
    table = "partitions.ota.csv" if ota else "partitions.csv"
    lines = ['IDF_TARGET="esp32p4"', 'ESPTOOLPY_FLASHSIZE="16MB"', 'ESPTOOLPY_FLASHMODE="dio"',
             'ESP_CONSOLE_USB_SERIAL_JTAG=y', f'ESP32P4_REV_MIN_FULL={low}',
             f'ESP32P4_REV_MAX_FULL={high}', f'PARTITION_TABLE_CUSTOM_FILENAME="{table}"']
    if ram:
        lines.extend(['SPIRAM=y', 'SPIRAM_MODE_HEX=y', 'SPIRAM_BOOT_INIT=y',
                      'SPIRAM_MEMTEST=y', 'SPIRAM_SPEED_80M=y'])
    if ota:
        lines.append('BOOTLOADER_APP_ROLLBACK_ENABLE=y')
    return ''.join(f'CONFIG_{line}\n' for line in lines)


class GuitionReleaseTests(unittest.TestCase):
    def test_mismatched_elf_or_corrupt_image(self):
        case = 'guition-bringup-rev3'
        payload = bytearray(256)
        payload[:4] = bytes((0xe9, 8, 2, 0x4f))
        struct.pack_into('<HBHH', payload, 12, 18, 0, 300, 399)
        payload[23] = 1
        payload[32:36] = bytes.fromhex('3254cdab')
        payload[176:208] = hashlib.sha256(b'current ELF').digest()
        image = payload + hashlib.sha256(payload).digest()
        check_image(image, case, hashlib.sha256(b'current ELF').hexdigest())
        with self.assertRaises(ProfileError):
            check_image(image, case, hashlib.sha256(b'other ELF').hexdigest())
        image[240] ^= 1
        with self.assertRaises(ProfileError):
            check_image(image, case)

    def test_header_rejects_wrong_family_chip_and_flash(self):
        header = bytearray(24)
        header[:4] = bytes((0xe9, 8, 2, 0x4f))
        for case in CASES:
            early = case == 'guition-bringup-rev0-1'
            struct.pack_into('<HBHH', header, 12, 18, 0, 1 if early else 300, 199 if early else 399)
            check_header(header, case)
            for offset in (0, 2, 3, 12, 15, 16, 17, 18):
                bad = header.copy()
                bad[offset] ^= 1
                with self.subTest(case=case, offset=offset), self.assertRaises(ProfileError):
                    check_header(bad, case)
            with self.assertRaises(ProfileError):
                check_header(header[:-1], case)

    def test_sdk_profiles_are_mutually_exclusive(self):
        configs = {'guition-bringup-rev0-1': sdk(1, 199),
                   'guition-bringup-rev3': sdk(300, 399),
                   'guition-psram-rev3': sdk(300, 399, True),
                   'guition-services-rev3': sdk(300, 399, True, True)}
        for case in CASES:
            for source, text in configs.items():
                with self.subTest(case=case, source=source):
                    if case == source:
                        check_sdk(text, case)
                    else:
                        with self.assertRaises(ProfileError):
                            check_sdk(text, case)

    def test_services_requires_console_memory_test_and_rollback(self):
        config = sdk(300, 399, True, True)
        for key in ('ESP_CONSOLE_USB_SERIAL_JTAG', 'SPIRAM_MEMTEST', 'SPIRAM_BOOT_INIT',
                    'SPIRAM_MODE_HEX', 'SPIRAM_SPEED_80M', 'BOOTLOADER_APP_ROLLBACK_ENABLE'):
            with self.subTest(key=key), self.assertRaises(ProfileError):
                check_sdk(config.replace(key + '=y', key + '=n'), 'guition-services-rev3')
