#pragma once
#include <stdint.h>
#define BLE_HS_EALREADY 2
#define BLE_HS_ETIMEOUT 13
#define BLE_OWN_ADDR_RANDOM 1
#define BLE_GAP_CONN_MODE_NON 0
#define BLE_GAP_DISC_MODE_NON 0
#define BLE_GAP_EVENT_DISC 1
#define BLE_GAP_EVENT_DISC_COMPLETE 2
#define BLE_GAP_EVENT_ADV_COMPLETE 3
typedef struct {uint8_t type,val[6];} ble_addr_t;
struct ble_gap_disc_desc {ble_addr_t addr;uint8_t event_type,length_data;int8_t rssi;const uint8_t *data;};
struct ble_gap_event {int type;union {struct ble_gap_disc_desc disc;struct {int reason;} disc_complete,adv_complete;};};
struct ble_gap_disc_params {uint16_t itvl,window;uint8_t passive,filter_duplicates;};
struct ble_gap_adv_params {uint8_t conn_mode,disc_mode;uint16_t itvl_min,itvl_max;};
typedef int ble_gap_event_fn(struct ble_gap_event *,void *);
extern struct mock_hs_cfg {void(*sync_cb)(void);void(*reset_cb)(int);} ble_hs_cfg;
int ble_gap_disc(uint8_t addr,int32_t ms,const struct ble_gap_disc_params *p,ble_gap_event_fn *fn,void *arg);
int ble_gap_disc_cancel(void);
int ble_gap_adv_set_data(const uint8_t *data,int len);
int ble_gap_adv_start(uint8_t addr,const ble_addr_t *direct,int32_t ms,const struct ble_gap_adv_params *p,ble_gap_event_fn *fn,void *arg);
int ble_gap_adv_stop(void);
