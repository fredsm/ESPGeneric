#include "sdkconfig.h"
#include "single_layout.h"
#include "recovery_policy.h"
#include "recovery_identity.h"
#include "eg_ota_crypto.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "esp_app_desc.h"
#include "esp_image_format.h"
#include "esp_system.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "mbedtls/sha256.h"
#include <stdio.h>
#include <string.h>

static bool factory_selected(const esp_partition_t *factory)
{
    return eg_single_is(esp_ota_get_running_partition(),factory)&&
           eg_single_is(esp_ota_get_boot_partition(),factory);
}
static bool receive(void *data,size_t len)
{
    uint8_t *p=data;
    while(len){
        int n=uart_read_bytes(UART_NUM_0,p,len,pdMS_TO_TICKS(10000));
        if(n<=0)return false;
        p+=n;len-=(size_t)n;
    }
    return true;
}
static void reply(const char *s){puts(s);fflush(stdout);}
static esp_err_t authenticated(const uint8_t *m,eg_rec_info_t *info)
{
    if(!eg_rec_parse(m,EG_REC_MANIFEST_BYTES,eg_recovery_compatibility,info))return ESP_ERR_INVALID_VERSION;
    return eg_ota_verify_signature(m,EG_REC_SIGNED_BYTES,m+EG_REC_SIGNED_BYTES);
}
static esp_err_t install(const esp_partition_t *factory,const esp_partition_t *app,nvs_handle_t nvs)
{
    if(!factory_selected(factory))return ESP_ERR_INVALID_STATE;
    uint8_t manifest[EG_REC_MANIFEST_BYTES],prior[EG_REC_MANIFEST_BYTES];
    eg_rec_info_t info,previous;
    reply("EG manifest");
    if(!receive(manifest,sizeof(manifest)))return ESP_ERR_TIMEOUT;
    esp_err_t e=authenticated(manifest,&info);
    if(e)return e;
    size_t len=sizeof(prior);
    e=nvs_get_blob(nvs,"checkpoint",prior,&len);
    bool existing=e==ESP_OK;
    if(existing){
        if(len!=sizeof(prior)||(e=authenticated(prior,&previous)))return ESP_ERR_INVALID_STATE;
    }else if(e!=ESP_ERR_NVS_NOT_FOUND)return e;
    if(!eg_rec_admit(manifest,&info,eg_recovery_minimum,existing?prior:NULL))return ESP_ERR_INVALID_VERSION;
    /* Durable authenticated checkpoint before any erase. Never erase NVS on error. */
    if(!existing||memcmp(prior,manifest,EG_REC_SIGNED_BYTES)){
        e=nvs_set_blob(nvs,"checkpoint",manifest,sizeof(manifest));if(e)return e;
        e=nvs_commit(nvs);if(e)return e;
    }
    uint8_t scratch[EG_REC_CHUNK],digest[32];
    esp_ota_handle_t handle=0;
    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    if(mbedtls_sha256_starts(&hash,0)){mbedtls_sha256_free(&hash);return ESP_FAIL;}
    uint32_t offset=0;
    while(offset<info.bytes){
        size_t n=info.bytes-offset;
        if(n>sizeof(scratch))n=sizeof(scratch);
        reply("EG chunk");
        if(!receive(scratch,n)){e=ESP_ERR_TIMEOUT;goto done;}
        if(!factory_selected(factory)){e=ESP_ERR_INVALID_STATE;goto done;}
        if(!offset){
            esp_image_header_t h;memcpy(&h,scratch,sizeof(h));
#if CONFIG_IDF_TARGET_ESP32S3
            const esp_chip_id_t chip=ESP_CHIP_ID_ESP32S3;
#else
            const esp_chip_id_t chip=ESP_CHIP_ID_ESP32P4;
#endif
            if(h.magic!=ESP_IMAGE_HEADER_MAGIC||!h.segment_count||h.segment_count>ESP_IMAGE_MAX_SEGMENTS||
                h.hash_appended!=1||h.chip_id!=chip){e=ESP_ERR_OTA_VALIDATE_FAILED;goto done;}
            e=esp_ota_begin(app,OTA_WITH_SEQUENTIAL_WRITES,&handle);
            if(e||!handle){if(!e)e=ESP_ERR_INVALID_STATE;goto done;}
        }
        e=esp_ota_write(handle,scratch,n);if(e)goto done;
        if(mbedtls_sha256_update(&hash,scratch,n)){e=ESP_FAIL;goto done;}
        offset+=(uint32_t)n;
    }
    if(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,manifest+52,32)){e=ESP_ERR_INVALID_CRC;goto done;}
    e=esp_ota_end(handle);handle=0;if(e)goto done;
    esp_partition_pos_t pos={.offset=app->address,.size=info.bytes};
    esp_image_metadata_t metadata;
    e=esp_image_get_metadata(&pos,&metadata);if(e)goto done;
    if(metadata.image_len!=info.bytes){e=ESP_ERR_INVALID_SIZE;goto done;}
    esp_app_desc_t desc;uint16_t version[3];
    e=esp_ota_get_partition_description(app,&desc);if(e)goto done;
    if(!eg_rec_version(desc.version,sizeof(desc.version),version)||memcmp(version,info.version,sizeof(version))){
        e=ESP_ERR_INVALID_VERSION;goto done;
    }
    /* Verify actual flash before selecting the application. */
    if(mbedtls_sha256_starts(&hash,0)){e=ESP_FAIL;goto done;}
    for(offset=0;offset<info.bytes;){
        size_t n=info.bytes-offset;if(n>sizeof(scratch))n=sizeof(scratch);
        e=esp_partition_read(app,offset,scratch,n);if(e)goto done;
        if(mbedtls_sha256_update(&hash,scratch,n)){e=ESP_FAIL;goto done;}
        offset+=(uint32_t)n;
    }
    if(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,manifest+52,32)){e=ESP_ERR_INVALID_CRC;goto done;}
    if(!factory_selected(factory)){e=ESP_ERR_INVALID_STATE;goto done;}
    e=esp_ota_set_boot_partition(app);
