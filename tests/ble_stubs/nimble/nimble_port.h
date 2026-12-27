#pragma once
#include "esp_err.h"
#include <stdint.h>
#define NIMBLE_HS_STACK_SIZE 4096
#define NIMBLE_CORE 0
#define BLE_NPL_TIME_FOREVER UINT32_MAX
struct ble_npl_event {void (*fn)(struct ble_npl_event *);};
struct ble_npl_eventq {struct ble_npl_event *event;};
esp_err_t nimble_port_init(void);
esp_err_t nimble_port_deinit(void);
struct ble_npl_eventq *nimble_port_get_dflt_eventq(void);
struct ble_npl_event *ble_npl_eventq_get(struct ble_npl_eventq *q,uint32_t wait);
void ble_npl_eventq_put(struct ble_npl_eventq *q,struct ble_npl_event *e);
void ble_npl_event_init(struct ble_npl_event *e,void (*fn)(struct ble_npl_event *),void *arg);
void ble_npl_event_deinit(struct ble_npl_event *e);
void ble_npl_event_run(struct ble_npl_event *e);
