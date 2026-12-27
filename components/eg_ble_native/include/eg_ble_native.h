#pragma once
#include "eg_connectivity.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif
#define EG_BLE_ADV_LIMIT 31
#define EG_BLE_SCAN_LIMIT 16
#define EG_BLE_MAILBOX_LIMIT 4
typedef enum { EG_BLE_STOPPED, EG_BLE_STARTING, EG_BLE_READY, EG_BLE_QUARANTINED } eg_ble_state_t;
typedef enum { EG_BLE_NONE, EG_BLE_SCAN, EG_BLE_ADVERTISE } eg_ble_op_t;
typedef struct {
    uint8_t address[6], address_type, event_type, length;
    int8_t rssi;
    uint8_t data[EG_BLE_ADV_LIMIT];
} eg_ble_report_t;
typedef struct {
    esp_err_t error, cleanup_error, operation_error;
    int32_t native_error;
    uint16_t seen, dropped;
    uint8_t state, operation, stored;
} eg_ble_status_t;
typedef struct {
    eg_conn_provider_t provider;
    eg_connectivity_t *connections;
    eg_capabilities_t *caps;
    TaskHandle_t owner;
    portMUX_TYPE lock;
    eg_ble_report_t *output; /* owner pump only; never dereferenced by SDK callbacks */
    eg_ble_report_t mailbox[EG_BLE_MAILBOX_LIMIT];
    eg_ble_status_t status;
    int64_t deadline;
    uint32_t generation, sequence, token;
    uint8_t head, count, capacity, operation_owner;
    bool initialized, init_attempted, native_initialized, task_started, exited,
         accepting, synced, fault, finished, stop_done;
    int32_t stop_result;
} eg_ble_t;

/* Exactly one native host context; registration does not activate hardware.
 * All public operations run on the persistent runtime owner task. */
const eg_conn_provider_t *eg_ble_provider(eg_ble_t *b, eg_connectivity_t *connections,
                                         eg_capabilities_t *caps);
/* Passive, duplicate-filtered scan; 100..30000ms, one operation at a time.
 * Caller buffer must remain valid until completion/cancel or lease release.
 * The pump checks the lease before copying; callbacks only use a four-slot
 * mailbox. Seen/drop counts are saturating, not total air traffic. */
esp_err_t eg_ble_scan_begin(eg_ble_t *b,unsigned owner,eg_ble_report_t *out,size_t capacity,
                            uint32_t duration_ms);
/* Legacy non-connectable, non-scannable advertising, validated AD bytes,
 * 100..30000ms, fixed 250..300ms interval. No GATT or pairing. */
esp_err_t eg_ble_advertise(eg_ble_t *b,unsigned owner,const uint8_t *data,size_t size,
                           uint32_t duration_ms);
esp_err_t eg_ble_cancel(eg_ble_t *b,unsigned owner);
/* Call regularly while active, with wait=0 when pumping other providers.
 * Uses the existing reserved task notification; no application timers. */
esp_err_t eg_ble_pump(eg_ble_t *b,TickType_t wait);
esp_err_t eg_ble_status(eg_ble_t *b,eg_ble_status_t *out);
#ifdef __cplusplus
}
#endif
