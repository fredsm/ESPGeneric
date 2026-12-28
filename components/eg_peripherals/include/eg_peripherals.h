#pragma once
#include "eg_board.h"
#include "eg_capabilities.h"
#include "eg_events.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_PERIPHERAL_LIMIT 32u
#define EG_PERIPHERAL_NO_DEADLINE UINT64_MAX
/* Stable fixed-point units. Valid zero is distinct from missing data.
 * Coordinates use signed degrees * 10^7, angles millidegrees, humidity
 * milli-percent, acceleration milligravity and light millilux. */
typedef enum {
    EG_MEASURE_NONE, EG_MEASURE_TEMPERATURE_MC, EG_MEASURE_HUMIDITY_MPCT,
    EG_MEASURE_PRESSURE_PA, EG_MEASURE_LIGHT_MLUX, EG_MEASURE_VOLTAGE_MV,
    EG_MEASURE_CURRENT_MA, EG_MEASURE_POWER_MW, EG_MEASURE_ACCEL_MG,
    EG_MEASURE_ANGULAR_MDPS, EG_MEASURE_LATITUDE_E7, EG_MEASURE_LONGITUDE_E7,
    EG_MEASURE_DISTANCE_MM, EG_MEASURE_FREQUENCY_HZ, EG_MEASURE_LEVEL,
    EG_MEASURE_SPEED_MMPS, EG_MEASURE_HEADING_MDEG, EG_MEASURE_PULSE_COUNT, EG_MEASURE_COUNT
} eg_measure_kind_t;
#define EG_MEASURE_BIT(kind) (UINT32_C(1) << (kind))

/* Acceleration and angular velocity are coherent sensor-frame XYZ vectors.
 * All other kinds retain their scalar value. Pending/failed results have
 * neither a valid scalar nor vector. No additional persistent state. */
typedef struct {
    uint64_t sampled_us, next_due_us;
    union { int32_t value; int32_t axes[3]; };
    uint8_t kind;
    bool valid, vector;
} eg_peripheral_reading_t;
static inline bool eg_measure_is_vector(eg_measure_kind_t kind)
{
    return kind==EG_MEASURE_ACCEL_MG || kind==EG_MEASURE_ANGULAR_MDPS;
}

/* Immutable provider contract. Each session supplies its own correctly
 * typed, zeroed driver context. Open/close use the existing native driver
 * and resource ownership APIs; close must unwind even a failed open.
 * All callbacks run synchronously in the owner task and may not re-enter
 * mutating manager calls. Sample either sets valid/value or a strictly
 * future deadline (conversion pending); no polling task or retained output.
 * Motion kinds set vector=true and all three axes, not a scalar value.
 * The manager stamps a valid result with the caller's monotonic time.
 * Output-only providers advertise zero measurements and no sample callback. */
typedef struct {
    const char *driver;
    uint32_t measurements;
    esp_err_t (*open)(void *context, const eg_board_device_t *device, uint8_t owner);
    esp_err_t (*sample)(void *context, eg_measure_kind_t kind, uint64_t now,
                        eg_peripheral_reading_t *out);
    esp_err_t (*close)(void *context);
    uint8_t kind; /* matching board binding kind */
} eg_peripheral_provider_t;

typedef enum {
    EG_PERIPHERAL_UNAVAILABLE, EG_PERIPHERAL_NOT_CONFIGURED,
    EG_PERIPHERAL_UNSUPPORTED, EG_PERIPHERAL_MISSING_PROVIDER,
    EG_PERIPHERAL_IDLE, EG_PERIPHERAL_ACTIVE, EG_PERIPHERAL_QUARANTINED
} eg_peripheral_availability_t;

typedef struct {
    const eg_peripheral_provider_t *providers;
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    uint32_t occupied, quarantined;
    uint8_t provider_count;
    bool initialized, busy;
} eg_peripherals_t;

/* Caller-owned session, initially zeroed; never copy or move a live handle.
 * On successful close it is zeroed and reusable. Failed cleanup retains
 * identity and the device reservation until reboot/explicit future recovery. */
typedef struct eg_peripheral_session {
    struct eg_peripheral_session *self;
    eg_peripherals_t *manager;
    const eg_peripheral_provider_t *provider;
    void *context;
    esp_err_t cleanup_error;
    uint8_t index, owner;
} eg_peripheral_session_t;

/* Borrow immutable providers and existing board records. No registration,
 * hardware activation, copied catalog, heap, task or automatic probing.
 * All mutations belong to one task and are forbidden in event dispatch. */
esp_err_t eg_peripherals_init(eg_peripherals_t *m, const eg_peripheral_provider_t *providers,
                              size_t count, eg_capabilities_t *caps, eg_event_bus_t *events);
size_t eg_peripherals_count(const eg_peripherals_t *m);
const eg_board_device_t *eg_peripherals_at(const eg_peripherals_t *m, size_t index);
const eg_board_device_t *eg_peripherals_find(const eg_peripherals_t *m, const char *id);
eg_peripheral_availability_t eg_peripherals_availability(const eg_peripherals_t *m, const char *id);
esp_err_t eg_peripheral_open(eg_peripherals_t *m, eg_peripheral_session_t *s,
                             const char *id, uint8_t owner, void *context);
esp_err_t eg_peripheral_read(eg_peripheral_session_t *s, eg_measure_kind_t kind,
                             uint64_t now, eg_peripheral_reading_t *out);
esp_err_t eg_peripheral_close(eg_peripheral_session_t *s);
bool eg_peripherals_quiescent(const eg_peripherals_t *m);
/* Refuse shutdown while any live or quarantined session exists. */
esp_err_t eg_peripherals_shutdown(eg_peripherals_t *m);

#ifdef __cplusplus
}
#endif
