#pragma once
#include "eg_peripherals.h"
#include "eg_uart.h"
#include "eg_utc.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_GNSS_LINE_BYTES 96u
#define EG_GNSS_POLL_MAX_GAP_US UINT64_C(250000)
#define EG_GNSS_MAX_AGE_US UINT64_C(2000000)
enum { EG_GNSS_SPEED=1, EG_GNSS_HEADING=2, EG_GNSS_ALTITUDE=4, EG_GNSS_SATELLITES=8 };
/* A coherent RMC position/time plus optional matching GGA metadata.
 * sampled_us is monotonic receipt time, NOT time of satellite measurement.
 * Zero is valid when the corresponding availability flag is present. */
typedef struct {
    uint64_t sampled_us;
    eg_utc_t utc;
    int32_t latitude_e7,longitude_e7,altitude_mm,speed_mmps,heading_mdeg;
    uint8_t available,satellites,quality;
    bool valid;
} eg_gnss_fix_t;
typedef struct {
    uint64_t received_us;
    uint32_t time_ms;
    int32_t latitude_e7,longitude_e7,altitude_mm;
    uint8_t satellites,quality,available;
    bool valid;
} eg_gnss_gga_t;
typedef struct {
    eg_uart_t uart;
    eg_resources_t *resources;
    eg_gnss_fix_t fix;
    eg_gnss_gga_t gga;
    uint64_t last_poll;
    char line[EG_GNSS_LINE_BYTES];
    uint8_t length;
    bool polled,draining;
} eg_gnss_t;
/* RX only. Start/stop claims/releases the native UART; receiver supply is
 * board-managed, not switched by this provider. Poll at least every 250 ms
 * and often enough to avoid the native 256-byte ring filling. */
esp_err_t eg_gnss_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_gnss_poll(eg_gnss_t *s,uint64_t now);
esp_err_t eg_gnss_snapshot(const eg_gnss_t *s,uint64_t now,eg_gnss_fix_t *out);
esp_err_t eg_gnss_close(void *context);
#define EG_GNSS_PROVIDER {.driver="gnss-nmea",.kind=EG_BOARD_UART,.open=eg_gnss_open,.close=eg_gnss_close}
#ifdef __cplusplus
}
#endif
