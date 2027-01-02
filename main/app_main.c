#include <inttypes.h>
#include <string.h>
#include "esp_log.h"
#include "esp_system.h"
#include "eg_board.h"
#include "eg_platform.h"
#include "eg_system.h"
#include "eg_lifecycle.h"
#include "eg_resources.h"
#ifdef EG_SDMMC_SHARED
#include "eg_sdmmc_shared.h"
#endif
#include "eg_memory.h"
#include "eg_capacity.h"
#include "eg_capabilities.h"
#include "eg_config.h"
#include "sdkconfig.h"
#if !defined(CONFIG_PARTITION_TABLE_CUSTOM)
#error "ESPGeneric requires its dedicated settings partition table; use a fresh build directory"
#endif
#include "eg_features_generated.h"
#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
#endif
#ifdef EG_MEMORY_INTERNAL_ROWS
#include "eg_memory_arena.h"
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
#include "eg_firmware_update.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#ifdef EG_BUILD_HAS_OTA
#include "eg_ota.h"
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
#include "eg_ota_activation.h"
#include "eg_firmware_ab.h"
#ifdef EG_BUILD_HAS_OTA_MANAGEMENT
#include "eg_ota_management.h"
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
#include "eg_ota_console.h"
#ifdef EG_BUILD_HAS_OTA_LOCAL
#include "eg_ota_local.h"
#endif
#endif
#endif
#endif
#ifdef EG_BUILD_HAS_OTA_SINGLE
#include "eg_firmware_single.h"
#endif
#ifdef EG_BUILD_HAS_AUTOMATION
#include "eg_automation.h"
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
#include "eg_automation_dispatch.h"
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
#include "eg_automation_management.h"
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_REFERENCE
#include "eg_automation_reference.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#ifdef EG_BUILD_HAS_POWER
#include "esp_timer.h"
#endif
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_PERSISTENCE
#include "eg_automation_store.h"
#endif
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT
#include "eg_management.h"
#ifdef EG_BUILD_HAS_MANAGEMENT_AUTH
#include "eg_management_auth.h"
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_CONFIG
#include "eg_management_config.h"
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_LOCAL
#include "eg_management_local.h"
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_TOOLS
#include "eg_management_tools.h"
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_STORAGE
#include "eg_management_storage.h"
#endif
#ifdef EG_BUILD_HAS_SYSTEM_INFO
#include "eg_system_info.h"
#endif
#ifdef EG_BUILD_HAS_SYSTEM_DIAGNOSTICS
#include "eg_system_diagnostics.h"
#endif
#ifdef EG_BUILD_HAS_SYSTEM_TIME
#include "eg_time.h"
#endif
#endif
#ifdef EG_BUILD_HAS_UI_RENDER
#include "eg_ui_render.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
#include "eg_ui_input.h"
#endif
#ifdef EG_BUILD_HAS_UI_MANAGER
#include "eg_ui.h"
#endif
#ifdef EG_BUILD_HAS_UI_KEYBOARD
#include "eg_keyboard_render.h"
#endif
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
#include "eg_tool_console.h"
#endif
#ifdef EG_BUILD_HAS_ADDON_MANAGER
#include "eg_addons.h"
#include "eg_tool_prefs.h"
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
#include "eg_addon_console.h"
#endif
#endif
#ifdef EG_BUILD_HAS_REFERENCE_TOOLS
#include "eg_reference_tools.h"
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
#include "eg_peripherals.h"
#ifdef EG_BUILD_HAS_PERIPHERAL_POWER
#include "eg_peripheral_power.h"
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_TOOLS
#include "eg_peripheral_tools.h"
#ifdef EG_BUILD_HAS_GPIO
#include "eg_peripheral_gpio.h"
#endif
#endif
#ifdef EG_BUILD_HAS_RTC_DS3231
#include "eg_ds3231.h"
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
#include "eg_gnss.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_INA219
#include "eg_ina219.h"
#endif
#ifdef EG_BUILD_HAS_GPIO_MCP23017
#include "eg_mcp23017.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_DS18B20
#include "eg_ds18b20.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_LIS3DH
#include "eg_lis3dh.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_MPU6050
#include "eg_mpu6050.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_SHT31
#include "eg_sht31.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_BME280
#include "eg_bme280.h"
#endif
#ifdef EG_BUILD_HAS_SENSOR_BH1750
#include "eg_bh1750.h"
#endif
#ifdef EG_BUILD_HAS_ADC_NATIVE
#include "eg_adc_native.h"
#endif
#ifdef EG_BUILD_HAS_PWM_NATIVE
#include "eg_pwm_native.h"
#endif
#ifdef EG_BUILD_HAS_PULSE_NATIVE
#include "eg_pulse_native.h"
#endif
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
#include "eg_tools.h"
#endif
#ifdef EG_BUILD_HAS_INPUT
#include "eg_input.h"
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
#include "eg_buttons.h"
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
#include "eg_rotary.h"
#endif
#ifdef EG_BUILD_HAS_INPUT_GESTURES
#include "eg_gestures.h"
#endif
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
#include "eg_presentation.h"
#ifdef EG_BUILD_HAS_BACKLIGHT_PWM
#include "eg_backlight_pwm.h"
#endif
#endif
#ifdef EG_BUILD_HAS_TOUCH
#include "eg_touch.h"
#ifdef EG_BUILD_HAS_TOUCH_CAPACITIVE
#include "eg_touch_i2c.h"
#endif
#ifdef EG_BUILD_HAS_TOUCH_XPT2046
#include "eg_touch_spi.h"
#endif
#endif
#ifdef EG_BUILD_HAS_DISPLAY
#include "eg_display.h"
#ifdef EG_BUILD_HAS_LCD_SPI
#include "eg_lcd_spi.h"
#endif
#ifdef EG_BUILD_HAS_OLED_SSD1306
#include "eg_oled.h"
#endif
#ifdef EG_BUILD_HAS_LCD_RGB
#include "eg_lcd_rgb.h"
#endif
#ifdef EG_BUILD_HAS_LCD_DSI
#include "eg_lcd_dsi.h"
#endif
#endif
#include "eg_build_capabilities.h"
#if defined(EG_BUILD_HAS_ETHERNET_NATIVE) || defined(EG_BUILD_HAS_ETHERNET_SPI)
#include "eg_ethernet.h"
#endif
#if defined(EG_BUILD_HAS_WIFI_NATIVE) || defined(EG_BUILD_HAS_WIFI_HOSTED)
#include "eg_wifi_native.h"
#endif
#ifdef EG_BUILD_HAS_BLE_NATIVE
#include "eg_ble_native.h"
#endif
#ifdef EG_BUILD_HAS_NETWORK
#include "eg_network.h"
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
#include "eg_server.h"
#endif
#if defined(EG_BUILD_HAS_WEB_PANEL) && defined(EG_BUILD_HAS_SERIAL_CONSOLE)
#include "eg_panel_console.h"
#endif
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
#include "eg_connectivity.h"
#endif
#ifdef EG_BUILD_HAS_BATTERY
#include "eg_battery.h"
#ifdef EG_BUILD_HAS_BATTERY_ADC
#include "eg_battery_adc.h"
#endif
#endif
#ifdef EG_BUILD_HAS_POWER
#include "eg_power.h"
#endif
#ifdef EG_BUILD_HAS_STORAGE
#include "eg_storage.h"
#ifdef EG_BUILD_HAS_STORAGE_FLASH
#include "eg_storage_flash.h"
#endif
#ifdef EG_BUILD_HAS_STORAGE_SDSPI
#include "eg_storage_sdspi.h"
#endif
#ifdef EG_BUILD_HAS_STORAGE_SDMMC
#include "eg_storage_sdmmc.h"
#endif
#endif
#ifdef EG_BUILD_HAS_SERIAL_CONSOLE
#include "eg_console.h"
#include <stdio.h>
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTICS
#include "eg_diagnostics.h"
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
#include "eg_diag_loopback.h"
#endif

static const char *const TAG = "espgeneric";
enum { M_PLATFORM, M_SYSTEM, M_BOARD, M_DIAGNOSTICS, M_LOOPBACK, M_RESOURCES, M_CAPABILITIES, M_STORAGE, M_CONNECTIVITY, M_NETWORK, M_POWER, M_BATTERY, M_DISPLAY, M_TOUCH, M_INPUT, M_PRESENTATION, M_TOOLS, M_TOOL_BACKGROUND_OWNER, M_UI, M_PERIPHERALS, M_MANAGEMENT, M_MANAGEMENT_SERVER, M_AUTOMATION, M_OTA };
_Static_assert(M_OTA < EG_MANAGER_LIMIT, "manager IDs exceed fixed owner capacity");
_Static_assert(EG_RESOURCE_OWNER_LIMIT == EG_MANAGER_LIMIT, "owner IDs must match manager IDs");
static eg_event_bus_t events;
static eg_lifecycle_t lifecycle;
static eg_capacity_t capacity;
static eg_resources_t resources;
static eg_capabilities_t capabilities;
static eg_config_state_t config;
#if defined(EG_BUILD_HAS_OTA_ACTIVATION) || defined(EG_BUILD_HAS_OTA_SINGLE)
static eg_firmware_t firmware;
#endif
#ifdef EG_BUILD_HAS_OTA
static eg_ota_t ota;
static int32_t ota_init(void)
{
    esp_err_t err=eg_ota_init(&ota,&capabilities);
    eg_ota_status_t status;
    if(!err&&eg_ota_status(&ota,&status))
        ESP_LOGI(TAG,"OTA ready: running=%u boot=%u inactive=%u slot=%" PRIu32,
            (unsigned)status.running_slot,(unsigned)status.boot_slot,(unsigned)status.inactive_slot,status.slot_bytes);
    return err;
}
static int32_t ota_stop(void){return eg_ota_shutdown(&ota);}
#endif
#ifdef EG_BUILD_HAS_STORAGE
static eg_storage_t storage;
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
static eg_tools_t tools;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION
static eg_automation_t automation;
#ifdef EG_BUILD_HAS_AUTOMATION_PERSISTENCE
static eg_automation_store_t automation_store;
#endif
static int32_t automation_init(void)
{
    esp_err_t e=eg_automation_init(&automation,&tools,&capabilities,&events);
#ifdef EG_BUILD_HAS_AUTOMATION_PERSISTENCE
    if(!e){
        eg_automation_store_load(&automation_store,&automation,&config);
        if(automation_store.status!=EG_CONFIG_DEFAULTS&&automation_store.status!=EG_CONFIG_LOADED)
            ESP_LOGW(TAG,"Automation settings not restored: status=%u error=%" PRId32,
                (unsigned)automation_store.status,(int32_t)automation_store.error);
    }
#endif
    return e;
}
static int32_t automation_stop(void)
{return eg_automation_shutdown(&automation);}
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT
static eg_management_t management;
#ifdef EG_BUILD_HAS_OTA_MANAGEMENT
static const eg_ota_management_t ota_management={.ota=&ota,.lifecycle=&lifecycle};
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_AUTH
static eg_management_auth_t management_auth;
#endif
#ifdef EG_BUILD_HAS_SYSTEM_DIAGNOSTICS
static const eg_system_diagnostic_sources_t system_diagnostics={
    .lifecycle=&lifecycle,.resources=&resources,.events=&events,.config=&config};
