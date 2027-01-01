# Stage 1 reference hardware (1S–1U)

These are deliberately limited, schematic-reviewed profiles for exact Espressif board revisions. They describe header routing and a small set of logical bindings, not automatically detected devices or a complete BSP. **No physical flash, electrical measurement, or hardware test has been performed by CI.** Select the exact board and confirm the installed module/SoC revision and actual wiring before flashing or attaching equipment. Both profiles declare 16 MiB flash. [Firmware configurations](stage-13c-f.md) default to DIO flash access and PSRAM disabled. The generic profiles and their default-deny policies are unchanged.

## ESP32-S3-DevKitC-1 v1.1 N16R8

ID: `esp32-s3-devkitc-1-v1-1-n16r8`. The exact WROOM-1 N16R8 option has 16 MiB quad SPI flash and 8 MiB octal PSRAM. Select `devkitc-s3-psram` to enable PSRAM or `devkitc-s3-minimal` to leave it disabled. No other module SKU or board revision is implied. The addressable RGB LED on GPIO38 is **reserved**, not a basic GPIO LED; the BOOT button and console/USB/JTAG/flash/PSRAM/strapping pins are also reserved.

| Logical binding | Native controller | Signals (GPIO number) |
|---|---|---|
| header-input | — | 4 (input only; no pull) |
| header-i2c | I2C0 | SDA 8, SCL 9; 100 kHz |
| header-spi / header-spi-slot | SPI2 (native index 1) | SCLK 12, MOSI 11, MISO 13, CS 10; mode 0, 1 MHz, active-low CS |
| header-uart / header-uart-slot | UART1 | TX 17, RX 18; 115200, 8N1 |

All listed signals are exposed on J1. No I2C device is claimed for this bare development board; a verified expansion profile must declare the attached peripheral's actual address before communicating. The SPI and UART slots are proposed header wiring contracts for externally connected devices, not fitted hardware. Do not connect an arbitrary device without validating its interface requirements.

Source: [v1.1 user guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html), [schematic, sheet 2](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20221130.pdf), [module datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf).

## ESP32-P4-Function-EV-Board v1.5.2

ID: `esp32-p4-function-ev-board-v1-5-2`. This is the non-P4X board revision described in the official v1.5.2 guide, not a blanket P4 chip-revision guarantee. The guide specifies 16 MiB flash. PSRAM is unknown. Verify the specific SoC revision and installed capacity before enabling PSRAM in firmware. The ESP32-C6 companion radio, LCD, camera, SD, audio stream and amplifier remain undeclared as providers. The optional IP101 Ethernet binding is declared; no hardware starts at boot. Native radio is false. The UART0 default console remains on its reserved pins (J1 GPIO37/38); use the documented USB Serial/JTAG port for flashing, and verify the actual console path.

| Logical binding | Native controller | Signals (GPIO number) |
|---|---|---|
| header-input | — | 6 (input only; no pull) |
| board-i2c / audio-codec-control | I2C0 | SDA 7, SCL 8; 100 kHz; ES8311 7-bit address 0x18 |
| header-spi / header-spi-slot | SPI2 (native index 1) | SCLK 20, MOSI 21, MISO 22, CS 23; mode 0, 1 MHz, active-low CS |
| header-uart / header-uart-slot | UART2 | TX 32, RX 33; 115200, 8N1 |

The schematic (sheets 2–4) routes the I2C signals to the fitted ES8311 (CE pulled low) and optional display/camera control connections. This is shared board wiring, **not** an audio driver. No register access, scan, codec setup or audio amplification occurs at boot. Confirm suitable I2C pull-ups; do not attach another device at a conflicting address. GPIO6 and the SPI/UART signals are J1 header connections only; the external slots do not imply fitted devices. The dedicated Ethernet record declares RMII external reference clock GPIO50, MDC 31, MDIO 52, TX_EN 49, TXD0/1 34/35, CRS_DV 28, RXD0/1 29/30 and reset 51; IP101 PHY address 1. These pins are board-owned signals, not header expansion slots. All other pins are reserved, including JTAG alternatives, boot straps, display reset/backlight, USB, debug, SD, companion and audio-control signals not explicitly listed.

Source: [v1.5.2 user guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32p4/esp32-p4-function-ev-board/user_guide.html), [v1.5.2 schematic](https://dl.espressif.com/dl/schematics/esp32-p4-function-ev-board-schematics_v1.52.pdf), [ES8311 datasheet, I2C control](https://dl.espressif.com/dl/schematics/Audio_ES8311.pdf).

## Usage and qualification

An assignable pin means the documented routing was reviewed for this specific profile; it is not a measured electrical guarantee. All unused GPIOs are denied rather than exposed opportunistically. Input-only policy restricts the defined input/MISO/RX pins even if the silicon can drive them. The profiles declare no mandatory driver: minimal output has only immutable metadata. An explicit, compile-only integration build is:

```sh
python tools/build.py --board esp32-s3-devkitc-1-v1-1-n16r8 --driver gpio,i2c,spi,uart --feature diagnostics
python tools/build.py --board esp32-p4-function-ev-board-v1-5-2 --driver gpio,i2c,spi,uart --feature diagnostics
```

Selecting drivers does not open any hardware. No new boot manager, task, handle, DMA, or application heap allocation is introduced. Diagnostic output (if selected) lists declared interface/device names and the capability registry reports silicon, board, compiled, and ready masks separately. GPIO is hardware bit 14; bits 11–13 retain their existing software meanings. A header declaration or populated device never implies readiness, and all hardware transports remain not ready until an owner explicitly starts them. Verify actual supply voltage, pull-up values, CS idle bias, peripheral wiring and baud/clock on the matching physical board before any explicit operation. For header inputs without a pull, connect a valid external signal before reading. Flashing is not part of this stage.
