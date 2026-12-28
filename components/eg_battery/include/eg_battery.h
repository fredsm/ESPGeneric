#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Zero always means unknown. Voltage zero is not a valid reading. */
typedef enum { EG_SOURCE_UNKNOWN, EG_SOURCE_BATTERY, EG_SOURCE_EXTERNAL } eg_source_t;
typedef enum { EG_BATTERY_PRESENCE_UNKNOWN, EG_BATTERY_ABSENT, EG_BATTERY_PRESENT } eg_battery_presence_t;
typedef enum { EG_CHARGE_UNKNOWN, EG_CHARGE_IDLE, EG_CHARGE_CHARGING, EG_CHARGE_FULL } eg_charge_t;
typedef enum { EG_BATTERY_LEVEL_UNKNOWN, EG_BATTERY_NORMAL, EG_BATTERY_LOW, EG_BATTERY_CRITICAL } eg_battery_level_t;

typedef struct {
    uint16_t millivolts;
    uint8_t source, presence, charge;
} eg_battery_sample_t;

/* Single immutable provider/boot. Read may partially acquire native resources;
 * cleanup is mandatory after every attempt (even a read failure). Both are
 * synchronous, bounded owner-task operations; cleanup success means quiescent.
 * Thresholds describe the board's battery voltage, not a charge percentage.
 * Both zero disable classification; otherwise 0 < critical < low. */
typedef struct {
    esp_err_t (*read)(void *context, eg_battery_sample_t *out);
    esp_err_t (*cleanup)(void *context);
    void *context;
    uint16_t low_mv, critical_mv;
} eg_battery_provider_t;

typedef struct {
    uint64_t sampled_us, age_us;
    eg_battery_sample_t sample;
    esp_err_t error, cleanup_error;
    uint8_t level;
    bool available, valid, cleanup_pending;
} eg_battery_status_t;

typedef struct {
    const eg_battery_provider_t *provider;
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    uint64_t sampled_us;
    eg_battery_sample_t sample;
    esp_err_t error, cleanup_error;
    bool initialized, running, busy, valid, cleanup_pending;
} eg_battery_t;

/* Optional provider; NULL is valid and never touches hardware. No timers,
 * automatic refresh, charger control, profile changes or settings writes.
 * All calls owner-task only, read-only status allowed during event dispatch. */
esp_err_t eg_battery_init(eg_battery_t *m, const eg_battery_provider_t *provider,
                         eg_capabilities_t *caps, eg_event_bus_t *events);
esp_err_t eg_battery_refresh(eg_battery_t *m);
esp_err_t eg_battery_status(const eg_battery_t *m, eg_battery_status_t *out);
/* Failed cleanup blocks refresh and sleep until explicit successful retry. */
esp_err_t eg_battery_cleanup(eg_battery_t *m);
bool eg_battery_sleep_quiescent(const eg_battery_t *m);
esp_err_t eg_battery_shutdown(eg_battery_t *m);

#ifdef __cplusplus
}
#endif