#endif
#ifdef EG_BUILD_HAS_SYSTEM_TIME
static eg_time_t system_time;
#endif
#if defined(EG_BUILD_HAS_AUTOMATION_MANAGEMENT) && defined(EG_BUILD_HAS_AUTOMATION_PERSISTENCE)
static esp_err_t management_automation_save(void *ctx,const uint8_t *request,size_t n,eg_management_value_t *out)
{
    (void)request;
    if(!out||n)return ESP_ERR_INVALID_ARG;
    if(!automation.started||lifecycle.mode!=EG_BOOT_NORMAL)return ESP_ERR_INVALID_STATE;
    *out=(eg_management_value_t){.length=1};
    out->bytes[0]=(uint8_t)eg_automation_store_save(ctx,&automation,&config);
    return ESP_OK;
}
#endif
#if defined(EG_BUILD_HAS_PANEL_STUDIO) && defined(EG_BUILD_HAS_UI_MANAGERS)
#define EG_STUDIO_UI
static esp_err_t studio_request(void *,const uint8_t *,size_t,eg_management_value_t *);
static unsigned studio_roles[4]={0,1,2,3};
#define STUDIO_OP(i,n,g,a) {.id=30+i,.name=n,.group=g,.access=a,.request_size=64,.response_max=64,.handle=studio_request,.context=&studio_roles[i]}
#endif
static const eg_management_operation_t management_ops[]={
#ifdef EG_STUDIO_UI
    STUDIO_OP(0,"panel-view",EG_MGMT_PERIPHERALS,EG_MGMT_READ),
    STUDIO_OP(1,"panel-edit",EG_MGMT_PERIPHERALS,EG_MGMT_WRITE),
#ifdef EG_BUILD_HAS_STORAGE
    STUDIO_OP(2,"panel-files",EG_MGMT_STORAGE,EG_MGMT_READ),
    STUDIO_OP(3,"panel-transfer",EG_MGMT_STORAGE,EG_MGMT_WRITE),
#endif
#endif
#ifdef EG_BUILD_HAS_OTA_MANAGEMENT
    {.id=EG_MGMT_OP_OTA_STATUS,.name="ota-status",.group=EG_MGMT_OTA,.access=EG_MGMT_READ,
     .response_max=EG_OTA_MANAGE_STATUS_BYTES,.handle=eg_ota_manage_status,.context=(void *)&ota_management},
    {.id=EG_MGMT_OP_OTA_COMMAND,.name="ota-command",.group=EG_MGMT_OTA,.access=EG_MGMT_WRITE,
     .required=EG_CAP_OTA,.request_size=EG_OTA_MANAGE_COMMAND_BYTES,.handle=eg_ota_manage_command,.context=(void *)&ota_management},
#ifdef EG_BUILD_HAS_WEB_PANEL
    {.id=EG_MGMT_OP_OTA_PUBLIC_STATUS,.name="ota-public-status",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=EG_OTA_MANAGE_STATUS_BYTES,.handle=eg_ota_manage_public_status,.context=(void *)&ota_management},
#endif
#endif
    {.id=EG_MGMT_OP_CAPABILITIES,.name="capabilities",.group=EG_MGMT_SYSTEM,
     .access=EG_MGMT_READ,.response_max=16,.handle=eg_management_capabilities,.context=&capabilities},
#ifdef EG_BUILD_HAS_SYSTEM_INFO
    {.id=EG_MGMT_OP_IDENTITY,.name="identity",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .request_size=1,.response_max=64,.handle=eg_system_identity},
    {.id=EG_MGMT_OP_HEALTH,.name="health",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=48,.handle=eg_system_health},
#endif
#ifdef EG_BUILD_HAS_SYSTEM_DIAGNOSTICS
#ifdef EG_WORK_MONITOR
    {.id=EG_MGMT_OP_RESOURCES,.name="resources",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .request_size=1,.response_max=64,.handle=eg_system_resource_diagnostic},
#endif
    {.id=EG_MGMT_OP_DIAGNOSTICS,.name="diagnostics",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=30,.handle=eg_system_diagnostics,.context=(void *)&system_diagnostics},
    {.id=EG_MGMT_OP_MANAGER,.name="manager",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .request_size=1,.response_max=6,.handle=eg_system_manager_diagnostic,.context=(void *)&system_diagnostics},
#endif
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    {.id=EG_MGMT_OP_TIME,.name="time",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=18,.handle=eg_time_management_status,.context=&system_time},
    {.id=EG_MGMT_OP_TIME_SET,.name="time-set",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_WRITE,
     .request_size=8,.handle=eg_time_management_set,.context=&system_time},
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_CONFIG
    {.id=EG_MGMT_OP_CONFIG,.name="config",.group=EG_MGMT_CONFIG,.access=EG_MGMT_READ,
     .response_max=EG_MGMT_CONFIG_BYTES,.handle=eg_management_config_read,.context=&config},
    {.id=EG_MGMT_OP_CONFIG_SAVE,.name="config-save",.group=EG_MGMT_CONFIG,.access=EG_MGMT_WRITE,
     .request_size=EG_MGMT_CONFIG_SAVE_BYTES,.response_max=1,.handle=eg_management_config_save,.context=&config},
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_TOOLS
    {.id=EG_MGMT_OP_TOOL_CATALOG,.name="tool-catalog",.group=EG_MGMT_TOOLS,.access=EG_MGMT_READ,
     .required=EG_CAP_TOOLS,.response_max=EG_MGMT_TOOL_CATALOG_MAX,.handle=eg_management_tool_catalog,.context=&tools},
    {.id=EG_MGMT_OP_TOOL_RUN,.name="tool-run",.group=EG_MGMT_TOOLS,.access=EG_MGMT_WRITE,
     .required=EG_CAP_TOOLS,.request_size=2,.response_max=EG_MGMT_TOOL_RUN_BYTES,.handle=eg_management_tool_run,.context=&tools},
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
    {.id=EG_MGMT_OP_AUTO_READ,.name="automation-read",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_READ,
     .request_size=3,.response_max=EG_MANAGEMENT_BYTES,.handle=eg_automation_manage_read,.context=&automation},
    {.id=EG_MGMT_OP_AUTO_PUT,.name="automation-put",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .required=EG_CAP_AUTOMATION,.request_size=EG_AUTO_META_BYTES,.handle=eg_automation_manage_put,.context=&automation},
    {.id=EG_MGMT_OP_AUTO_TEXT,.name="automation-text",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .required=EG_CAP_AUTOMATION,.request_size=EG_AUTO_TEXT_BYTES,.handle=eg_automation_manage_text,.context=&automation},
    {.id=EG_MGMT_OP_AUTO_COMMAND,.name="automation-command",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .required=EG_CAP_AUTOMATION,.request_size=EG_AUTO_COMMAND_BYTES,.handle=eg_automation_manage_command,.context=&automation},
#ifdef EG_BUILD_HAS_AUTOMATION_PERSISTENCE
    {.id=EG_MGMT_OP_AUTO_SAVE,.name="automation-save",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .required=EG_CAP_AUTOMATION,.response_max=1,.handle=management_automation_save,.context=&automation_store},
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_REFERENCE
    {.id=EG_MGMT_OP_AUTO_REFERENCE,.name="automation-reference",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,
     .required=EG_CAP_AUTOMATION,.request_size=3,.handle=eg_automation_reference_install,.context=&automation},
#endif
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_STORAGE
    {.id=EG_MGMT_OP_STORAGE_STATUS,.name="storage-status",.group=EG_MGMT_STORAGE,.access=EG_MGMT_READ,
     .response_max=EG_MGMT_STORAGE_STATUS_MAX,.handle=eg_management_storage_status,.context=&storage},
#endif
};
static int32_t management_init(void)
{
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    esp_err_t err=eg_time_init(&system_time);
    if(err)return err;
#endif
    if(eg_management_init(&management,management_ops,sizeof(management_ops)/sizeof(management_ops[0]),
        &capabilities,&events)==EG_MGMT_OK){
#if defined(EG_STUDIO_UI) || defined(EG_BUILD_HAS_MANAGEMENT_CONFIG) || defined(EG_BUILD_HAS_MANAGEMENT_TOOLS) || defined(EG_BUILD_HAS_MANAGEMENT_STORAGE) || defined(EG_BUILD_HAS_AUTOMATION_MANAGEMENT) || defined(EG_BUILD_HAS_OTA_MANAGEMENT)
        /* Opt-in config reads; no management write permission at boot. */
        eg_management_policy_t policy=management.policy;
#ifdef EG_STUDIO_UI
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_PERIPHERALS);
#ifdef EG_BUILD_HAS_STORAGE
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_STORAGE);
#endif
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_CONFIG
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_CONFIG);
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_TOOLS
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_TOOLS);
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_STORAGE
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_STORAGE);
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_AUTOMATION);
#endif
#ifdef EG_BUILD_HAS_OTA_MANAGEMENT
        policy.read_groups|=EG_MGMT_GROUP(EG_MGMT_OTA);
#endif
        if(eg_management_set_policy(&management,policy)!=EG_MGMT_OK){
            (void)eg_management_shutdown(&management);
#ifdef EG_BUILD_HAS_SYSTEM_TIME
            eg_time_shutdown(&system_time);
#endif
            return ESP_ERR_INVALID_STATE;
        }
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_AUTH
        /* Missing/invalid auth record disables remote access, not local services. */
        eg_management_auth_init(&management_auth);
#endif
        return ESP_OK;
    }
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    eg_time_shutdown(&system_time);
#endif
    return ESP_ERR_INVALID_STATE;
}
static int32_t management_stop(void)
{
    if(eg_management_shutdown(&management)!=EG_MGMT_OK)return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_MANAGEMENT_AUTH
    eg_management_auth_stop(&management_auth);
#endif
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    eg_time_shutdown(&system_time);
#endif
    return ESP_OK;
}
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
static eg_peripherals_t peripherals;
static int32_t peripherals_init(void)
{
#if defined(EG_BUILD_HAS_ADC_NATIVE) || defined(EG_BUILD_HAS_PWM_NATIVE) || defined(EG_BUILD_HAS_PULSE_NATIVE) || \
    defined(EG_BUILD_HAS_SENSOR_SHT31) || defined(EG_BUILD_HAS_SENSOR_BME280) || defined(EG_BUILD_HAS_SENSOR_BH1750) || \
    defined(EG_BUILD_HAS_SENSOR_LIS3DH) || defined(EG_BUILD_HAS_SENSOR_MPU6050) || \
    defined(EG_BUILD_HAS_SENSOR_INA219) || defined(EG_BUILD_HAS_GPIO_MCP23017) || defined(EG_BUILD_HAS_SENSOR_DS18B20) || \
    defined(EG_BUILD_HAS_RTC_DS3231) || defined(EG_BUILD_HAS_GNSS_NMEA) || \
    (defined(EG_BUILD_HAS_PERIPHERAL_TOOLS) && defined(EG_BUILD_HAS_GPIO))
    static const eg_peripheral_provider_t providers[]={
#if defined(EG_BUILD_HAS_PERIPHERAL_TOOLS) && defined(EG_BUILD_HAS_GPIO)
        EG_PERIPHERAL_GPIO_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_RTC_DS3231
        EG_DS3231_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
        EG_GNSS_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_INA219
        EG_INA219_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_GPIO_MCP23017
        EG_MCP23017_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_DS18B20
        EG_DS18B20_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_LIS3DH
        EG_LIS3DH_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_MPU6050
        EG_MPU6050_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_SHT31
        EG_SHT31_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_BME280
        EG_BME280_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_SENSOR_BH1750
        EG_BH1750_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_ADC_NATIVE
        EG_ADC_NATIVE_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_PWM_NATIVE
        EG_PWM_NATIVE_PROVIDER,
#endif
#ifdef EG_BUILD_HAS_PULSE_NATIVE
        EG_PULSE_NATIVE_PROVIDER,
#endif
    };
    return eg_peripherals_init(&peripherals,providers,sizeof(providers)/sizeof(providers[0]),&capabilities,&events);
#else
    return eg_peripherals_init(&peripherals,NULL,0,&capabilities,&events);
#endif
}
static int32_t peripherals_stop(void)
{
    return eg_peripherals_shutdown(&peripherals);
}
#endif
#ifdef EG_BUILD_HAS_POWER
_Static_assert(EG_POWER_OWNER_LIMIT == EG_MANAGER_LIMIT, "power owner capacity mismatch");
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
_Static_assert(EG_CONN_OWNER_LIMIT == EG_MANAGER_LIMIT, "connection owner capacity mismatch");
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
static eg_presentation_t presentation;
static eg_presentation_config_state_t presentation_config;
#endif
#ifdef EG_BUILD_HAS_INPUT
static eg_input_t input;
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
static eg_buttons_t buttons;
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
static eg_rotary_t rotary;
#endif
#ifdef EG_BUILD_HAS_INPUT_GESTURES
static eg_gestures_t gestures;
#endif
#endif
#ifdef EG_BUILD_HAS_TOUCH
static eg_touch_t touch;
#endif
#ifdef EG_BUILD_HAS_DISPLAY
static eg_display_t display;
#endif
#if defined(EG_BUILD_HAS_WIFI_NATIVE) || defined(EG_BUILD_HAS_WIFI_HOSTED)
static eg_wifi_t wifi;
#endif
#ifdef EG_BUILD_HAS_BLE_NATIVE
static eg_ble_t ble;
#endif
#ifdef EG_BUILD_HAS_NETWORK
static eg_network_t network;
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
static eg_server_t management_server;
#endif
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
static eg_connectivity_t connectivity;
#endif
#ifdef EG_BUILD_HAS_BATTERY
static eg_battery_t battery;
#endif
#ifdef EG_BUILD_HAS_POWER
static eg_power_t power;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
static esp_err_t ota_hold(bool acquire)
{
    return acquire?eg_power_request(&power,M_OTA,EG_POWER_REQUIRE_NO_SLEEP):
        eg_power_release(&power,M_OTA,EG_POWER_REQUIRE_NO_SLEEP);
}
static int32_t ota_start(void)
{
    /* Optional peer: a failed/absent power manager cannot enter coordinated
     * sleep. Do not make otherwise useful OTA discovery depend on it. */
    return lifecycle.states[M_POWER]==EG_MANAGER_ACTIVE?eg_ota_power_bind(&ota,ota_hold):ESP_OK;
}
#endif
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
#include "eg_tool_services.h"
static eg_tool_slot_t background_tool;
#ifdef EG_BUILD_HAS_ADDON_MANAGER
static eg_addons_t addons;
static eg_tool_prefs_state_t saved_tool_prefs;
static eg_tool_prefs_t tool_prefs;
#ifdef EG_BUILD_HAS_UI_MANAGERS
#include "eg_managers.h"
#include "manager_adapter.inc"
#ifdef EG_GPS
#include "gps_adapter.inc"
#endif
static bool tool_enabled(void *context,uint16_t id)
{(void)context;return eg_managers_allowed(&ui_managers,id);}
#else
static bool tool_enabled(void *context,uint16_t id)
{(void)context;return eg_addons_tool_enabled(&addons,id);}
#endif
#endif
static eg_tool_services_t tool_services={
    .resources=&resources,
#ifdef EG_BUILD_HAS_POWER
    .power=&power,
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    .connectivity=&connectivity,
#endif
#ifdef EG_BUILD_HAS_STORAGE
    .storage=&storage,
#endif
};
static const eg_tool_binding_t tool_binding={
    .admit=eg_tool_services_admit, .retire=eg_tool_services_retire,
    .context=&tool_services,.events=&events,.background=&background_tool,
#ifdef EG_BUILD_HAS_POWER
    .activity=eg_tool_services_activity,
#endif
#ifdef EG_BUILD_HAS_ADDON_MANAGER
#ifdef EG_BUILD_HAS_UI_MANAGERS
    .enabled=tool_enabled,.policy_revision=&ui_managers.revision,
#else
    .enabled=tool_enabled,.policy_revision=&tool_prefs.disabled_addons,
#endif
#endif
    .foreground_owner=M_TOOLS,.background_owner=M_TOOL_BACKGROUND_OWNER
};

/* Only explicitly selected, immutable catalog entries. No launch at boot. */
static int32_t tools_init(void)
{
    const eg_tool_descriptor_t *catalog=NULL;size_t count=0;
#ifdef EG_BUILD_HAS_PERIPHERAL_TOOLS
    esp_err_t bind=eg_peripheral_tools_bind(&peripherals,&resources);
    if(bind)return bind;
    catalog=eg_peripheral_tools_catalog(&count);
#elif defined(EG_BUILD_HAS_REFERENCE_TOOLS)
    catalog=eg_reference_tools(&count);
#endif
    if (!eg_tools_init(&tools,catalog,count,&capabilities)) return ESP_ERR_INVALID_STATE;
    esp_err_t err=ESP_OK;
#ifdef EG_BUILD_HAS_ADDON_MANAGER
    eg_tool_prefs_load(&saved_tool_prefs);
    tool_prefs=saved_tool_prefs.value;
    const eg_addon_descriptor_t *groups=NULL;size_t group_count=0;
#ifdef EG_BUILD_HAS_PERIPHERAL_TOOLS
    groups=eg_peripheral_tools_addons(&group_count);
#elif defined(EG_BUILD_HAS_REFERENCE_TOOLS)
    groups=eg_reference_addons(&group_count);
#endif
    err=eg_addons_init(&addons,&tools,&tool_prefs,groups,group_count);
#ifdef EG_BUILD_HAS_UI_MANAGERS
    if(!err)manager_start();
#endif
#endif
    if(!err)err=eg_tools_bind(&tools,&tool_binding);
    if (err) {
        (void)eg_tools_shutdown(&tools);
#ifdef EG_BUILD_HAS_ADDON_MANAGER
        addons=(eg_addons_t){0};
#endif
    }
    return err;
}
static int32_t tools_stop(void)
{
    if(!eg_tools_shutdown(&tools))return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_ADDON_MANAGER
    addons=(eg_addons_t){0};
#endif
    return ESP_OK;
}
#endif

static int32_t system_init(void)
{
    const int32_t error = eg_system_init();
    if (error) return error;
    const eg_system_info_t *info = eg_system_info();
    ESP_LOGI(TAG, "%s %s; SDK: %s; reset: %" PRIu32 "; identity: %s",
             info->project, info->version, info->sdk, info->reset_reason,
             info->device_id_valid ? "available" : "unavailable");
    return ESP_OK;
}

static int32_t board_init(void)
{
    const esp_err_t error = eg_board_init();
    if (error != ESP_OK) return error;
    const eg_platform_info_t *platform = eg_platform_info();
    const eg_board_info_t *board = eg_board_info();
    ESP_LOGI(TAG, "Board %s/%s flash=%u PSRAM=%u MiB %s silicon=%" PRIx32 "%s",
             board->id, board->variant, (unsigned)board->configured_flash_mb,
             (unsigned)board->configured_psram_mb, board->psram_mode, platform->capabilities,
             board->routing_verified ? "" : " GPIO disabled (unverified)");
    return ESP_OK;
}

