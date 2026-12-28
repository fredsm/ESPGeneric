#pragma once
#include "esp_err.h"
typedef struct adc_unit *adc_oneshot_unit_handle_t;
typedef struct adc_cal *adc_cali_handle_t;
typedef enum { ADC_UNIT_1, ADC_UNIT_2 } adc_unit_t;
typedef int adc_channel_t;
typedef enum { ADC_ULP_MODE_DISABLE } adc_ulp_mode_t;
typedef enum { ADC_ATTEN_DB_12 } adc_atten_t;
typedef enum { ADC_BITWIDTH_DEFAULT } adc_bitwidth_t;
typedef struct { adc_unit_t unit_id; adc_ulp_mode_t ulp_mode; } adc_oneshot_unit_init_cfg_t;
typedef struct { adc_atten_t atten; adc_bitwidth_t bitwidth; } adc_oneshot_chan_cfg_t;
esp_err_t adc_oneshot_io_to_channel(int pin, adc_unit_t *unit, adc_channel_t *channel);
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *cfg, adc_oneshot_unit_handle_t *out);
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t adc, adc_channel_t ch, const adc_oneshot_chan_cfg_t *cfg);
esp_err_t adc_oneshot_get_calibrated_result(adc_oneshot_unit_handle_t adc, adc_cali_handle_t cal, adc_channel_t ch, int *mv);
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t adc);