done:
    mbedtls_sha256_free(&hash);
    if(handle){esp_err_t abort=esp_ota_abort(handle);if(abort&&abort!=ESP_ERR_NOT_FOUND)return ESP_ERR_INVALID_STATE;}
    return e;
}
void app_main(void)
{
    const esp_partition_t *factory,*app;
    if(!eg_single_layout(&factory,&app)||!factory_selected(factory)){
        reply("EG invalid recovery layout");return;
    }
    if(nvs_flash_init_partition("eg_config")){reply("EG checkpoint unavailable");return;}
    nvs_handle_t nvs;
    if(nvs_open_from_partition("eg_config","eg_rec",NVS_READWRITE,&nvs)){reply("EG checkpoint unavailable");return;}
    /* Physical UART0 maintenance ingress only. No radio, SD or other service. */
    if(uart_driver_install(UART_NUM_0,2048,0,0,NULL,0)){
        nvs_close(nvs);reply("EG console unavailable");return;
    }
    for(;;){
        reply("EG ready");
        uint8_t magic[4];
        if(!receive(magic,sizeof(magic))||memcmp(magic,"EGUP",4)){
            (void)uart_flush_input(UART_NUM_0);continue;
        }
        esp_err_t e=install(factory,app,nvs);
        if(!e){
            reply("EG installed");nvs_close(nvs);
            (void)uart_wait_tx_done(UART_NUM_0,pdMS_TO_TICKS(1000));
            esp_restart();
            return;
        }
        printf("EG failed %ld\n",(long)e);fflush(stdout);
        /* Refuse uncertain cleanup or boot metadata; remain in recovery until reset. */
        if(e==ESP_ERR_INVALID_STATE||!factory_selected(factory))break;
        (void)uart_flush_input(UART_NUM_0);
    }
    nvs_close(nvs);
    (void)uart_driver_delete(UART_NUM_0);
}