static int32_t resources_init(void)
{
    const eg_board_info_t *board = eg_board_info();
    const eg_board_ethernet_t *eth = eg_board_ethernet();
    eg_resource_policy_t policy = {
        .gpio = eg_resources_gpio_policy(eg_platform_info()->silicon_gpio_mask,
                                       board->assignable_gpio_mask,
                                       board->reserved_gpio_mask, board->routing_verified),
        .controllers = {
            [EG_RESOURCE_SPI - 1] = eg_board_controller_mask(EG_BOARD_SPI),
            [EG_RESOURCE_I2C - 1] = eg_board_controller_mask(EG_BOARD_I2C),
            [EG_RESOURCE_UART - 1] = eg_board_controller_mask(EG_BOARD_UART),
            [EG_RESOURCE_SDMMC - 1] = eg_board_controller_mask(EG_BOARD_SDMMC),
        }
    };
    if (eth && eth->kind == EG_BOARD_ETH_IP101)
        policy.controllers[EG_RESOURCE_ETHERNET - 1] = 1;
    if (eth && eth->kind == EG_BOARD_ETH_W5500)
        policy.controllers[EG_RESOURCE_SPI - 1] |= (uint16_t)(1u << eth->instance);
#ifdef EG_BUILD_HAS_LCD_SPI
    const eg_board_lcd_spi_t *lcd=eg_board_lcd_spi();
    if (lcd) policy.controllers[EG_RESOURCE_SPI - 1] |= (uint16_t)(1u << lcd->instance);
#endif
#ifdef EG_BUILD_HAS_LCD_RGB
    if (eg_board_lcd_rgb()) policy.controllers[EG_RESOURCE_LCD_RGB - 1] = 1;
#endif
#ifdef EG_BUILD_HAS_LCD_DSI
    const eg_board_lcd_dsi_t *dsi=eg_board_lcd_dsi();
    if (dsi) {
        policy.controllers[EG_RESOURCE_MIPI_DSI - 1] = 1;
        if (dsi->phy_ldo==3) policy.controllers[EG_RESOURCE_LDO - 1] = 1u<<3;
    }
#endif
#ifdef EG_SDMMC_LDO4
    policy.controllers[EG_RESOURCE_LDO - 1] |= 1u<<4;
#endif
#ifdef EG_BUILD_HAS_BATTERY_ADC
    if(eg_board_battery_adc())policy.controllers[EG_RESOURCE_ADC-1]=1;
#endif
#if defined(EG_BUILD_HAS_ADC_NATIVE) || defined(EG_BUILD_HAS_PWM_NATIVE)
    size_t count;const eg_board_device_t *dev=eg_board_devices(&count);
    for(size_t i=0;i<count;++i)if(dev[i].peripheral && dev[i].kind==EG_BOARD_GPIO){
#ifdef EG_BUILD_HAS_ADC_NATIVE
        if(!strcmp(dev[i].driver,"adc-native"))policy.controllers[EG_RESOURCE_ADC-1]=1;
#endif
#ifdef EG_BUILD_HAS_PWM_NATIVE
        if(!strcmp(dev[i].driver,"pwm-native") && dev[i].config.gpio.native_slot>=1 && dev[i].config.gpio.native_slot<=3)
            policy.controllers[EG_RESOURCE_PWM-1]|=(uint16_t)(1u<<dev[i].config.gpio.native_slot);
#endif
    }
#endif
#ifdef EG_SDMMC_SHARED
    if (!eg_board_has_companion() || policy.controllers[EG_RESOURCE_SDMMC-1] != 1)
        return ESP_ERR_INVALID_STATE;
    policy.controllers[EG_RESOURCE_SDMMC-1] |= 2;
#endif
    eg_capacity_input_t detected;
    bool valid = eg_capacity_probe(&capacity, &detected);
#ifdef EG_INSPECTOR
    inspector.installed=(unsigned)detected.installed_mb;
    inspector.enabled=detected.enabled_mb;
#endif
    if (capacity.faults || config.value.boot_report)
        ESP_LOGI(TAG, "Flash=%" PRIu32 " PSRAM=%d/%u MiB detected=%" PRIu32
                 " usable=%zu/%zu flags=%x",
                 detected.flash_bytes, (int)detected.installed_mb, (unsigned)detected.enabled_mb,
                 detected.psram_bytes, capacity.internal,
                 capacity.psram, capacity.faults);
    if (!valid) return ESP_ERR_INVALID_STATE;
    eg_resources_init(&resources, &policy);
#ifdef EG_SDMMC_SHARED
    if (!eg_sdmmc_bind(&resources, M_STORAGE, M_CONNECTIVITY)) return ESP_ERR_INVALID_STATE;
#endif
#ifdef EG_MEMORY_INTERNAL_ROWS
    if (eg_memory_service_start(&capacity) != EG_GRANT_OK) return ESP_ERR_NO_MEM;
#endif
    ESP_LOGI(TAG, "GPIO mask=%" PRIx64 " claims=%u/%u", resources.policy.gpio,
             (unsigned)resources.count, (unsigned)EG_RESOURCE_LIMIT);
    return ESP_OK;
}

#ifdef EG_MEMORY_INTERNAL_ROWS
static int32_t resources_stop(void)
{
    return eg_memory_service_stop() == EG_GRANT_OK ? ESP_OK : ESP_ERR_INVALID_STATE;
}
#endif

static int32_t capabilities_init(void)
{
    if (!eg_capabilities_init(&capabilities, eg_platform_info()->capabilities,
                              eg_board_declared_capabilities(), eg_build_compiled_capabilities()))
        return ESP_ERR_INVALID_STATE;
    if (capacity.psram && !eg_capabilities_set_ready(&capabilities, EG_CAP_PSRAM, true))
        return ESP_ERR_INVALID_STATE;
    return ESP_OK;
}

static void report_capabilities(void)
{
    ESP_LOGI(TAG, "Caps silicon=%" PRIx32 " board=%" PRIx32
             " build=%" PRIx32 " ready=%" PRIx32,
             capabilities.silicon, capabilities.board, capabilities.compiled, capabilities.ready);
}

static void report_memory(const eg_memory_info_t *memory)
{
    const eg_memory_pool_t *iram=&memory->internal,*psram=&memory->psram;
    ESP_LOGI(TAG, "Heap total/free/min/largest internal=%zu/%zu/%zu/%zu PSRAM=%zu/%zu/%zu/%zu",
             iram->total,iram->free,iram->minimum_free,iram->largest_free,
             psram->total,psram->free,psram->minimum_free,psram->largest_free);
}

/* Use authoritative lifecycle state, not best-effort event delivery. */
static void report_runtime(void)
{
    eg_memory_info_t memory;
    eg_memory_snapshot(&memory);
    if (lifecycle.states[M_CAPABILITIES] == EG_MANAGER_ACTIVE) {
        if (lifecycle.states[M_DIAGNOSTICS] == EG_MANAGER_ACTIVE)
            eg_capabilities_set_ready(&capabilities, EG_CAP_DIAGNOSTICS, true);
        if (lifecycle.states[M_LOOPBACK] == EG_MANAGER_ACTIVE)
            eg_capabilities_set_ready(&capabilities, EG_CAP_DIAGNOSTIC_LOOPBACK, true);
    }
    if (config.value.boot_report) {
        report_capabilities();
        report_memory(&memory);
    }
    if (capacity.faults & EG_CAPACITY_MISSING)
        ESP_LOGW(TAG, "PSRAM unavailable");
}

#ifdef EG_BUILD_HAS_DIAGNOSTICS
static int32_t diagnostics_init(void)
{
    eg_diagnostics_report();
    return ESP_OK;
}
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
static int32_t loopback_init(void)
{
    const uint32_t probe = eg_platform_info()->capabilities;
    if (eg_diag_loopback_exchange(probe) != probe) return ESP_FAIL;
    ESP_LOGI(TAG, "Software diagnostic loopback OK");
    return ESP_OK;
}
#endif

#ifdef EG_BUILD_HAS_STORAGE
static int32_t storage_init(void)
{
    /* Metadata only. The resolver rejects three concrete providers. */
#if (defined(EG_BUILD_HAS_STORAGE_FLASH) + defined(EG_BUILD_HAS_STORAGE_SDSPI) + defined(EG_BUILD_HAS_STORAGE_SDMMC)) > 1
    static eg_storage_provider_t providers[EG_STORAGE_VOLUME_LIMIT];
    size_t count = 0;
#ifdef EG_BUILD_HAS_STORAGE_FLASH
    providers[count++] = *eg_storage_flash_provider();
#endif
#ifdef EG_BUILD_HAS_STORAGE_SDSPI
    const eg_storage_provider_t *spi = eg_storage_sdspi_provider(&resources, M_STORAGE);
    if (spi) providers[count++] = *spi;
#endif
#ifdef EG_BUILD_HAS_STORAGE_SDMMC
    const eg_storage_provider_t *mmc = eg_storage_sdmmc_provider(&resources, M_STORAGE);
    if (mmc) {
        if (count == EG_STORAGE_VOLUME_LIMIT) return ESP_ERR_INVALID_STATE;
        providers[count++] = *mmc;
    }
#endif
    return eg_storage_init(&storage, providers, count, &capabilities, &events);
#elif defined(EG_BUILD_HAS_STORAGE_FLASH)
    return eg_storage_init(&storage, eg_storage_flash_provider(), 1, &capabilities, &events);
#elif defined(EG_BUILD_HAS_STORAGE_SDSPI)
    const eg_storage_provider_t *p = eg_storage_sdspi_provider(&resources, M_STORAGE);
    return eg_storage_init(&storage, p, p ? 1 : 0, &capabilities, &events);
#elif defined(EG_BUILD_HAS_STORAGE_SDMMC)
    const eg_storage_provider_t *p = eg_storage_sdmmc_provider(&resources, M_STORAGE);
    return eg_storage_init(&storage, p, p ? 1 : 0, &capabilities, &events);
#else
    return eg_storage_init(&storage, NULL, 0, &capabilities, &events);
#endif
}
static int32_t storage_stop(void)
{
    return eg_storage_shutdown(&storage);
}
#endif

#ifdef EG_BUILD_HAS_CONNECTIVITY
static uint8_t connectivity_board_mask(void)
{
    return eg_conn_native_board_mask(eg_board_declared_capabilities()) |
        (eg_board_ethernet()?EG_CONN_BIT(EG_CONN_ETHERNET):0) |
        (eg_board_has_companion()?EG_CONN_BIT(EG_CONN_STA):0);
}
static int32_t connectivity_init(void)
{
    /* Registration only, all modes remain OFF at boot. */
#if defined(EG_BUILD_HAS_WIFI_NATIVE) || defined(EG_BUILD_HAS_WIFI_HOSTED) || defined(EG_BUILD_HAS_BLE_NATIVE) || defined(EG_BUILD_HAS_ETHERNET_NATIVE) || defined(EG_BUILD_HAS_ETHERNET_SPI)
    enum { count = 0
#if defined(EG_BUILD_HAS_WIFI_NATIVE) || defined(EG_BUILD_HAS_WIFI_HOSTED)
        + 1
#endif
#ifdef EG_BUILD_HAS_WIFI_HOTSPOT
        + 1
#endif
#ifdef EG_BUILD_HAS_BLE_NATIVE
        + 1
#endif
#if defined(EG_BUILD_HAS_ETHERNET_NATIVE) || defined(EG_BUILD_HAS_ETHERNET_SPI)
        + 1
#endif
    };
    _Static_assert(count <= EG_CONN_PROVIDER_LIMIT, "too many providers");
    static eg_conn_provider_t providers[count];
    const eg_conn_provider_t *only = NULL;
    size_t n = 0;
#define ADD_PROVIDER(expr) do { const eg_conn_provider_t *p = (expr); \
    if (!p) return ESP_ERR_INVALID_STATE; \
    if (count == 1) only = p; else providers[n++] = *p; } while (0)
#if defined(EG_BUILD_HAS_WIFI_NATIVE) || defined(EG_BUILD_HAS_WIFI_HOSTED)
    ADD_PROVIDER(eg_wifi_provider(&wifi,&connectivity,&network,&capabilities));
#endif
#ifdef EG_BUILD_HAS_WIFI_HOTSPOT
    ADD_PROVIDER(eg_wifi_hotspot_provider(&wifi));
#endif
#ifdef EG_BUILD_HAS_BLE_NATIVE
    ADD_PROVIDER(eg_ble_provider(&ble,&connectivity,&capabilities));
#endif
#ifdef EG_BUILD_HAS_ETHERNET_NATIVE
    ADD_PROVIDER(eg_eth_native_provider(&network,&resources,M_CONNECTIVITY));
#elif defined(EG_BUILD_HAS_ETHERNET_SPI)
    ADD_PROVIDER(eg_eth_spi_provider(&network,&resources,M_CONNECTIVITY));
#endif
#undef ADD_PROVIDER
    return eg_conn_init(&connectivity,count == 1 ? only : providers,count,
        connectivity_board_mask(),&capabilities,&events);
#else
    return eg_conn_init(&connectivity,NULL,0,connectivity_board_mask(),&capabilities,&events);
#endif

}
static int32_t connectivity_stop(void)
{
    return eg_conn_shutdown(&connectivity);
}
#endif

#ifdef EG_BUILD_HAS_NETWORK
static int32_t network_init(void)
{
    /* Metadata only. No adapter, SDK IP stack or event task starts at boot. */
    return eg_net_init(&network, &connectivity, &capabilities, &events);
}
static int32_t network_stop(void)
{
    /* Connection adapters borrow network service during native teardown.
     * Stop them first, before stopping the dependent registry. */
    const esp_err_t err = eg_conn_shutdown(&connectivity);
    return err ? err : eg_net_shutdown(&network);
}
#endif

#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
#ifdef EG_BUILD_HAS_POWER
static esp_err_t management_server_hold(void *ctx,bool acquire)
{
    return acquire?eg_power_request(ctx,M_MANAGEMENT_SERVER,EG_POWER_REQUIRE_NO_SLEEP):
        eg_power_release(ctx,M_MANAGEMENT_SERVER,EG_POWER_REQUIRE_NO_SLEEP);
}
#endif
static int32_t management_server_init(void)
{
    return eg_server_init(&management_server,&network,&connectivity,M_MANAGEMENT_SERVER,
#ifdef EG_BUILD_HAS_POWER
        management_server_hold,&power
#else
        NULL,NULL
#endif
    );
}
static int32_t management_server_stop(void)
{return eg_server_stop(&management_server);}
#endif

#ifdef EG_BUILD_HAS_BATTERY
static int32_t battery_init(void)
{
    const eg_battery_provider_t *provider=NULL;
#ifdef EG_BUILD_HAS_BATTERY_ADC
    provider=eg_battery_adc_provider(&resources,M_BATTERY);
#endif
    return eg_battery_init(&battery,provider,&capabilities,&events);
}
static int32_t battery_stop(void)
{
    return eg_battery_shutdown(&battery);
}
#endif

