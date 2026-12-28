#include "eg_battery_adc.h"
#include "eg_board.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"

typedef struct {
    const eg_board_battery_adc_t *board;
    eg_resources_t *resources;
    adc_oneshot_unit_handle_t adc;
    adc_cali_handle_t cali;
    uint8_t owner;
    bool claimed, analog_configured, source_configured;
} adc_context_t;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(adc_context_t)<=24, "battery ADC context must remain compact");
#endif
static adc_context_t ctx;
static eg_battery_provider_t provider;

static size_t keys(const adc_context_t *c, eg_resource_key_t *k)
{
    k[0]=(eg_resource_key_t){EG_RESOURCE_GPIO,c->board->pin};
    k[1]=(eg_resource_key_t){EG_RESOURCE_ADC,0};
    if (c->board->external_pin==EG_BOARD_NO_PIN) return 2;
    k[2]=(eg_resource_key_t){EG_RESOURCE_GPIO,c->board->external_pin};
    return 3;
}

/* Dedicated board inputs only. Disable digital input between samples; no pull or IRQ. */
static esp_err_t pin_mode(unsigned pin, gpio_mode_t mode)
{
    const gpio_config_t cfg={.pin_bit_mask=UINT64_C(1)<<pin,.mode=mode,
        .pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,
        .intr_type=GPIO_INTR_DISABLE};
    return gpio_config(&cfg);
}

static esp_err_t sample(void *context, eg_battery_sample_t *out)
{
    adc_context_t *c=context;
    const eg_board_battery_adc_t *b=c->board;
    if (c->claimed || c->adc || c->cali) return ESP_ERR_INVALID_STATE;
    adc_unit_t unit;
    adc_channel_t channel;
    esp_err_t err=adc_oneshot_io_to_channel(b->pin,&unit,&channel);
    if (err) return err;
    if (unit!=ADC_UNIT_1) return ESP_ERR_NOT_SUPPORTED;
    eg_resource_key_t k[3];
    size_t n=keys(c,k);
    for (size_t i=0;i<n;++i)
        if (eg_resources_owner(c->resources,k[i])!=EG_RESOURCE_NO_OWNER)
            return ESP_ERR_INVALID_STATE;
    if (!eg_resources_claim(c->resources,c->owner,k,n)) return ESP_ERR_INVALID_STATE;
    c->claimed=true;
    int first=-1;
    if (n==3) {
        c->source_configured=true;
        if ((err=pin_mode(b->external_pin,GPIO_MODE_INPUT))) return err;
        first=gpio_get_level((gpio_num_t)b->external_pin);
    }
    const adc_oneshot_unit_init_cfg_t cfg={.unit_id=ADC_UNIT_1,.ulp_mode=ADC_ULP_MODE_DISABLE};
    if ((err=adc_oneshot_new_unit(&cfg,&c->adc))) return err;
    const adc_oneshot_chan_cfg_t ch={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
    c->analog_configured=true;
    if ((err=adc_oneshot_config_channel(c->adc,channel,&ch))) return err;
    const adc_cali_curve_fitting_config_t cal={.unit_id=ADC_UNIT_1,.chan=channel,
        .atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
    if ((err=adc_cali_create_scheme_curve_fitting(&cal,&c->cali))) return err;
    uint32_t sum=0;
    for (unsigned i=0;i<4;++i) {
        int mv=0;
        if ((err=adc_oneshot_get_calibrated_result(c->adc,c->cali,channel,&mv))) return err;
        if (mv<150 || mv>2450) return ESP_ERR_INVALID_STATE;
        sum+=(uint32_t)mv;
    }
    uint32_t den=4u*b->divider_den;
    uint32_t mv=(sum*b->divider_num+den/2u)/den;
    if (!mv || mv>b->max_mv) return ESP_ERR_INVALID_STATE;
    out->millivolts=(uint16_t)mv;
    if (n==3 && (first==0 || first==1) && first==gpio_get_level((gpio_num_t)b->external_pin)) {
        if (first!=b->external_active_low) out->source=EG_SOURCE_EXTERNAL;
        else if (b->battery_on_inactive) out->source=EG_SOURCE_BATTERY;
    }
    /* Voltage does not establish battery presence, state of charge or charging. */
    return ESP_OK;
}

static esp_err_t cleanup(void *context)
{
    adc_context_t *c=context;
    esp_err_t err;
    if (c->cali) {
        if ((err=adc_cali_delete_scheme_curve_fitting(c->cali))) return err;
        c->cali=NULL;
    }
    if (c->adc) {
        if ((err=adc_oneshot_del_unit(c->adc))) return err;
        c->adc=NULL;
    }
    if (c->analog_configured) {
        if ((err=pin_mode(c->board->pin,GPIO_MODE_DISABLE))) return err;
        c->analog_configured=false;
    }
    if (c->source_configured) {
        if ((err=pin_mode(c->board->external_pin,GPIO_MODE_DISABLE))) return err;
        c->source_configured=false;
    }
    if (c->claimed) {
        eg_resource_key_t k[3];
        size_t n=keys(c,k);
        if (!eg_resources_release(c->resources,c->owner,k,n)) return ESP_ERR_INVALID_STATE;
        c->claimed=false;
    }
    return ESP_OK;
}

const eg_battery_provider_t *eg_battery_adc_provider(eg_resources_t *r, unsigned owner)
{
    const eg_board_battery_adc_t *b=eg_board_battery_adc();
    if (ctx.board || !b || !r || owner>=EG_RESOURCE_OWNER_LIMIT ||
        !eg_board_gpio_assignable(b->pin) || eg_board_gpio_output_assignable(b->pin) ||
        b->pin>=64 || !b->divider_den || b->divider_num<b->divider_den || b->divider_num>1000 ||
        !b->critical_mv || b->critical_mv>=b->low_mv || b->low_mv>=b->max_mv || b->max_mv>30000 ||
        (uint32_t)b->max_mv*b->divider_den>2450u*b->divider_num ||
        (uint32_t)b->critical_mv*b->divider_den<150u*b->divider_num) return NULL;
    if (b->external_pin==EG_BOARD_NO_PIN) {
        if (b->external_active_low || b->battery_on_inactive) return NULL;
    } else if (b->external_pin>=64 || b->external_pin==b->pin ||
               !eg_board_gpio_assignable(b->external_pin) || eg_board_gpio_output_assignable(b->external_pin))
        return NULL;
    ctx=(adc_context_t){.board=b,.resources=r,.owner=(uint8_t)owner};
    provider=(eg_battery_provider_t){.read=sample,.cleanup=cleanup,.context=&ctx,
                                   .low_mv=b->low_mv,.critical_mv=b->critical_mv};
    return &provider;
}
