#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *id;
    const char *variant;
    const char *target;
    const char *psram_mode;
    uint64_t reserved_gpio_mask;
    uint64_t assignable_gpio_mask;
    uint8_t schema_version;
    uint8_t configured_flash_mb;
    uint8_t configured_psram_mb;
    bool routing_verified;
    bool native_radio;
} eg_board_info_t;

// Immutable, generated metadata; sizes are configuration, not measurements.
const eg_board_info_t *eg_board_info(void);
// Generic reference hook validates metadata only; it touches no GPIO or radio.
esp_err_t eg_board_init(void);
// Deny arbitrary pin assignment until routing and board reservations are verified.
bool eg_board_gpio_assignable(unsigned gpio);

/* IDs and records are compiled const data. Pin/instance values are native SDK
 * numbers; no pin assignment or bus initialization happens during lookup. */
#define EG_BOARD_NO_PIN UINT8_MAX
#define EG_BOARD_NO_INTERFACE UINT8_MAX
#define EG_BOARD_NO_LEVEL UINT8_MAX
typedef enum { EG_BOARD_GPIO, EG_BOARD_I2C, EG_BOARD_SPI, EG_BOARD_UART, EG_BOARD_SDMMC } eg_board_kind_t;
typedef enum { EG_BOARD_PULL_NONE, EG_BOARD_PULL_UP, EG_BOARD_PULL_DOWN } eg_board_pull_t;

typedef struct {
    const char *id;
    uint32_t rate; /* I2C/SPI/SDMMC Hz; UART baud */
    uint8_t kind, instance;
    union {
        struct { uint8_t sda, scl; } i2c;
        struct { uint8_t sclk, mosi, miso; } spi;
        struct { uint8_t tx, rx; } uart;
        /* D1â€“D3 are all absent for 1-bit or all present for 4-bit. */
        struct { uint8_t clk, cmd, d0, d1, d2, d3; } sdmmc;
    } pins;
} eg_board_interface_t;

typedef struct {
    const char *id, *driver;
    uint8_t kind, interface_index; /* GPIO uses EG_BOARD_NO_INTERFACE */
    bool peripheral; /* explicit Stage 7 catalog membership; no activation */
    union {
        struct { uint8_t pin, output, initial, pull, active_low, native_slot; uint16_t native_setting; } gpio;
        struct { uint8_t address; union {
            uint16_t shunt_milliohms;
            struct { uint16_t inputs, outputs, initial; } expander;
        }; } i2c;
        struct { uint32_t clock_hz; uint8_t cs, mode, cs_active_high; } spi;
    } config;
} eg_board_device_t;

/* Optional exclusive Ethernet routing. No hardware discovery or activation. */
typedef enum { EG_BOARD_ETH_IP101, EG_BOARD_ETH_W5500 } eg_board_eth_kind_t;
typedef struct {
    uint32_t rate;
    uint8_t kind, instance, phy_address;
    union {
        struct { uint8_t mdc, mdio, tx_en, txd0, txd1, crs_dv, rxd0, rxd1, clock, reset; } rmii;
        struct { uint8_t sclk, mosi, miso, cs, irq, reset; } spi;
    } pins;
} eg_board_ethernet_t;
const eg_board_ethernet_t *eg_board_ethernet(void);
bool eg_board_has_companion(void);
/* Verified dedicated analog sense and optional externally biased logic input.
 * Divider numerator/denominator convert calibrated pin mV to battery mV. */
typedef struct {
    uint16_t divider_num, divider_den, max_mv, low_mv, critical_mv;
    uint8_t pin, external_pin;
    bool external_active_low, battery_on_inactive;
} eg_board_battery_adc_t;
const eg_board_battery_adc_t *eg_board_battery_adc(void);

/* Dedicated SPI/QSPI panel binding; no transport activation at lookup. */
typedef enum { EG_BOARD_LCD_ST7789, EG_BOARD_LCD_ST7735, EG_BOARD_LCD_ILI9341, EG_BOARD_LCD_QSPI_DCS } eg_board_lcd_panel_t;
typedef struct { uint8_t command, length; uint16_t delay_ms; uint8_t data[16]; } eg_board_lcd_init_t;
typedef struct {
    const eg_board_lcd_init_t *init;
    uint32_t rate;
    uint16_t width, height, x_offset, y_offset;
    uint8_t panel, instance, madctl, init_count;
    bool quad, invert;
    struct { uint8_t sclk, d0, d1, d2, d3, cs, dc, reset; } pins;
} eg_board_lcd_spi_t;
const eg_board_lcd_spi_t *eg_board_lcd_spi(void);

/* Continuous native RGB565 scanout. Board limits authorize one PSRAM buffer;
 * fixed electrical timing is verified against the actual panel datasheet. */
typedef struct {
    uint32_t pclk_hz, framebuffer_limit_bytes;
    uint16_t width, height, hsync_pulse, hsync_back, hsync_front,
             vsync_pulse, vsync_back, vsync_front;
} eg_board_scanout_t;
typedef struct {
    eg_board_scanout_t timing;
    uint8_t data[16], pclk, hsync, vsync, de, disp;
    bool hsync_idle_low, vsync_idle_low, de_idle_high, pclk_active_neg,
         pclk_idle_high, disp_active_low;
} eg_board_lcd_rgb_t;
typedef struct {
    eg_board_scanout_t timing;
    const eg_board_lcd_init_t *init;
    uint16_t lane_mbps;
    uint8_t lanes, reset, phy_ldo, init_count;
} eg_board_lcd_dsi_t;
const eg_board_lcd_rgb_t *eg_board_lcd_rgb(void);
const eg_board_lcd_dsi_t *eg_board_lcd_dsi(void);

/* Explicit touch controller and inclusive raw calibration endpoints.
 * Axis swap precedes logical-axis inversion. Pressure is XPT2046 only. */
typedef enum { EG_BOARD_TOUCH_FT6X36, EG_BOARD_TOUCH_GT911, EG_BOARD_TOUCH_XPT2046 } eg_board_touch_kind_t;
typedef struct {
    const char *device;
    uint16_t width, height, x_min, x_max, y_min, y_max, pressure_min;
    uint8_t controller;
    bool swap_xy, invert_x, invert_y;
} eg_board_touch_t;
const eg_board_touch_t *eg_board_touch(void);

/* Optional cooperative physical inputs reference verified GPIO input devices. */
#define EG_BOARD_BUTTON_LIMIT 4u
typedef struct { const char *device; uint16_t code, debounce_ms, hold_ms; } eg_board_button_t;
typedef struct { const char *a, *b; uint8_t transitions; bool invert; } eg_board_encoder_t;
const eg_board_button_t *eg_board_buttons(size_t *count);
const eg_board_encoder_t *eg_board_encoder(void);

/* Legacy v1 profiles have no logical bindings or controller permission.
 * Empty tables return NULL and count zero; records remain in flash. */
const eg_board_interface_t *eg_board_interfaces(size_t *count);
const eg_board_device_t *eg_board_devices(size_t *count);
const eg_board_interface_t *eg_board_find_interface(const char *id);
const eg_board_device_t *eg_board_find_device(const char *id);
uint16_t eg_board_controller_mask(eg_board_kind_t kind);
bool eg_board_gpio_output_assignable(unsigned gpio);
/* Declared/configured hardware only; never implies compiled or ready. */
uint32_t eg_board_declared_capabilities(void);

#ifdef __cplusplus
}
#endif