#if defined(EG_BUILD_HAS_AUTOMATION_DISPATCH) && defined(EG_BUILD_HAS_POWER)
static bool automation_idle_boundary;
#endif
#ifdef EG_BUILD_HAS_POWER
static uint16_t power_sleep_guard(void)
{
    uint16_t blocked=0;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    if(lifecycle.states[M_OTA]!=EG_MANAGER_ACTIVE||!eg_ota_sleep_quiescent(&ota))
        blocked|=EG_POWER_BLOCK_LIFECYCLE;
#endif
    if (!lifecycle.valid || lifecycle.busy || lifecycle.mode!=EG_BOOT_NORMAL ||
        lifecycle.states[M_POWER]!=EG_MANAGER_ACTIVE) blocked|=EG_POWER_BLOCK_LIFECYCLE;
#ifdef EG_BUILD_HAS_CONNECTIVITY
    if (lifecycle.states[M_CONNECTIVITY]!=EG_MANAGER_ACTIVE ||
        !eg_conn_sleep_quiescent(&connectivity)) blocked|=EG_POWER_BLOCK_CONNECTIVITY;
#endif
#ifdef EG_BUILD_HAS_NETWORK
    if (lifecycle.states[M_NETWORK]!=EG_MANAGER_ACTIVE ||
        !eg_net_sleep_quiescent(&network)) blocked|=EG_POWER_BLOCK_NETWORK;
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
    if(lifecycle.states[M_MANAGEMENT_SERVER]!=EG_MANAGER_ACTIVE||
       !eg_server_sleep_quiescent(&management_server))blocked|=EG_POWER_BLOCK_NETWORK;
#endif
#ifdef EG_BUILD_HAS_STORAGE
    if (lifecycle.states[M_STORAGE]!=EG_MANAGER_ACTIVE ||
        !eg_storage_sleep_quiescent(&storage)) blocked|=EG_POWER_BLOCK_STORAGE;
#endif
#ifdef EG_BUILD_HAS_BATTERY
    if (lifecycle.states[M_BATTERY]!=EG_MANAGER_ACTIVE ||
        !eg_battery_sleep_quiescent(&battery)) blocked|=EG_POWER_BLOCK_BATTERY;
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    if (lifecycle.states[M_PRESENTATION]!=EG_MANAGER_ACTIVE ||
        !eg_presentation_sleep_quiescent(&presentation)) blocked|=EG_POWER_BLOCK_PRESENTATION;
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
    if (lifecycle.states[M_TOOLS]!=EG_MANAGER_ACTIVE ||
        !eg_tools_quiescent(&tools)) blocked|=EG_POWER_BLOCK_TOOLS;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION
    if(lifecycle.states[M_AUTOMATION]!=EG_MANAGER_ACTIVE)blocked|=EG_POWER_BLOCK_TOOLS;
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
    else if(automation_idle_boundary){
        if(!eg_automation_dispatch_sleep_ready(&automation,eg_system_uptime_us()))blocked|=EG_POWER_BLOCK_TOOLS;
    }else
#endif
    if(!eg_automation_quiescent(&automation)||(automation.enabled&&automation.count))
        blocked|=EG_POWER_BLOCK_TOOLS;
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
    if(lifecycle.states[M_PERIPHERALS]!=EG_MANAGER_ACTIVE)blocked|=EG_POWER_BLOCK_RESOURCES;
#ifdef EG_BUILD_HAS_PERIPHERAL_POWER
    blocked|=eg_peripheral_power_blockers(&peripherals);
#else
    if(!eg_peripherals_quiescent(&peripherals))blocked|=EG_POWER_BLOCK_RESOURCES;
#endif
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT
    if(lifecycle.states[M_MANAGEMENT]!=EG_MANAGER_ACTIVE || !eg_management_quiescent(&management))
        blocked|=EG_POWER_BLOCK_LIFECYCLE;
#endif
    return blocked;
}

static int32_t power_start(void)
{
    esp_err_t err=eg_power_init(&power,&capabilities,&events);
    if (err!=ESP_OK) return err;
    err=eg_power_sleep_bind(&power,&resources,M_POWER);
    if (err==ESP_OK) err=eg_power_sleep_set_guard(&power,power_sleep_guard);
    if (err==ESP_OK) err=eg_power_set_saving(&power,config.value.power_saving!=0);
    return err; /* lifecycle owns failed-start cleanup */
}
static int32_t power_stop(void)
{
    if (!power.initialized) return ESP_OK; /* fully unwound start failure */
    /* Native init already tried to unwind. Do not implicitly retry failed
     * cleanup; let lifecycle retain dependencies for explicit recovery. */
    if (!power.running && (power.cpu_lock || power.sleep_lock)) return ESP_ERR_INVALID_STATE;
    return eg_power_shutdown(&power);
}
#endif

#ifdef EG_BUILD_HAS_DISPLAY
static int32_t display_init(void)
{
    const eg_display_provider_t *provider=NULL;
#ifdef EG_BUILD_HAS_LCD_SPI
    provider=eg_lcd_spi_provider(&resources,M_DISPLAY);
#endif
#ifdef EG_BUILD_HAS_OLED_SSD1306
    provider=eg_oled_provider(&resources,M_DISPLAY);
#endif
#ifdef EG_BUILD_HAS_LCD_RGB
    provider=eg_lcd_rgb_provider(&resources,M_DISPLAY);
#endif
#ifdef EG_BUILD_HAS_LCD_DSI
    provider=eg_lcd_dsi_provider(&resources,M_DISPLAY);
#endif
    return eg_display_init(&display,provider,&capabilities,&events);
}
static int32_t display_stop(void)
{
    return eg_display_shutdown(&display);
}
#endif

#ifdef EG_BUILD_HAS_TOUCH
static int32_t touch_init(void)
{
    const eg_touch_provider_t *provider=NULL;
#ifdef EG_BUILD_HAS_TOUCH_CAPACITIVE
    provider=eg_touch_i2c_provider(&resources,M_TOUCH);
#endif
#ifdef EG_BUILD_HAS_TOUCH_XPT2046
    provider=eg_touch_spi_provider(&resources,M_TOUCH);
#endif
    return eg_touch_init(&touch,provider,&capabilities,&events);
}
static int32_t touch_stop(void)
{
    return eg_touch_shutdown(&touch);
}
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
static int32_t presentation_init(void)
{
    eg_presentation_config_load(&presentation_config);
    if (presentation_config.status!=EG_CONFIG_DEFAULTS && presentation_config.status!=EG_CONFIG_LOADED)
        ESP_LOGW(TAG,"Presentation settings unavailable: %u, error %" PRId32,
            (unsigned)presentation_config.status,presentation_config.error);
    const eg_backlight_provider_t *lamp=NULL;
#ifdef EG_BUILD_HAS_BACKLIGHT_PWM
    lamp=eg_backlight_pwm_provider(&resources,M_PRESENTATION);
#endif
    return eg_presentation_init(&presentation,&display,&touch,&power,M_PRESENTATION,lamp,
        presentation_config.value);
}
static int32_t presentation_stop(void)
{
    if (!presentation.initialized) return ESP_OK;
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    esp_err_t e=eg_gestures_cancel(&gestures);
    if (e) return e;
#endif
    return eg_presentation_shutdown(&presentation);
}
#endif


#ifdef EG_BUILD_HAS_INPUT
static int32_t input_init(void)
{
    esp_err_t e=eg_input_init(&input,&capabilities,&events);
    if(e)return e;
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    e=eg_buttons_init(&buttons,&input,&resources,M_INPUT);
    if(e)goto failed;
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
    e=eg_rotary_init(&rotary,&input,&resources,M_INPUT);
    if(e)goto failed;
#endif
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    e=eg_gestures_init(&gestures,&input,&touch);
    if(e)goto failed;
#endif
    return ESP_OK;
#if defined(EG_BUILD_HAS_INPUT_BUTTONS) || defined(EG_BUILD_HAS_INPUT_ROTARY) || defined(EG_BUILD_HAS_INPUT_GESTURES)
failed:
    /* No hardware was opened. Roll back software readiness. */
    (void)eg_input_shutdown(&input);
    return e;
#endif
}
static int32_t input_stop(void)
{
#if defined(EG_BUILD_HAS_INPUT_BUTTONS) || defined(EG_BUILD_HAS_INPUT_ROTARY) || defined(EG_BUILD_HAS_INPUT_GESTURES)
    esp_err_t first=ESP_OK,e;
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    if(buttons.initialized){e=eg_buttons_shutdown(&buttons);if(e && !first)first=e;}
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
    if(rotary.initialized){e=eg_rotary_shutdown(&rotary);if(e && !first)first=e;}
#endif
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    if(gestures.initialized){e=eg_gestures_shutdown(&gestures);if(e && !first)first=e;}
#endif
    if(first)return first;
#endif
    return eg_input_shutdown(&input);
}
#endif

#ifdef EG_BUILD_HAS_UI_MANAGER
static eg_ui_t ui;
#ifdef EG_BUILD_HAS_UI_KEYBOARD
static eg_keyboard_t keyboard;
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
static eg_ui_input_t ui_input;
#endif
static int32_t ui_init(void)
{
    esp_err_t err=eg_ui_init(&ui,&tools,&display);
#ifdef EG_BUILD_HAS_ADDON_MANAGER
    if(!err && display.provider && tool_prefs.columns){
        esp_err_t layout=eg_ui_set_grid(&ui,tool_prefs.columns,tool_prefs.rows);
        if(layout)ESP_LOGW(TAG,"Stored grid not usable on board; adaptive grid retained");
    }
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
    if (!err && lifecycle.states[M_INPUT]==EG_MANAGER_ACTIVE) {
        esp_err_t route_err=eg_ui_input_init(&ui_input,&ui,&input,NULL,NULL,NULL);
        if (route_err) ESP_LOGW(TAG,"UI input unavailable: %" PRId32,(int32_t)route_err);
    }
#endif
#ifdef EG_BUILD_HAS_UI_KEYBOARD
    if (!err) {
        esp_err_t keyboard_err=eg_keyboard_init(&keyboard,&capabilities,&events);
        if (keyboard_err) ESP_LOGW(TAG,"Keyboard foundation unavailable: %" PRId32,(int32_t)keyboard_err);
    }
#endif
    return err;
}
static int32_t ui_stop(void)
{
#ifdef EG_GPS
    if(eg_gps.shutdown && eg_gps.shutdown())return ESP_ERR_INVALID_STATE;
    eg_gps_off();
#endif
#ifdef EG_BUILD_HAS_UI_KEYBOARD
    esp_err_t keyboard_err=eg_keyboard_shutdown(&keyboard);
    if (keyboard_err) return keyboard_err;
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
    esp_err_t err=eg_ui_input_shutdown(&ui_input);
    if (err) return err;
#endif
    return eg_ui_shutdown(&ui);
}
#endif

static const eg_manager_t managers[] = {
    {.id=M_PLATFORM, .name="platform", .flags=EG_MANAGER_REQUIRED},
    {.id=M_SYSTEM, .name="system", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_PLATFORM), .init=system_init},
    {.id=M_BOARD, .name="board", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_SYSTEM), .init=board_init},
    {.id=M_RESOURCES, .name="resources", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_BOARD), .init=resources_init,
#ifdef EG_MEMORY_INTERNAL_ROWS
     .stop=resources_stop,
#endif
    },
    {.id=M_CAPABILITIES, .name="capabilities", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_RESOURCES), .init=capabilities_init},
#ifdef EG_BUILD_HAS_MANAGEMENT
    {.id=M_MANAGEMENT,.name="management",.flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES),.optional_dependencies=0
#ifdef EG_BUILD_HAS_MANAGEMENT_TOOLS
        |EG_MANAGER_BIT(M_TOOLS)
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_STORAGE
        |EG_MANAGER_BIT(M_STORAGE)
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
        |EG_MANAGER_BIT(M_AUTOMATION)
#endif
#ifdef EG_BUILD_HAS_OTA_MANAGEMENT
        |EG_MANAGER_BIT(M_OTA)
#endif
     ,.init=management_init,.stop=management_stop},
#endif
#ifdef EG_BUILD_HAS_DISPLAY
    {.id=M_DISPLAY, .name="display", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=display_init, .stop=display_stop},
#endif
#ifdef EG_BUILD_HAS_TOUCH
    {.id=M_TOUCH, .name="touch", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=touch_init, .stop=touch_stop},
#endif
#ifdef EG_BUILD_HAS_INPUT
    {.id=M_INPUT, .name="input", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES)
#ifdef EG_BUILD_HAS_INPUT_GESTURES
        | EG_MANAGER_BIT(M_TOUCH)
#endif
        , .init=input_init, .stop=input_stop},
#endif
#ifdef EG_BUILD_HAS_POWER
    {.id=M_POWER, .name="power", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .start=power_start, .stop=power_stop},
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    {.id=M_PRESENTATION, .name="presentation", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_POWER)|EG_MANAGER_BIT(M_DISPLAY)|EG_MANAGER_BIT(M_TOUCH)
#ifdef EG_BUILD_HAS_INPUT_GESTURES
        |EG_MANAGER_BIT(M_INPUT)
#endif
        , .init=presentation_init, .stop=presentation_stop},
#endif
#ifdef EG_BUILD_HAS_BATTERY
    {.id=M_BATTERY, .name="battery", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_POWER), .init=battery_init, .stop=battery_stop},
#endif
#ifdef EG_BUILD_HAS_NETWORK
    {.id=M_NETWORK, .name="network", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CONNECTIVITY), .init=network_init, .stop=network_stop},
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
    {.id=M_MANAGEMENT_SERVER,.name="management-server",.flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_MANAGEMENT)|EG_MANAGER_BIT(M_NETWORK),
#ifdef EG_BUILD_HAS_POWER
     .optional_dependencies=EG_MANAGER_BIT(M_POWER),
#endif
     .init=management_server_init,.stop=management_server_stop},
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    {.id=M_CONNECTIVITY, .name="connectivity", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=connectivity_init, .stop=connectivity_stop},
#endif
#ifdef EG_BUILD_HAS_STORAGE
    {.id=M_STORAGE, .name="storage", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=storage_init, .stop=storage_stop},
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTICS
    {.id=M_DIAGNOSTICS, .name="diagnostics", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=diagnostics_init},
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
    {.id=M_LOOPBACK, .name="loopback", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_DIAGNOSTICS), .init=loopback_init},
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
    {.id=M_PERIPHERALS, .name="peripherals", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES),
     .optional_dependencies=0
#ifdef EG_BUILD_HAS_POWER
        |EG_MANAGER_BIT(M_POWER)
#endif
     , .init=peripherals_init, .stop=peripherals_stop},
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
    {.id=M_TOOLS, .name="tools", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES),
     .optional_dependencies=0
#ifdef EG_BUILD_HAS_POWER
        |EG_MANAGER_BIT(M_POWER)
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
        |EG_MANAGER_BIT(M_CONNECTIVITY)
#endif
#ifdef EG_BUILD_HAS_NETWORK
        |EG_MANAGER_BIT(M_NETWORK)
#endif
#ifdef EG_BUILD_HAS_STORAGE
        |EG_MANAGER_BIT(M_STORAGE)
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
        |EG_MANAGER_BIT(M_PERIPHERALS)
#endif
        , .init=tools_init, .stop=tools_stop},
#endif
#ifdef EG_BUILD_HAS_OTA
    {.id=M_OTA,.name="ota",.flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES),.init=ota_init,.stop=ota_stop
#if defined(EG_BUILD_HAS_OTA_ACTIVATION) && defined(EG_BUILD_HAS_POWER)
        ,.start=ota_start,.optional_dependencies=EG_MANAGER_BIT(M_POWER)
#endif
    },
#endif
#ifdef EG_BUILD_HAS_AUTOMATION
    {.id=M_AUTOMATION,.name="automation",.flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_TOOLS),.init=automation_init,.stop=automation_stop},
#endif
#ifdef EG_BUILD_HAS_UI_MANAGER
    {.id=M_UI, .name="ui", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_TOOLS)|EG_MANAGER_BIT(M_DISPLAY),
     .optional_dependencies=0
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
        |EG_MANAGER_BIT(M_PRESENTATION)
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
        |EG_MANAGER_BIT(M_INPUT)
#endif
     , .init=ui_init, .stop=ui_stop},
#endif
};

static void observe(const eg_event_t *event, void *context)
{
    (void)context;
    if (event->type == EG_EVENT_MANAGER_STATE &&
        (event->detail == EG_MANAGER_FAILED || event->detail == EG_MANAGER_BLOCKED ||
         event->detail == EG_MANAGER_CLEANUP_FAILED || event->detail == EG_MANAGER_RETAINED)) {
        const char *name = "unknown";
        for (unsigned i = 0; i < sizeof(managers) / sizeof(managers[0]); ++i)
            if (managers[i].id == event->source) name = managers[i].name;
        ESP_LOGE(TAG, "%s state=%u error=%" PRId32,
                 name, (unsigned)event->detail, event->value);
    }
}

#ifdef EG_BUILD_HAS_SERIAL_CONSOLE
#ifdef EG_BUILD_HAS_STORAGE
static void console_storage(void)
{
    eg_storage_volume_info_t info;
    esp_err_t err = eg_storage_volume_info(&storage, 0, &info);
    if (err == ESP_ERR_INVALID_STATE) {
        puts("Storage not initialized");
        return;
    }
    if (err == ESP_ERR_NOT_FOUND) {
        puts("No declared storage volumes");
        return;
    }
    printf("storage ready=%u; event_drops=%" PRIu32 "\n",
           (unsigned)((capabilities.ready & EG_CAP_STORAGE) != 0), events.dropped);
    for (size_t i = 0; i < EG_STORAGE_VOLUME_LIMIT && err == ESP_OK; ++i) {
        if (i) err = eg_storage_volume_info(&storage, i, &info);
        if (err) break;
        printf("id=%u kind=%u state=%u caps=0x%x writable=%u handles=%u"
               " error=%" PRId32 " cleanup=%" PRId32 "\n",
               (unsigned)info.id, (unsigned)info.kind, (unsigned)info.status.state,
               (unsigned)info.capabilities, (unsigned)info.status.writable,
               (unsigned)info.handles, (int32_t)info.status.error, (int32_t)info.status.cleanup_error);
    }
}
#endif

#ifdef EG_BUILD_HAS_CONNECTIVITY
static void console_connections(void)
{
    static const char *const names[]={"sta","ap","ble","ethernet","usb"};
    for(unsigned k=0;k<EG_CONN_KIND_COUNT;++k){
        eg_conn_diag_t d;
        if(eg_conn_diagnostic(&connectivity,k,&d)){puts("Connectivity not initialized");return;}
        printf("%s board=%u compiled=%u occupied=%u ready=%u mode=%u state=%u owners=0x%x"
               " generation=%" PRIu32 " error=%" PRId32 " cleanup=%" PRId32
               " policy=0x%x hardware=0x%x pairwise=0x%x priority=%u\n",
               names[k],(unsigned)d.board,(unsigned)d.compiled,(unsigned)d.occupied,(unsigned)d.ready,
               (unsigned)d.status.mode,(unsigned)d.status.state,(unsigned)d.status.owners,
               d.status.generation,(int32_t)d.status.error,(int32_t)d.status.cleanup_error,
               (unsigned)d.policy,(unsigned)d.hardware,(unsigned)d.pairwise,(unsigned)d.priority);
    }
    printf("event_drops=%" PRIu32 "\n",events.dropped);
#ifdef EG_BUILD_HAS_BLE_NATIVE
    eg_ble_status_t b;
    if(!eg_ble_status(&ble,&b))
        printf("ble operation=%u seen=%u stored=%u dropped=%u native=%" PRId32 " op_error=%" PRId32 "\n",
            (unsigned)b.operation,(unsigned)b.seen,(unsigned)b.stored,(unsigned)b.dropped,
            b.native_error,(int32_t)b.operation_error);
#endif
}
#endif

#ifdef EG_BUILD_HAS_POWER
static void console_power(void)
{
    eg_power_diag_t d;
    if (eg_power_diagnostics(&power,EG_POWER_NO_DEADLINE,&d)!=ESP_OK) {
        puts("Power not initialized");
        return;
    }
    printf("profile=%u saving=%u native=%u freq=%u..%uMHz idle_us=%" PRIu64
           " owners=0x%x/0x%x light=0x%x deep=0x%x idle=0x%x\n",
           (unsigned)d.status.profile,(unsigned)d.status.power_saving,
           (unsigned)d.status.native_ready,(unsigned)d.status.min_freq_mhz,
           (unsigned)d.status.max_freq_mhz,d.status.idle_us,
           (unsigned)d.status.performance_owners,(unsigned)d.status.no_sleep_owners,
           (unsigned)d.light_blockers,(unsigned)d.deep_blockers,(unsigned)d.idle_blockers);
    printf("boot_wake=%u/%u attempts=%u resumes=%u last_mode=%u auto=%u wake=%u/%u"
           " elapsed_valid=%u elapsed_us=%" PRIu64 " entry=%" PRId32 " cleanup=%" PRId32 "\n",
           (unsigned)d.status.boot_wake_reason,(unsigned)d.status.boot_wake_gpio,
           (unsigned)d.sleep.attempts,(unsigned)d.sleep.resumes,
           (unsigned)d.sleep.last_mode,(unsigned)d.sleep.last_automatic,
           (unsigned)d.sleep.last.wake_reason,(unsigned)d.sleep.last.wake_gpio,
           (unsigned)d.sleep.last.elapsed_valid,d.sleep.last.elapsed_us,(int32_t)d.sleep.last.entry_error,(int32_t)d.sleep.last.cleanup_error);
}
#endif

static void console_config(const eg_config_t *pending)
{
    printf("schema=%u status=%u nvs_error=%" PRId32 " writable=%s\n",
           (unsigned)EG_CONFIG_SCHEMA, (unsigned)config.status, config.error,
           eg_config_writable(&config) ? "yes" : "no");
    printf("loaded: boot=%s report=%s; staged: boot=%s report=%s\n",
           config.value.safe_boot ? "safe" : "normal", config.value.boot_report ? "on" : "off",
           pending->safe_boot ? "safe" : "normal", pending->boot_report ? "on" : "off");
#ifdef EG_BUILD_HAS_POWER
    printf("power saving: loaded=%s staged=%s (applies on reboot)\n",
           config.value.power_saving ? "on" : "off",pending->power_saving ? "on" : "off");
#endif
}

#ifdef EG_BUILD_HAS_MANAGEMENT_LOCAL
static void console_management(eg_console_command_t command)
{
    if(lifecycle.states[M_MANAGEMENT]!=EG_MANAGER_ACTIVE){puts("Management unavailable");return;}
    if(!management.policy.enabled){puts("Management denied");return;}
    if(command==EG_CONSOLE_MANAGE_LIST){
        for(size_t i=0;i<eg_management_count(&management);++i){
            const eg_management_operation_t *op=eg_management_at(&management,i);
            printf("%u %s %s input=%u output=%u admission=%u\n",(unsigned)op->id,op->name,
                op->access==EG_MGMT_READ?"read":"write",(unsigned)op->request_size,
                (unsigned)op->response_max,(unsigned)eg_management_availability(&management,op->id,EG_MGMT_LOCAL));
        }
        return;
    }
    const char *name=command==EG_CONSOLE_MANAGE_CAPABILITIES?"capabilities":
        command==EG_CONSOLE_MANAGE_HEALTH?"health":command==EG_CONSOLE_MANAGE_DIAGNOSTICS?"diagnostics":
        command==EG_CONSOLE_MANAGE_TIME?"time":"config";
    eg_management_result_t result;
    eg_management_code_t code=eg_management_local_read(&management,name,&result);
    printf("%s code=%u error=%" PRId32,name,(unsigned)code,(int32_t)result.handler_error);
    if(code==EG_MGMT_OK){
        fputs(" data=",stdout);
        for(unsigned i=0;i<result.value.length;++i)printf("%02x",(unsigned)result.value.bytes[i]);
    }
    puts("");
}
#endif

#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
static bool firmware_restart_requested,firmware_exit_requested;
static bool firmware_console_line(char *line)
{
    const eg_firmware_update_t session={.firmware=&firmware,.network=&network,.lifecycle=&lifecycle,
        .config=&config,.owner=M_OTA,.exit_requested=&firmware_exit_requested,
#ifdef EG_BUILD_HAS_FIRMWARE_SD
        .sd_storage=&storage,
#endif
    };
    return eg_firmware_update_line(line,&session,&firmware_restart_requested);
}
#if !defined(EG_BUILD_HAS_OTA_CONSOLE) && !defined(EG_BUILD_HAS_TOOL_CONSOLE) && !defined(EG_BUILD_HAS_WEB_PANEL) && !defined(EG_BUILD_HAS_AUTOMATION_DISPATCH)
static bool firmware_only_line(char *line,void *ctx){(void)ctx;return firmware_console_line(line);}
static uint32_t firmware_only_wait(void *ctx){(void)ctx;return UINT32_MAX;}
static int32_t firmware_only_close(void *ctx){(void)ctx;return ESP_OK;}
#endif
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
static bool ota_restart_requested;
static bool ota_console_line(char *line)
{
#ifdef EG_BUILD_HAS_OTA_LOCAL
    /* Fixed release pair at the root of an already mounted logical volume.
     * Physical owner task only, no implicit mount, network or activation. */
    if(!strncmp(line,"ota install ",12)){
        const char *v=line+12;
        unsigned volume=0;bool valid=*v!=0;
        for(;*v&&valid;++v){unsigned d=(unsigned)(*v-'0');if(d>9||volume>(254u-d)/10u)valid=false;else volume=volume*10+d;}
        if(!valid||lifecycle.mode!=EG_BOOT_NORMAL||!eg_management_quiescent(&management)||
           !management.policy.enabled||!(management.policy.read_groups&EG_MGMT_GROUP(EG_MGMT_OTA))){
            puts("OTA local install unavailable or invalid volume");
        }else{
            uint8_t scratch[EG_OTA_STREAM_BUFFER_BYTES];eg_ota_stream_result_t result;
            esp_err_t e=eg_ota_local_install(&ota,&storage,M_OTA,(uint8_t)volume,
                "firmware.manifest","firmware.bin",scratch,sizeof(scratch),&result);
            printf("ota install error=%" PRId32 " cleanup=%" PRId32 " token=%" PRIu32 "\n",
                (int32_t)e,(int32_t)result.cleanup_error,result.token);
        }
        fputs("> ",stdout);fflush(stdout);return true;
    }
#endif
    return eg_ota_console_line(line,&management,&ota_management,&ota_restart_requested);
}
#if !defined(EG_BUILD_HAS_TOOL_CONSOLE) && !defined(EG_BUILD_HAS_WEB_PANEL) && !defined(EG_BUILD_HAS_AUTOMATION_DISPATCH)
static bool ota_only_line(char *line,void *ctx){
    (void)ctx;
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_console_line(line))return true;
#endif
    return ota_console_line(line);
}
static uint32_t ota_only_wait(void *ctx){(void)ctx;return UINT32_MAX;}
static int32_t ota_only_close(void *ctx){(void)ctx;return ESP_OK;}
#endif
#endif
#ifdef EG_MEMORY_INTERNAL_ROWS
/* Only an explicitly budgeted serial-console keeps recent heap samples.
 * The normal console, including safe boot, never depends on this workspace. */
static eg_memory_arena_t *history_pool;
static size_t history_index, history_next, history_count;
static eg_grant_token_t history_token;

static bool console_history_open(eg_budget_pool_id_t id)
{
    eg_memory_arena_t *a = eg_memory_service_pool(id);
    if (!a || !a->pool.capacity) return false;
    eg_resource_bounds_t parent = {0}, member;
    for (size_t i = 0; i < a->table->count; ++i) {
        const eg_budget_rule_t *rule = &a->table->rules[i];
        if (!rule->member) {
            if (eg_budget_bounds(rule, a->pool.unit, a->pool.capacity, 0, 1, &parent)
                != EG_GRANT_OK) return false;
            continue;
        }
        if (strcmp(rule->name, "serial-console")) continue;
        eg_budget_row_t *r = &a->rows[i];
        if (r->grant.state != EG_GRANT_EMPTY ||
            eg_budget_bounds(rule, a->pool.unit, parent.target, sizeof(eg_memory_info_t), 1,
                             &member) != EG_GRANT_OK) return false;
        r->operation = 1;
        r->owner = M_RESOURCES;
        r->required = sizeof(eg_memory_info_t);
        r->demand = member.target < parent.minimum ? parent.minimum : member.target;
        if (eg_memory_apply(a) != EG_GRANT_OK) {
            r->demand = r->required = 0;
            return false;
        }
        history_pool = a;
        history_index = i;
        history_token = r->grant.token;
        history_count = history_next = 0;
        return true;
    }
    return false;
}

static void console_history(eg_console_command_t command)
{
    if (command == EG_CONSOLE_STARTED && !history_pool &&
        lifecycle.states[M_RESOURCES] == EG_MANAGER_ACTIVE && !console_history_open(EG_POOL_PSRAM))
        console_history_open(EG_POOL_INTERNAL);
    if (!history_pool) return;
    if (command == EG_CONSOLE_STOPPED) {
        if (eg_memory_release(history_pool, history_index, history_token, true) == EG_GRANT_OK)
            history_pool = NULL;
        return;
    }
    eg_resource_grant_t *grant = &history_pool->rows[history_index].grant;
    if (eg_grant_check(&history_pool->pool, grant, history_token) != EG_GRANT_OK) return;
    eg_memory_info_t *samples = history_pool->blocks[history_index].data;
    size_t count = grant->observed / sizeof(*samples);
    eg_memory_snapshot(&samples[history_next]);
    history_next = (history_next + 1) % count;
    if (history_count < count) ++history_count;
    if (command == EG_CONSOLE_MEMORY) {
        size_t low = SIZE_MAX, largest = SIZE_MAX;
        for (size_t i = 0; i < history_count; ++i) {
            if (samples[i].internal.free < low) low = samples[i].internal.free;
            if (samples[i].internal.largest_free < largest) largest = samples[i].internal.largest_free;
        }
        printf("Last %zu command samples: minimum internal free=%zu largest-block low=%zu\n",
               history_count, low, largest);
    }
}
#endif

static void console_command(eg_console_command_t command, void *context)
{
    eg_config_t *pending = context;
#ifdef EG_MEMORY_INTERNAL_ROWS
    console_history(command);
#endif
    switch (command) {
    case EG_CONSOLE_STARTED:
        if (lifecycle.states[M_CAPABILITIES] == EG_MANAGER_ACTIVE)
            eg_capabilities_set_ready(&capabilities, EG_CAP_SERIAL_CONSOLE, true);
        puts("ESPGeneric local console. Type help.");
        break;
    case EG_CONSOLE_STOPPED:
        eg_capabilities_set_ready(&capabilities, EG_CAP_SERIAL_CONSOLE, false);
        return;
    case EG_CONSOLE_HELP:
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        puts("firmware help - unified firmware update tool");
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
        puts("ota help - local firmware management");
#ifdef EG_BUILD_HAS_OTA_LOCAL
        puts("ota install VOLUME - stage the signed release pair");
#endif
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
        puts("auto help - local automation management");
#endif
        puts("help | status | memory | capabilities | managers | resources\n"
             "config show | config boot normal | config boot safe\n"
             "config report on | config report off | config save | config discard | exit");
#ifdef EG_BUILD_HAS_MANAGEMENT_LOCAL
        puts("manage list | manage capabilities | manage config | manage health | manage diagnostics | manage time");
#endif
#ifdef EG_BUILD_HAS_WEB_PANEL
        puts("panel status | panel begin <cert bytes> <key bytes> | panel cert <hex> | panel key <hex>\n"
             "panel token1 <32 hex> | panel token2 <32 hex> | panel provision [tools] | panel revoke\n"
             "panel tools on|off\n"
             "panel start sta|ap|eth | panel stop | panel clear");
#endif
#ifdef EG_BUILD_HAS_STORAGE
        puts("storage (read-only status)");
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
        puts("connections (read-only status)");
#endif
#ifdef EG_BUILD_HAS_POWER
        puts("power (read-only status) | config powersaving on | config powersaving off");
#endif
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
        puts("tools | tool start <id> [args] | tool bg <id> [args]\n"
             "tool status [run] | tool cancel <run> | tool wake <run>");
#ifdef EG_BUILD_HAS_ADDON_MANAGER
        puts("addons | addon enable <id> | addon disable <id>\n"
             "prefs show | prefs grid <cols> <rows> | prefs save");
#endif
#endif
        break;
    case EG_CONSOLE_STATUS:
        printf("board=%s target=%s boot=%u uptime_us=%" PRIu64 "\n",
               eg_board_info()->id, eg_platform_info()->target,
               (unsigned)lifecycle.mode, eg_system_uptime_us());
        console_config(pending);
        break;
    case EG_CONSOLE_MEMORY: {
        eg_memory_info_t memory;
        eg_memory_snapshot(&memory);
        report_memory(&memory);
        break;
    }
    case EG_CONSOLE_CAPABILITIES: report_capabilities(); break;
    case EG_CONSOLE_MANAGERS:
        for (unsigned i = 0; i < sizeof(managers) / sizeof(managers[0]); ++i) {
            const eg_manager_t *m = &managers[i];
            printf("%s state=%u error=%" PRId32 "\n", m->name,
                   (unsigned)lifecycle.states[m->id], lifecycle.errors[m->id]);
        }
        break;
    case EG_CONSOLE_RESOURCES:
        printf("gpio_mask=0x%" PRIx64 " claims=%u/%u event_drops=%" PRIu32 "\n",
               resources.policy.gpio, (unsigned)resources.count, (unsigned)EG_RESOURCE_LIMIT,
               events.dropped);
#ifdef EG_WORK_MONITOR
        for(unsigned i=0;i<EG_PRESSURE_PAGES;++i){
            uint32_t w[EG_PRESSURE_WORDS];
            if(!eg_work_page(i,w))continue;
            if(i<2)printf("%s capacity=%"PRIu32" reserve=%"PRIu32" usable=%"PRIu32
                " free=%"PRIu32" largest=%"PRIu32" used=%"PRIu32" peak=%"PRIu32
                " grants=%"PRIu32" grant_peak=%"PRIu32" owners=0x%"PRIx32"\n",
                i?"psram":"internal",w[2],w[3],w[4],w[5],w[6],w[7],w[8],w[9],w[10],w[11]);
            if(!i)printf("pressure=0x%"PRIx32" entries=%"PRIu32" recoveries=%"PRIu32
                         " recovering=%"PRIu32"\n",w[12],w[13],w[14],w[15]);
            if(i==2)printf("saving=%"PRIu32" performance=0x%"PRIx32" awake=0x%"PRIx32
                " tools=%"PRIu32" target=%"PRIu32" peak=%"PRIu32" owners=0x%"PRIx32
                " refusals=%"PRIu32" last_reason=%"PRIu32" cache=%"PRIu32
                " cache_peak=%"PRIu32" reclaimed=%"PRIu32"\n",
                w[2],w[3],w[4],w[5],w[13],w[6],w[7],w[8],w[9],w[10],w[11],w[12]);
            if(i==3)printf("targets render=%"PRIu32" refresh=%"PRIu32" input=%"PRIu32
                " interfaces=%"PRIu32" sessions=%"PRIu32" https=%"PRIu32" ota=%"PRIu32
                " automation=%"PRIu32" files=%"PRIu32" cache=%"PRIu32" transfer=%"PRIu32" events=%"PRIu32"\n",
                w[4],w[5],w[6],w[7],w[8],w[9],w[10],w[11],w[12],w[13],w[14],w[15]);
        }
#endif
        break;
    case EG_CONSOLE_STORAGE_STATUS:
#ifdef EG_BUILD_HAS_STORAGE
        console_storage();
#endif
        break;
    case EG_CONSOLE_CONNECTIONS:
#ifdef EG_BUILD_HAS_CONNECTIVITY
        console_connections();
#endif
        break;
    case EG_CONSOLE_POWER:
#ifdef EG_BUILD_HAS_POWER
        console_power();
#endif
        break;
    case EG_CONSOLE_POWER_SAVING_ON:
    case EG_CONSOLE_POWER_SAVING_OFF:
#ifdef EG_BUILD_HAS_POWER
        if (!eg_config_writable(&config)) { puts("Settings read-only"); break; }
        pending->power_saving = command == EG_CONSOLE_POWER_SAVING_ON;
        puts("Staged only; config save applies on next boot");
        console_config(pending);
#endif
        break;
#ifdef EG_BUILD_HAS_MANAGEMENT_LOCAL
    case EG_CONSOLE_MANAGE_LIST: case EG_CONSOLE_MANAGE_CAPABILITIES:
    case EG_CONSOLE_MANAGE_HEALTH: case EG_CONSOLE_MANAGE_DIAGNOSTICS:
    case EG_CONSOLE_MANAGE_TIME: case EG_CONSOLE_MANAGE_CONFIG:
        console_management(command); break;
#endif
    case EG_CONSOLE_CONFIG_SHOW: console_config(pending); break;
    case EG_CONSOLE_BOOT_NORMAL:
    case EG_CONSOLE_BOOT_SAFE:
    case EG_CONSOLE_REPORT_ON:
    case EG_CONSOLE_REPORT_OFF:
        if (!eg_config_writable(&config)) { puts("Settings read-only"); break; }
        if (command == EG_CONSOLE_BOOT_NORMAL || command == EG_CONSOLE_BOOT_SAFE)
            pending->safe_boot = command == EG_CONSOLE_BOOT_SAFE;
        else pending->boot_report = command == EG_CONSOLE_REPORT_ON;
        puts("Staged only; config save applies on next boot");
        console_config(pending);
        break;
    case EG_CONSOLE_SAVE: {
        const eg_config_save_result_t result = eg_config_save(&config, *pending);
        if (result == EG_SAVE_OK) puts("Saved; changes apply next boot");
        else if (result == EG_SAVE_UNCHANGED) puts("Unchanged; no write");
        else printf("Save refused/failed: %u\n", (unsigned)result);
        console_config(pending);
        break;
    }
    case EG_CONSOLE_DISCARD:
        *pending = config.value;
        puts("Staged changes discarded");
        break;
    case EG_CONSOLE_EXIT: puts("Console closed"); fflush(stdout); return;
    default: puts("Invalid command; type help"); break;
    }
    fputs("> ", stdout);
    fflush(stdout);
}
#endif

#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
static bool automation_owner_active(void)
{
    return automation.started&&lifecycle.mode==EG_BOOT_NORMAL&&
        lifecycle.states[M_AUTOMATION]==EG_MANAGER_ACTIVE;
}
static void automation_owner_step(uint64_t now)
{
    uint64_t utc=0;
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    eg_time_status_t t;
    if(lifecycle.states[M_MANAGEMENT]==EG_MANAGER_ACTIVE&&
       eg_time_status(&system_time,now,&t)==ESP_OK&&t.valid)utc=t.epoch_us;
#endif
    esp_err_t e=eg_automation_dispatch_step(&automation,now,utc);
    if(e)ESP_LOGW(TAG,"Automation step failed: %" PRId32,(int32_t)e);
}
static void automation_owner_stop(void)
{
    if(!automation_owner_active())return;
    (void)eg_automation_set_enabled(&automation,false);
    /* Reconcile only the owned token. Do not pump unrelated tools on exit. */
    if(automation.tool_token)(void)eg_automation_service(&automation,eg_system_uptime_us(),0);
}
static void automation_wait(uint64_t due)
{
    uint64_t now=eg_system_uptime_us();
    if(due<=now){vTaskDelay(1);return;}
    if(due==EG_AUTOMATION_NO_DEADLINE){(void)ulTaskNotifyTake(pdTRUE,portMAX_DELAY);return;}
    uint64_t delta=due-now,tick_us=UINT64_C(1000000)/configTICK_RATE_HZ;
    uint64_t ticks=delta/tick_us+(delta%tick_us!=0);
    (void)ulTaskNotifyTake(pdTRUE,ticks>=portMAX_DELAY?portMAX_DELAY-1:(TickType_t)ticks);
}
static void automation_headless_run(void)
{
#ifdef EG_BUILD_HAS_POWER
    bool sleep_failed=false;
    if(lifecycle.states[M_POWER]==EG_MANAGER_ACTIVE)(void)eg_power_activity(&power);
#endif
    while(automation_owner_active()){
        (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
#ifdef EG_BUILD_HAS_MANAGEMENT
        if(lifecycle.states[M_MANAGEMENT]==EG_MANAGER_ACTIVE&&management.result.state==EG_MGMT_PENDING)
            (void)eg_management_pump(&management);
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
        if(management_server.active)(void)eg_server_pump(&management_server);
#endif
        automation_owner_step(eg_system_uptime_us());
        uint64_t due=eg_automation_dispatch_due(&automation);
#ifdef EG_CPU_SLICE_US
        /* A bounded dispatch may leave work even without another timer. */
        if (events.count) { vTaskDelay(1); continue; }
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
        if(management_server.active){vTaskDelay(1);continue;}
#endif
#ifdef EG_BUILD_HAS_POWER
        if(!sleep_failed&&lifecycle.states[M_POWER]==EG_MANAGER_ACTIVE&&power.power_saving){
            automation_idle_boundary=true;
            const int64_t alarm=esp_timer_get_next_alarm();
            uint64_t wake=alarm>0?(uint64_t)alarm:0;
            if(due<wake)wake=due;
            eg_power_diag_t diag;
            esp_err_t e=eg_power_diagnostics(&power,wake,&diag);
            if(!e&&!diag.light_blockers&&diag.status.policy_allows_light_sleep){
                eg_power_idle_result_t idle;
                e=eg_power_idle_step(&power,wake,&idle);
                if(!e&&idle.sleep.resumed){automation_idle_boundary=false;continue;}
                /* No sleep yet: recheck at idle threshold, or after a
                 * bounded SDK-timer deferral. Never poll permanent blockers. */
                uint64_t now=eg_system_uptime_us();
                uint64_t delay=EG_POWER_IDLE_AFTER_US;
                if(diag.status.idle_us<delay)delay-=diag.status.idle_us;
                if(wake>now&&wake-now<delay)delay=wake-now;
                if(delay<1000)delay=1000;
                if(now<=UINT64_MAX-delay&&now+delay<due)due=now+delay;
            }
            automation_idle_boundary=false;
            if(e){sleep_failed=true;ESP_LOGW(TAG,"Automation idle stopped: %" PRId32,(int32_t)e);}
        }
#endif
        automation_wait(due);
    }
    automation_owner_stop();
}
#ifdef EG_BUILD_HAS_SERIAL_CONSOLE
static uint32_t automation_console_wait(void *context)
{
    if(!automation_owner_active()){
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
        return eg_tool_console_wait(context);
#else
        (void)context;return UINT32_MAX;
#endif
    }
    (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    automation_owner_step(eg_system_uptime_us());
#ifdef EG_CPU_SLICE_US
    if (events.count) return 1;
#endif
    uint64_t due=eg_automation_dispatch_due(&automation),now=eg_system_uptime_us();
    if(due==EG_AUTOMATION_NO_DEADLINE)return UINT32_MAX;
    if(due<=now)return 1;
    uint64_t delta=due-now,ms=delta/1000+(delta%1000!=0);
    return ms>=UINT32_MAX?UINT32_MAX-1:(uint32_t)ms;
}
#if !defined(EG_BUILD_HAS_TOOL_CONSOLE) && !defined(EG_BUILD_HAS_WEB_PANEL)
static bool automation_console_line(char *line,void *ctx)
{
    (void)ctx;
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
    if(ota_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
    return eg_automation_console_line(line,&management);
#else
    (void)line;return false;
#endif
}
static int32_t automation_console_close(void *ctx){(void)ctx;return ESP_OK;}
#endif
#endif
#endif

#ifdef EG_BUILD_HAS_UI_SHELL
#define EG_TOUCH_SHELL
#include "eg_shell.h"
static eg_shell_t shell;
static eg_shell_services_t shell_services;
#ifdef EG_BUILD_HAS_UI_MANAGERS
static esp_err_t manager_service(unsigned k,const mg_state_t *v)
{
    (void)k;(void)v;
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    if(k==MG_DISPLAY){
        eg_presentation_config_t cfg=presentation.settings;
        cfg.brightness=v->display.brightness;cfg.timeout_seconds=v->display.timeout;
        esp_err_t e=eg_presentation_configure(&presentation,cfg);
        if(!e){
            shell_services.value[SH_LIGHT]=cfg.brightness;
            shell_services.value[SH_TIMEOUT]=cfg.timeout_seconds;
        }
        return e;
    }
#endif
#ifdef EG_BUILD_HAS_POWER
    if(k==MG_POWER){
        esp_err_t e=eg_power_set_saving(&power,v->saving!=0);
        if(!e)shell_services.value[SH_POWER]=power.power_saving;
        return e;
    }
#endif
    return ESP_ERR_NOT_SUPPORTED;
}
#endif
#ifdef EG_STUDIO_UI
#include "studio.inc"
#endif
static esp_err_t shell_change(void *context,unsigned id)
{
#ifdef EG_STUDIO_UI
    if(id==SH_CONTROLS){studio_end();return ESP_OK;}
    if(id==SH_PANEL)return studio_local();
#endif
    eg_shell_services_t *services=context;
    (void)services;
    (void)id;
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
#ifdef EG_BUILD_HAS_UI_MANAGERS
    if(id==SH_TIMEOUT){
        eg_presentation_config_t cfg=presentation.settings;
        cfg.timeout_seconds=cfg.timeout_seconds==30?60:30;
        esp_err_t e=eg_presentation_configure(&presentation,cfg);
        if(!e)services->value[id]=cfg.timeout_seconds;
        return e;
    }
#endif
    if(id==SH_LIGHT){
        eg_presentation_config_t cfg=presentation.settings;
        cfg.brightness=cfg.brightness>=100?20:cfg.brightness+20;
        if(cfg.brightness>100)cfg.brightness=100;
        esp_err_t err=eg_presentation_configure(&presentation,cfg);
        if(!err)services->value[id]=cfg.brightness;
        return err;
    }
#endif
#ifdef EG_BUILD_HAS_POWER
    if(id==SH_POWER){
        esp_err_t err=eg_power_set_saving(&power,!power.power_saving);
        if(!err)services->value[id]=power.power_saving;
        return err;
    }
#endif
    return ESP_ERR_NOT_SUPPORTED;
}
#endif
#if defined(EG_BUILD_HAS_UI_RENDER) && (!defined(EG_BUILD_HAS_SERIAL_CONSOLE) || defined(EG_TOUCH_SHELL))
static __attribute__((noinline)) void ui_error(const char *operation,esp_err_t error)
{
    ESP_LOGW(TAG,"%s failed: %" PRId32,operation,(int32_t)error);
}
/* The existing app_main task owns presentation, input and tool deadlines.
 * No additional task, timer, queue or full-screen buffer. */
#ifdef EG_BUILD_HAS_UI_INPUT
static void ui_discard_owned_input(void)
{
    eg_input_event_t discarded;
    for(unsigned i=0;i<EG_INPUT_CAPACITY;i++)
        if(eg_input_take(&input,&discarded))break;
}
#ifdef EG_BUILD_HAS_REFERENCE_TOOLS
typedef struct {
    eg_ui_render_t *renderer;uint32_t owned;
#ifdef EG_BUILD_HAS_UI_KEYBOARD
    eg_keyboard_render_t *keys;
    eg_keyboard_modal_t *modal;
    char work[6],value[6]; /* 1..60000 ms, caller-owned until modal detaches */
    uint8_t methods;
#endif
} ui_reference_session_t;
#ifdef EG_BUILD_HAS_UI_KEYBOARD
static void ui_reference_launch(ui_reference_session_t *session,const eg_tool_argument_t *args,uint8_t count)
{
    uint32_t token;
    esp_err_t e=eg_ui_launch(&ui,args,count,eg_system_uptime_us(),&token);
    if(token)session->owned=token;
    session->renderer->action_ready=false; /* require next painted status */
    if(e)ui_error("UI tool start",e);
}
#include "keyboard_reference.h"
static eg_keyboard_layout_request_t ui_keyboard_geometry(uint8_t methods)
{
    return (eg_keyboard_layout_request_t){
        .viewport={.width=display.provider->info.width,.height=display.provider->info.height},
        .font_width=6,.font_height=8,.input_methods=methods};
}
static uint8_t ui_keyboard_methods(void)
{
    uint8_t methods=0;
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    if(gestures.initialized && touch.state==EG_TOUCH_ACTIVE)methods|=EG_KEYBOARD_TOUCH;
#endif
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    if(buttons.active){
        bool select=false,move=false;
        for(uint8_t i=0;i<buttons.count;i++){
            uint16_t code=buttons.bindings[i].code; /* default UI keymap */
            select|=code==1;move|=code==4||code==5;
        }
#ifdef EG_BUILD_HAS_INPUT_ROTARY
        move|=rotary.active;
#endif
        if(select&&move)methods|=EG_KEYBOARD_PHYSICAL;
    }
#endif
    if(methods){
        eg_keyboard_layout_request_t q=ui_keyboard_geometry(methods);
        if(eg_keyboard_render_fits(&q))return methods;
        if(methods== (EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL)){
            q.input_methods=EG_KEYBOARD_PHYSICAL;
            if(eg_keyboard_render_fits(&q))return EG_KEYBOARD_PHYSICAL;
        }
    }
    return 0;
}
static esp_err_t ui_wait_validate(void *context,const char *text,uint16_t length)
{(void)context;return eg_reference_wait_value(text,length)?ESP_OK:ESP_ERR_INVALID_ARG;}
static void ui_reference_keyboard_result(ui_reference_session_t *session)
{
    eg_keyboard_modal_t *m=session->modal;
    if(m->result!=EG_KEYBOARD_MODAL_CONFIRMED)return;
    m->result=EG_KEYBOARD_MODAL_IDLE; /* consume exactly once */
    uint32_t ms=eg_reference_wait_value(session->value,strlen(session->value));
    if(!ms || ui.current!=EG_REF_WAIT)return;
    eg_tool_argument_t argument={.type=EG_TOOL_VALUE_U32,.value.number=ms};
    ui_reference_launch(session,&argument,1);
}
#endif
static esp_err_t ui_reference_action(void *context,uint16_t tool,const eg_input_event_t *event)
{
    ui_reference_session_t *session=context;
    eg_ui_render_t *r=session->renderer;eg_display_region_t button;
    if(tool!=ui.current || !eg_ui_render_run_control(r,&button))return ESP_OK;
    bool select=event->kind==EG_INPUT_RELEASE && event->value==1 && event->source!=EG_INPUT_TOUCH;
    bool tap=event->kind==EG_INPUT_TAP && event->source==EG_INPUT_TOUCH &&
        event->x>=button.x && event->x-button.x<button.width &&
        event->y>=button.y && event->y-button.y<button.height;
    if(select || tap){
#ifdef EG_BUILD_HAS_UI_KEYBOARD
        if(tool==EG_REF_WAIT && session->methods){
            eg_keyboard_layout_request_t geometry=ui_keyboard_geometry(session->methods);
            eg_keyboard_request_t request={.workspace=session->work,.destination=session->value,
                .workspace_capacity=sizeof(session->work),.destination_capacity=sizeof(session->value),
                .maximum=5,.validate=ui_wait_validate,.initial_mode=EG_KEYBOARD_MODE_DIGITS_ONLY};
            esp_err_t e=eg_keyboard_render_open(session->keys,session->modal,&keyboard,&ui_input,&request,&geometry);
            if(!e)r->action_ready=false;
            else ui_error("UI keyboard open",e);
            return ESP_OK;
        }
        ui_reference_launch(session,NULL,0);
#else
        uint32_t token;
        esp_err_t e=eg_ui_launch(&ui,NULL,0,eg_system_uptime_us(),&token);
        if(token)session->owned=token;
        r->action_ready=false; /* do not replay before next painted status */
        if(e)ui_error("UI tool start",e);
#endif
    }
    return ESP_OK;
}
#endif
enum {UI_STARTED_BUTTONS=1,UI_STARTED_ROTARY=2,UI_STARTED_TOUCH=4};
static esp_err_t ui_start_controls(uint8_t *started)
{
    (void)started;
    esp_err_t e=eg_ui_input_start(&ui_input);
    if(e)return e;
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    if(buttons.initialized && buttons.count){e=eg_buttons_start(&buttons);if(e)return e;*started|=UI_STARTED_BUTTONS;}
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
    if(rotary.initialized && rotary.binding){e=eg_rotary_start(&rotary);if(e)return e;*started|=UI_STARTED_ROTARY;}
#endif
#if defined(EG_BUILD_HAS_INPUT_GESTURES) && !defined(EG_BUILD_HAS_PRESENTATION_POWER)
    if(gestures.initialized && touch.provider){e=eg_touch_start(&touch);if(e)return e;*started|=UI_STARTED_TOUCH;}
#endif
    return ESP_OK;
}
static esp_err_t ui_poll_controls(uint8_t *focus,bool *polling)
{
    esp_err_t e;
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    if(buttons.active){
        *polling=true;e=eg_buttons_poll(&buttons,(uint32_t)(eg_system_uptime_us()/1000u));
        if(e && e!=ESP_ERR_NO_MEM)return e;
    }
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
    if(rotary.active){*polling=true;e=eg_rotary_poll(&rotary);if(e && e!=ESP_ERR_NO_MEM)return e;}
#endif
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    if(gestures.initialized && (touch.state==EG_TOUCH_ACTIVE || touch.state==EG_TOUCH_FAULT)){
        *polling=true;e=eg_gestures_poll(&gestures,(uint32_t)(eg_system_uptime_us()/1000u));
        if(e && e!=ESP_ERR_NO_MEM)return e;
    }
#endif
    uint8_t processed;
    e=eg_ui_input_pump(&ui_input,EG_INPUT_CAPACITY,&processed);
    *focus=eg_ui_input_focus(&ui_input);
#ifdef EG_BUILD_HAS_POWER
    if(processed && lifecycle.states[M_POWER]==EG_MANAGER_ACTIVE)(void)eg_power_activity(&power);
#endif
    if(input.count)*polling=true;
    return e;
}
static void ui_stop_controls(uint8_t started)
{
    (void)started;
    esp_err_t e=eg_ui_input_stop(&ui_input);
    if(e){ui_error("UI router stop",e);return;}
    ui_discard_owned_input();
#ifdef EG_BUILD_HAS_INPUT_GESTURES
    if(gestures.initialized){
        e=eg_gestures_cancel(&gestures);
        if(e)ui_error("Gesture stop",e);
        ui_discard_owned_input();
    }
#endif
#ifdef EG_BUILD_HAS_INPUT_BUTTONS
    if(started&UI_STARTED_BUTTONS){
        e=eg_buttons_stop(&buttons);
        if(e==ESP_ERR_NO_MEM){ui_discard_owned_input();e=eg_buttons_stop(&buttons);}
        if(e)ui_error("Button stop",e);
        ui_discard_owned_input();
    }
#endif
#ifdef EG_BUILD_HAS_INPUT_ROTARY
    if(started&UI_STARTED_ROTARY){
        e=eg_rotary_stop(&rotary);
        if(e==ESP_ERR_NO_MEM){ui_discard_owned_input();e=eg_rotary_stop(&rotary);}
        if(e)ui_error("Encoder stop",e);
        ui_discard_owned_input();
    }
#endif
#if defined(EG_BUILD_HAS_INPUT_GESTURES) && !defined(EG_BUILD_HAS_PRESENTATION_POWER)
    if(started&UI_STARTED_TOUCH){
        e=eg_touch_stop(&touch);
        if(e)ui_error("Touch stop",e);
    }
#endif
}
#endif
static bool ui_run(void)
{
    eg_ui_status_t status;
    if(eg_ui_status(&ui,&status) || !status.available)return false;
    eg_ui_render_t renderer={0};
#ifdef EG_LIMIT_RENDER_MAX
    uint8_t scratch[EG_LIMIT_RENDER_MAX];
#else
    uint8_t scratch[EG_UI_RENDER_SCRATCH];
#endif
#ifdef EG_BUILD_HAS_UI_KEYBOARD
    eg_keyboard_render_t keyboard_renderer={0};
    eg_keyboard_modal_t keyboard_modal={0};
#endif
    esp_err_t e=eg_ui_render_init(&renderer,&ui,&display);
    if(e)return false;
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    if(lifecycle.states[M_PRESENTATION]!=EG_MANAGER_ACTIVE)return false;
    e=eg_presentation_resume(&presentation);
#else
    e=eg_display_start(&display);
#endif
    if(e){ui_error("UI display start",e);return false;}
#if defined(EG_BUILD_HAS_REFERENCE_TOOLS) && defined(EG_BUILD_HAS_UI_INPUT)
    ui_reference_session_t session={.renderer=&renderer
#ifdef EG_BUILD_HAS_UI_KEYBOARD
        ,.keys=&keyboard_renderer,.modal=&keyboard_modal
#endif
    };
    if(ui_input.initialized){
        eg_ui_render_actions(&renderer,true);
        ui_input.view=ui_reference_action;ui_input.context=&session;
    }
#endif
#ifdef EG_TOUCH_SHELL
    bool interactive=ui_input.initialized && touch.provider &&
        display.provider->info.width>=128 && display.provider->info.height>=64;
    if(interactive){
        shell_services=(eg_shell_services_t){.battery=-1,.history_limit=6,
            .screens={SH_HOME,SH_FAVORITES,SH_STATUS},.screen_count=3,.double_ms=300};
        for(unsigned i=0;i<SH_CONTROLS;i++)shell_services.value[i]=-1;
#ifdef EG_BUILD_HAS_UI_MANAGERS
        shell_services.manager=&ui_managers;
#ifdef EG_INSPECTOR
        inspector_start();
#ifdef EG_GPS
        gps_configure();
        if(eg_gps.power){shell_services.value[SH_GPS]=0;shell_services.writable|=1u<<SH_GPS;}
#endif
        shell_services.inspector=&inspector;
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
        ui_managers.live.display=(mg_display_t){.brightness=presentation.settings.brightness,
            .timeout=presentation.settings.timeout_seconds};
        shell_services.value[SH_TIMEOUT]=presentation.settings.timeout_seconds;
        shell_services.writable|=1u<<SH_TIMEOUT;
#endif
#endif
        shell_services.change=shell_change;
        shell_services.context=&shell_services;
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
        if(presentation.lamp){
            shell_services.value[SH_LIGHT]=presentation.settings.brightness;
            shell_services.writable|=1u<<SH_LIGHT;
        }
#endif
#ifdef EG_BUILD_HAS_POWER
        if(lifecycle.states[M_POWER]==EG_MANAGER_ACTIVE){
            shell_services.value[SH_POWER]=power.power_saving;
            shell_services.writable|=1u<<SH_POWER;
        }
#endif
#ifdef EG_STUDIO_UI
        studio_open();
#endif
        eg_shell_init(&shell,&ui_input,&keyboard,&keyboard_modal,&keyboard_renderer,&shell_services);
    }
#endif
    bool first=true;
#if defined(EG_WORK_MONITOR) && defined(EG_BUILD_HAS_POWER) && defined(EG_LIMIT_REFRESH_MAX)
    uint64_t paint_start=eg_system_uptime_us();
    bool boost=eg_power_paint(&power,M_UI,true)==ESP_OK;
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
    bool controls_owned=false;
    uint8_t started=0;
#endif
    do {
        uint8_t focus=EG_UI_RENDER_NO_FOCUS;
        bool polling=false,pending=false;
#ifdef EG_BUILD_HAS_UI_INPUT
        if(ui_input.active){e=ui_poll_controls(&focus,&polling);if(e)break;}
#if defined(EG_BUILD_HAS_UI_KEYBOARD) && defined(EG_BUILD_HAS_REFERENCE_TOOLS)
#ifdef EG_TOUCH_SHELL
        if(!interactive)
#endif
        ui_reference_keyboard_result(&session);
#endif
#endif
        (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
#ifdef EG_BUILD_HAS_MANAGEMENT
        if(lifecycle.states[M_MANAGEMENT]==EG_MANAGER_ACTIVE && management.result.state==EG_MGMT_PENDING)
            (void)eg_management_pump(&management);
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
#ifdef EG_STUDIO_UI
        if(interactive)studio_tick();
#endif
        if(management_server.active)(void)eg_server_pump(&management_server);
#endif
        uint64_t now=eg_system_uptime_us();
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
        if(automation_owner_active())automation_owner_step(now);
        else
#endif
        if(eg_tools_next_due(&tools)<=now){
            esp_err_t tool_error=eg_tools_pump(&tools,now);
            if(tool_error)ui_error("Tool step",tool_error);
        }
#ifdef EG_BUILD_HAS_UI_KEYBOARD
#ifdef EG_TOUCH_SHELL
        if(interactive){
#if defined(EG_BUILD_HAS_UI_MANAGERS) && defined(EG_WORK_MONITOR)
            shell_services.pressure=eg_work_pressure();
#endif
            eg_shell_update(&shell,now);
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
            if(presentation.lamp && presentation.state==EG_PRESENTATION_VISIBLE){
                eg_presentation_config_t cfg=presentation.settings;
                uint8_t desired=shell.sleeping?0:(uint8_t)shell_services.value[SH_LIGHT];
                if(cfg.brightness!=desired){
                    cfg.brightness=desired;
                    e=eg_presentation_configure(&presentation,cfg);
                    if(e)break;
                }
            }
#endif
            session.owned=shell.owned;
        }
        if(interactive && !ui_input.modal)
            e=eg_shell_packet(&shell,&display,scratch,sizeof(scratch),&pending);
        else
#endif
        e=eg_keyboard_render_step(&keyboard_renderer,&keyboard_modal,&renderer,focus,
            EG_UI_RENDER_PACKET_LIMIT,scratch,sizeof(scratch),&pending);
#else
        e=eg_ui_render_step(&renderer,focus,EG_UI_RENDER_PACKET_LIMIT,scratch,sizeof(scratch),&pending);
#endif
        if(e)break;
        if(display.state!=EG_DISPLAY_ACTIVE){e=ESP_ERR_INVALID_STATE;break;}
#if defined(EG_WORK_MONITOR) && defined(EG_BUILD_HAS_POWER) && defined(EG_LIMIT_REFRESH_MAX)
        if(boost && (!pending || eg_system_uptime_us()-paint_start>=250000 || eg_work_pressure())){
            e=eg_power_paint(&power,M_UI,false);
            if(e)break;
            boost=false;
        }
#endif
        if(first && !pending){
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
            e=eg_presentation_reveal(&presentation);if(e)break;
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
            if(ui_input.initialized){
                e=ui_start_controls(&started);controls_owned=ui_input.active;
                if(e)break;
#if defined(EG_BUILD_HAS_UI_KEYBOARD) && defined(EG_BUILD_HAS_REFERENCE_TOOLS)
                session.methods=ui_keyboard_methods();
                if(session.methods)eg_ui_render_argument_action(&renderer,EG_REF_WAIT);
#endif
                polling=true;
            }
#endif
            first=false;
        }
        /* Only redraw packets, real input sampling or tool deadlines wake
         * this task. Static display-only sessions block without busy polling.
         * Owner notification is reserved for future external frontends. */
        uint64_t due=eg_tools_next_due(&tools);
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
        if(automation_owner_active())due=eg_automation_dispatch_due(&automation);
#endif
        now=eg_system_uptime_us();
        if(pending || polling || events.count || due<=now
#ifdef EG_GPS
           || eg_gps.clients
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
           || management_server.active
#endif
        )vTaskDelay(1);
        else if(due!=EG_TOOL_NO_DEADLINE){
            uint64_t delta=due-now;
            uint64_t tick_us=UINT64_C(1000000)/configTICK_RATE_HZ;
            uint64_t ticks=delta/tick_us+(delta%tick_us!=0);
            TickType_t wait=ticks>=portMAX_DELAY?portMAX_DELAY-1:(TickType_t)ticks;
            (void)ulTaskNotifyTake(pdTRUE,wait?wait:1);
        }else (void)ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    }while(true);
#if defined(EG_WORK_MONITOR) && defined(EG_BUILD_HAS_POWER) && defined(EG_LIMIT_REFRESH_MAX)
    if(boost && eg_power_paint(&power,M_UI,false))ESP_LOGW(TAG,"UI performance hold retained");
#endif
#ifdef EG_STUDIO_UI
    studio_close();
#endif
    ESP_LOGW(TAG,"UI session stopped: %" PRId32,(int32_t)e);
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
    automation_owner_stop();
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
    if(management_server.active)(void)eg_server_stop(&management_server);
#endif
#ifdef EG_BUILD_HAS_UI_INPUT
#ifdef EG_BUILD_HAS_UI_KEYBOARD
#ifdef EG_LOCK
    if(shell.services)eg_shell_secure_stop(&shell);
#endif
    /* Close before owner-local presentation and caller buffers expire. */
    (void)eg_keyboard_modal_close(&keyboard_modal);
#endif
    if(controls_owned)ui_stop_controls(started);
#ifdef EG_BUILD_HAS_REFERENCE_TOOLS
#ifdef EG_TOUCH_SHELL
    ui_input.shell=false;
#endif
    ui_input.view=NULL;ui_input.context=NULL;
    eg_tool_status_t owned;
    if(session.owned && eg_tools_query(&tools,session.owned,&owned)){
        e=owned.state==EG_TOOL_RUNNING?eg_tools_cancel_run(&tools,session.owned):owned.cleanup_error;
        if(e)ui_error("UI tool cleanup",e);
    }
#endif
#endif
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    e=eg_presentation_suspend(&presentation);
#else
    e=eg_display_stop(&display);
#endif
    if(e)ui_error("UI display cleanup",e);
    return true; /* do not silently enter automatic power idle after a session fault */
}
#endif

#if defined(EG_BUILD_HAS_TOOL_CONSOLE) && defined(EG_BUILD_HAS_ADDON_MANAGER)
static bool tools_and_addons_line(char *line,void *context)
{
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
    if(ota_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
    if(eg_automation_console_line(line,&management))return true;
#endif
#ifdef EG_BUILD_HAS_UI_MANAGERS
    if(!strcmp(line,"manager status")){
        printf("Manager revision=%lu blocked=%lx\n",(unsigned long)ui_managers.revision,(unsigned long)ui_managers.blocked);
        return true;
    }
    if(!strncmp(line,"manager tool ",13)){
        unsigned id=0;
        const char *p=line+13;
        while(*p>='0' && *p<='9' && id<=UINT16_MAX)id=id*10u+(*p++-'0');
        if(!id || id>UINT16_MAX || *p!=' ' || (p[1]!='0' && p[1]!='1') || p[2] ||
           !eg_tools_find(&tools,id) || ui_managers.editing || !eg_config_writable(&config)){
            puts("Manager refused");return true;
        }
        bool enabled=p[1]=='1';
        eg_managers_begin(&ui_managers,MG_POLICY);
        bool change=eg_managers_disabled(&ui_managers.draft.policy,id)==(enabled!=0);
        bool ok=(!change || eg_managers_toggle(&ui_managers,id)) &&
            !eg_managers_commit(&ui_managers,ui_managers.expected,true);
        if(!ok)eg_managers_cancel(&ui_managers);
        puts(ok?"Manager saved":"Manager refused");return true;
    }
    uint32_t mask_before=tool_prefs.disabled_addons;
    if(eg_addon_console_line(line,&addons,&saved_tool_prefs,&config)){
        if(mask_before!=tool_prefs.disabled_addons)ui_managers.revision++;
        return true;
    }
#else
    if(eg_addon_console_line(line,&addons,&saved_tool_prefs,&config))return true;
#endif
    return eg_tool_console_line(line,context);
}
#endif

#if (defined(EG_BUILD_HAS_AUTOMATION_MANAGEMENT) || defined(EG_BUILD_HAS_OTA_CONSOLE) || defined(EG_BUILD_HAS_FIRMWARE_UPDATE)) && defined(EG_BUILD_HAS_TOOL_CONSOLE) && !defined(EG_BUILD_HAS_ADDON_MANAGER) && !defined(EG_BUILD_HAS_WEB_PANEL)
static bool automation_and_tools_line(char *line,void *ctx)
{
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
    if(ota_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
    if(eg_automation_console_line(line,&management))return true;
#endif
    return eg_tool_console_line(line,ctx);
}
#endif
#if defined(EG_BUILD_HAS_WEB_PANEL) && defined(EG_BUILD_HAS_SERIAL_CONSOLE)
typedef struct {
    eg_panel_console_t panel;
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
    eg_tool_console_t tool;
#endif
} eg_panel_session_t;
static bool panel_session_line(char *line,void *ctx)
{
    eg_panel_session_t *s=ctx;
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
    if(ota_console_line(line))return true;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_MANAGEMENT
    if(eg_automation_console_line(line,&management))return true;
#endif
    if(eg_panel_console_line(line,&s->panel))return true;
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
#ifdef EG_BUILD_HAS_ADDON_MANAGER
    return tools_and_addons_line(line,&s->tool);
#else
    return eg_tool_console_line(line,&s->tool);
#endif
#else
    return false;
#endif
}
static uint32_t panel_session_wait(void *ctx)
{
    eg_panel_session_t *s=ctx;uint32_t ms=eg_panel_console_wait(&s->panel);
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
    uint32_t tool_ms=automation_console_wait(&s->tool);
#else
    uint32_t tool_ms=automation_console_wait(NULL);
#endif
    if(tool_ms<ms)ms=tool_ms;
#elif defined(EG_BUILD_HAS_TOOL_CONSOLE)
    uint32_t tool_ms=eg_tool_console_wait(&s->tool);
    if(tool_ms<ms)ms=tool_ms;
#endif
    return ms;
}
static int32_t panel_session_close(void *ctx)
{
    eg_panel_session_t *s=ctx;esp_err_t e=eg_panel_console_close(&s->panel);
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
    esp_err_t tool_error=eg_tool_console_close(&s->tool);
    if(!e)e=tool_error;
#endif
    return e;
}
#endif

void app_main(void)
{
    const eg_platform_info_t *platform = eg_platform_info();
    eg_config_load(&config);
    ESP_LOGI(TAG, "ESPGeneric %s (%s) schema=%u status=%u error=%" PRId32 " safe=%s",
             platform->target, platform->architecture, (unsigned)EG_CONFIG_SCHEMA,
             (unsigned)config.status, config.error,
             eg_config_safe_requested(&config) ? "yes" : "no");
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    void *trial_guard=NULL;
    esp_err_t trial_arm=eg_firmware_trial_arm(&trial_guard);
    if(trial_arm)ESP_LOGW(TAG,"Automatic trial deadline unavailable: %" PRId32,(int32_t)trial_arm);
#endif
    eg_events_init(&events);
    eg_events_subscribe(&events, EG_EVENT_MANAGER_STATE, observe, NULL);
    if (!eg_lifecycle_init(&lifecycle, managers, sizeof(managers) / sizeof(managers[0]), &events))
        ESP_LOGE(TAG, "Invalid manager registry");
    const eg_boot_mode_t mode = eg_lifecycle_boot(&lifecycle, eg_config_safe_requested(&config));
    report_runtime();
#if defined(EG_BUILD_HAS_OTA_ACTIVATION) || defined(EG_BUILD_HAS_OTA_SINGLE)
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    esp_err_t fw_result=eg_firmware_ab_bind(&firmware,&ota);
#else
    esp_err_t fw_result=eg_firmware_single_bind(&firmware);
#endif
    eg_firmware_status_t fw_status;
    if(!fw_result&&!eg_firmware_status(&firmware,&fw_status)&&fw_status.phase==EG_FW_TRIAL)
        ESP_LOGW(TAG,"OTA trial pending: explicit healthy acceptance required; reset rolls back if unconfirmed");
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(trial_guard){
        /* Existing main task only. Four samples across three seconds, with the
         * one-shot trial deadline still armed during lifecycle/health checks. */
        bool healthy=!fw_result&&!eg_firmware_status(&firmware,&fw_status)&&fw_status.phase==EG_FW_TRIAL;
        for(unsigned i=0;healthy&&i<4;++i){
            eg_memory_info_t memory;eg_memory_snapshot(&memory);
            healthy=eg_firmware_update_health_sample(&lifecycle,&config,memory.internal.free,memory.internal.largest_free);
            if(healthy&&i<3)vTaskDelay(pdMS_TO_TICKS(1000));
        }
        if(healthy){
            esp_err_t e=eg_firmware_trial_disarm(trial_guard);
            if(!e){
                const eg_firmware_health_t evidence={EG_FW_CHECK_SELF_TEST,EG_FW_CHECK_SELF_TEST,0};
                e=eg_firmware_accept(&firmware,&lifecycle,&evidence);
            }
            if(e){ESP_LOGE(TAG,"Automatic trial acceptance failed: %" PRId32,(int32_t)e);healthy=false;}
            else ESP_LOGI(TAG,"Firmware trial accepted after bounded health checks");
        }
        if(!healthy){
            ESP_LOGW(TAG,"Firmware trial failed; leaving trial unaccepted and restarting");
            if(!fw_result)(void)eg_firmware_reject(&firmware,&lifecycle);
            /* The timer remains armed on failed health samples; after an
             * acceptance/stop failure fall back to an explicit reboot. */
            (void)eg_lifecycle_shutdown(&lifecycle);
            esp_restart();return;
        }
    }
#endif
    if (mode == EG_BOOT_SAFE) {
        ESP_LOGE(TAG, "Safe boot: check manager cleanup");
    } else {
        ESP_LOGI(TAG, "Boot %s; free heap: %" PRIu32 " bytes; uptime: %" PRIu64 " us",
                 mode == EG_BOOT_NORMAL ? "complete" : "degraded",
                 esp_get_free_heap_size(), eg_system_uptime_us());
    }
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
    if(mode==EG_BOOT_NORMAL&&lifecycle.states[M_AUTOMATION]==EG_MANAGER_ACTIVE){
        esp_err_t e=eg_automation_start(&automation,eg_system_uptime_us());
        if(e)ESP_LOGW(TAG,"Automation start failed: %" PRId32,(int32_t)e);
    }
#endif
#ifdef EG_BUILD_HAS_SERIAL_CONSOLE
#ifdef EG_TOUCH_SHELL
    /* A verified touch presentation owns the foreground on a normal boot.
     * No concurrent console consumer. Safe/degraded boots retain recovery. */
    if(mode==EG_BOOT_NORMAL && lifecycle.states[M_UI]==EG_MANAGER_ACTIVE &&
       touch.provider && display.provider && ui_run())return;
#endif
    /* Explicit build opt-in; usable even after a safe boot. No new task. */
    eg_config_t pending = config.value;
#ifdef EG_BUILD_HAS_WEB_PANEL
    eg_panel_session_t session={.panel={.server=&management_server,.management=&management,
        .auth=&management_auth,.config=&config}
#ifdef EG_BUILD_HAS_TOOL_CONSOLE
        ,.tool={.tools=&tools,.events=&events,.now=eg_system_uptime_us}
#endif
    };
    const eg_console_hooks_t hooks={
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        .stop_requested=&firmware_exit_requested,
#endif
        .line=panel_session_line,.wait_ms=panel_session_wait,
        .close=panel_session_close,.context=&session};
    const int32_t error=eg_console_run_cooperative(console_command,&pending,&hooks);
#elif defined(EG_BUILD_HAS_TOOL_CONSOLE)
    eg_tool_console_t session={.tools=&tools,.events=&events,.now=eg_system_uptime_us};
    const eg_console_hooks_t hooks={
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        .stop_requested=&firmware_exit_requested,
#endif

#ifdef EG_BUILD_HAS_ADDON_MANAGER
                                    .line=tools_and_addons_line,
#elif defined(EG_BUILD_HAS_AUTOMATION_MANAGEMENT) || defined(EG_BUILD_HAS_OTA_CONSOLE) || defined(EG_BUILD_HAS_FIRMWARE_UPDATE)
                                    .line=automation_and_tools_line,
#else
                                    .line=eg_tool_console_line,
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
                                    .wait_ms=automation_console_wait,
#else
                                    .wait_ms=eg_tool_console_wait,
#endif
                                    .close=eg_tool_console_close,.context=&session};
    const int32_t error=eg_console_run_cooperative(console_command,&pending,&hooks);
#elif defined(EG_BUILD_HAS_AUTOMATION_DISPATCH)
    const eg_console_hooks_t hooks={
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        .stop_requested=&firmware_exit_requested,
#endif
        .line=automation_console_line,.wait_ms=automation_console_wait,
        .close=automation_console_close};
    const int32_t error=eg_console_run_cooperative(console_command,&pending,&hooks);
#elif defined(EG_BUILD_HAS_OTA_CONSOLE)
    const eg_console_hooks_t hooks={
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        .stop_requested=&firmware_exit_requested,
#endif
        .line=ota_only_line,.wait_ms=ota_only_wait,.close=ota_only_close};
    const int32_t error=eg_console_run_cooperative(console_command,&pending,&hooks);
#elif defined(EG_BUILD_HAS_FIRMWARE_UPDATE)
    const eg_console_hooks_t hooks={
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
        .stop_requested=&firmware_exit_requested,
#endif
        .line=firmware_only_line,.wait_ms=firmware_only_wait,.close=firmware_only_close};
    const int32_t error=eg_console_run_cooperative(console_command,&pending,&hooks);
#else
    const int32_t error = eg_console_run(console_command, &pending);
#endif
    if (error) ESP_LOGE(TAG, "Console unavailable: %" PRId32, error);
#ifdef EG_BUILD_HAS_FIRMWARE_UPDATE
    if(firmware_restart_requested){
        if(!error&&eg_firmware_restart_ready(&firmware)&&eg_lifecycle_shutdown(&lifecycle))esp_restart();
        ESP_LOGE(TAG,"Firmware restart refused: cleanup or boot selection failed");
        return;
    }
#endif
#ifdef EG_BUILD_HAS_OTA_CONSOLE
    if(ota_restart_requested&&!error&&eg_ota_manage_restart_ready(&ota_management)){
        if(eg_lifecycle_shutdown(&lifecycle))esp_restart();
        ESP_LOGE(TAG,"OTA restart refused: manager cleanup failed");
        return; /* never continue using partially stopped managers */
    }
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
    if(error)automation_owner_stop();
    else if(automation_owner_active())automation_headless_run();
#endif
#else
#ifdef EG_BUILD_HAS_UI_RENDER
    if(mode!=EG_BOOT_SAFE && lifecycle.states[M_UI]==EG_MANAGER_ACTIVE && ui_run())return;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION_DISPATCH
    if(automation_owner_active()){automation_headless_run();return;}
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT_HTTP
    while(management_server.active){
        (void)eg_server_pump(&management_server);
        if(management_server.active)vTaskDelay(1);
    }
#endif
#ifdef EG_BUILD_HAS_POWER
    if (mode == EG_BOOT_NORMAL && config.value.power_saving &&
        lifecycle.states[M_POWER] == EG_MANAGER_ACTIVE) {
        const esp_err_t error=eg_power_run_idle(&power);
        if (error!=ESP_OK) ESP_LOGW(TAG,"Power idle stopped: %" PRId32,(int32_t)error);
    }
#endif
#endif
}
