#include "eg_ota.h"
#include "eg_ota_crypto.h"
#include "eg_board.h"
#include "eg_features_generated.h"
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
#include "eg_ota_activation_internal.h"
#endif
#include "esp_app_desc.h"
#include "esp_flash.h"
#include "esp_image_format.h"
#include "sdkconfig.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include <string.h>

_Static_assert(sizeof(eg_ota_t)<=384,"authenticated OTA resident budget");
_Static_assert(sizeof(esp_ota_handle_t)==sizeof(uint32_t),"native OTA handle width");
_Static_assert(EG_OTA_CHUNK_MAX%EG_OTA_WRITE_ALIGNMENT==0,"OTA chunk alignment");
_Static_assert(sizeof(EG_OTA_COMPATIBILITY_ID)==EG_OTA_COMPATIBILITY_BYTES,"invalid compatibility digest");

static const esp_partition_t *part(esp_partition_type_t type,esp_partition_subtype_t subtype,
                                  const char *label,uint32_t offset,uint32_t size)
{
    const esp_partition_t *p=esp_partition_find_first(type,subtype,label);
    return p&&p->address==offset&&p->size==size?p:NULL;
}
static int slot(const esp_partition_t *p,const esp_partition_t *a,const esp_partition_t *b)
{
    if(!p||p->type!=ESP_PARTITION_TYPE_APP)return -1;
    if(p->address==a->address&&p->size==a->size&&p->subtype==a->subtype)return 0;
    if(p->address==b->address&&p->size==b->size&&p->subtype==b->subtype)return 1;
    return -1;
}
eg_ota_identity_t eg_ota_identity(void)
{
    const eg_board_info_t *board=eg_board_info();
    return (eg_ota_identity_t){board->target,board->id,board->variant,
        esp_app_get_description()->version,EG_OTA_COMPATIBILITY_ID,EG_OTA_LAYOUT_VERSION};
}
esp_err_t eg_ota_init(eg_ota_t *ota,eg_capabilities_t *caps)
{
    if(!ota||!caps)return ESP_ERR_INVALID_ARG;
    if(ota->caps||!(caps->compiled&EG_CAP_OTA)||(caps->ready&EG_CAP_OTA))return ESP_ERR_INVALID_STATE;
    uint32_t flash=0;
    esp_err_t err=esp_flash_get_size(NULL,&flash);
    if(err)return err;
    if(flash<(uint32_t)eg_board_info()->configured_flash_mb*UINT32_C(1048576)||flash<EG_LAYOUT_END)
        return ESP_ERR_INVALID_SIZE;
    const esp_partition_t *a=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"ota_0",0x10000,EG_OTA_SLOT_BYTES);
    const esp_partition_t *b=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,"ota_1",EG_LAYOUT_ALTERNATE,EG_OTA_SLOT_BYTES);
    if(!a||!b||!part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata",EG_LAYOUT_OTADATA,0x2000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs",0x9000,0x6000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_PHY,"phy_init",0xf000,0x1000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"eg_config",EG_LAYOUT_CONFIG,0x3000)||
        esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,NULL))
        return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_STORAGE_FLASH
    if(!part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"eg_data",EG_LAYOUT_DATA,EG_LAYOUT_DATA_BYTES))return ESP_ERR_INVALID_STATE;
#else
    if(esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"eg_data"))return ESP_ERR_INVALID_STATE;
#endif
    int running=slot(esp_ota_get_running_partition(),a,b),boot=slot(esp_ota_get_boot_partition(),a,b);
    if(running<0||boot<0)return ESP_ERR_INVALID_STATE;
    if(!eg_capabilities_set_ready(caps,EG_CAP_OTA,true))return ESP_ERR_INVALID_STATE;
    *ota=(eg_ota_t){.caps=caps,.sequence=ota->sequence,.status={flash,EG_OTA_SLOT_BYTES,(uint8_t)running,(uint8_t)boot,(uint8_t)(1-running)}};
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    esp_ota_img_states_t state;
    if(running==boot&&!esp_ota_get_state_partition(running?b:a,&state)){
        if(state==ESP_OTA_IMG_VALID)ota->trial=EG_OTA_TRIAL_VALID;
        else if(state==ESP_OTA_IMG_PENDING_VERIFY)ota->trial=EG_OTA_TRIAL_PENDING;
    }
#endif
    return ESP_OK;
}
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
/* An uncertain native metadata/hold operation cannot be retried blindly. */
esp_err_t eg_ota_activation_quarantine(eg_ota_t *ota,esp_err_t e)
{
    ota->progress.state=EG_OTA_QUARANTINED;
    if(!ota->progress.error)ota->progress.error=e;
    ota->progress.cleanup_error=e;
    (void)eg_capabilities_set_ready(ota->caps,EG_CAP_OTA,false);
    return e;
}
esp_err_t eg_ota_activation_release(eg_ota_t *ota)
{
    if(!ota->held)return ESP_OK;
    esp_err_t e=ota->hold(false);
    if(e)return eg_ota_activation_quarantine(ota,e);
    ota->held=false;return ESP_OK;
}
static esp_err_t acquire_hold(eg_ota_t *ota)
{
    if(!ota->hold||ota->held)return ESP_OK;
    ota->held=true;
    esp_err_t e=ota->hold(true);
    if(e){
        esp_err_t cleanup=eg_ota_activation_release(ota);
        if(cleanup)ota->progress.error=e;
    }
    return e;
}
esp_err_t eg_ota_power_bind(eg_ota_t *ota,eg_ota_hold_t hold)
{
    if(!ota||!hold)return ESP_ERR_INVALID_ARG;
    if(!ota->caps||!(ota->caps->ready&EG_CAP_OTA)||ota->hold||
       ota->progress.state!=EG_OTA_IDLE)return ESP_ERR_INVALID_STATE;
    ota->hold=hold;
    return ota->trial!=EG_OTA_TRIAL_VALID?acquire_hold(ota):ESP_OK;
}
#endif

/* Pinned SDK abort returns NOT_FOUND if no operation owns the handle. Any
 * unexpected cleanup failure retains the handle and quarantines this owner. */
static esp_err_t close_session(eg_ota_t *ota,eg_ota_state_t state,esp_err_t error)
{
    if(ota->hash_active){mbedtls_sha256_free(&ota->hash);ota->hash_active=false;}
    memset(ota->expected_hash,0,sizeof(ota->expected_hash));
    memset(ota->expected_version,0,sizeof(ota->expected_version));
    ota->progress.error=error;
    ota->progress.state=(uint8_t)state;
    if(ota->native_handle){
        esp_err_t cleanup=esp_ota_abort(ota->native_handle);
        if(cleanup!=ESP_OK&&cleanup!=ESP_ERR_NOT_FOUND){
            ota->progress.cleanup_error=cleanup;
            ota->progress.state=EG_OTA_QUARANTINED;
            (void)eg_capabilities_set_ready(ota->caps,EG_CAP_OTA,false);
            return error?error:cleanup;
        }
        ota->native_handle=0;
    }
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    /* An unknown boot state continues to inhibit sleep until shutdown. */
    if(ota->trial==EG_OTA_TRIAL_VALID){
        esp_err_t hold_error=eg_ota_activation_release(ota);
        if(hold_error)return error?error:hold_error;
    }
#endif
    return error;
}
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
esp_err_t eg_ota_activation_fail(eg_ota_t *ota,esp_err_t error)
{return close_session(ota,EG_OTA_FAILED,error);}
#endif
esp_err_t eg_ota_shutdown(eg_ota_t *ota)
{
    if(!ota||!ota->caps)return ESP_ERR_INVALID_STATE;
    if(ota->progress.state==EG_OTA_QUARANTINED)return ota->progress.cleanup_error;
    if(ota->progress.state==EG_OTA_WRITING){
        esp_err_t err=close_session(ota,EG_OTA_CANCELLED,ESP_OK);
        if(err)return err;
    }
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    esp_err_t hold_error=eg_ota_activation_release(ota);
    if(hold_error)return hold_error;
#endif
    (void)eg_capabilities_set_ready(ota->caps,EG_CAP_OTA,false);
    *ota=(eg_ota_t){.sequence=ota->sequence};return ESP_OK;
}
bool eg_ota_status(const eg_ota_t *ota,eg_ota_status_t *out)
{
    if(!out)return false;
    *out=(eg_ota_status_t){0};
    if(!ota||!ota->caps||!(ota->caps->ready&EG_CAP_OTA))return false;
    *out=ota->status;return true;
}
esp_err_t eg_ota_compatible(const eg_ota_t *ota,const eg_ota_candidate_t *candidate)
{
    if(!candidate)return ESP_ERR_INVALID_ARG;
    eg_ota_status_t status;
    if(!eg_ota_status(ota,&status)||status.running_slot!=status.boot_slot)return ESP_ERR_INVALID_STATE;
    if(candidate->layout_version!=EG_OTA_LAYOUT_VERSION||
       memcmp(candidate->compatibility,EG_OTA_COMPATIBILITY_ID,EG_OTA_COMPATIBILITY_BYTES))
        return ESP_ERR_INVALID_VERSION;
    return candidate->image_bytes&&candidate->image_bytes<=status.slot_bytes?ESP_OK:ESP_ERR_INVALID_SIZE;
}

/* Re-check the actual boot/running partitions before each native operation.
 * Only the validated A/B v1 inactive slot can be selected; no SDK pointer
 * escapes this module. No implicit resume or boot selection. */
static const esp_partition_t *inactive(const eg_ota_t *ota)
{
    const esp_partition_t *a=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"ota_0",0x10000,EG_OTA_SLOT_BYTES);
    const esp_partition_t *b=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,"ota_1",EG_LAYOUT_ALTERNATE,EG_OTA_SLOT_BYTES);
    if(!a||!b)return NULL;
    const esp_partition_t *running=esp_ota_get_running_partition();
    if(slot(running,a,b)!=ota->status.running_slot||
       slot(esp_ota_get_boot_partition(),a,b)!=ota->status.running_slot)return NULL;
    const esp_partition_t *next=esp_ota_get_next_update_partition(running);
    if(slot(next,a,b)!=ota->status.inactive_slot)return NULL;
    return ota->status.inactive_slot?b:a;
}
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
const esp_partition_t *eg_ota_activation_inactive(const eg_ota_t *ota)
{return inactive(ota);}
#endif
static bool owns(const eg_ota_t *ota,uint32_t token)
{return ota&&ota->caps&&token&&ota->progress.token==token&&ota->progress.state==EG_OTA_WRITING;}
static bool ready(const eg_ota_t *ota)
{return (ota->caps->ready&EG_CAP_OTA)!=0;}
bool eg_ota_progress(const eg_ota_t *ota,eg_ota_progress_t *out)
{
    if(!out)return false;
    *out=(eg_ota_progress_t){0};
    if(!ota||!ota->caps)return false;
    *out=ota->progress;return true;
}
esp_err_t eg_ota_begin(eg_ota_t *ota,const uint8_t *manifest,size_t length,uint32_t *token)
{
    if(!token)return ESP_ERR_INVALID_ARG;
    *token=0;
    if(!ota||!ota->caps||!ready(ota)||ota->progress.state==EG_OTA_WRITING||
       ota->progress.state==EG_OTA_QUARANTINED||ota->progress.state==EG_OTA_ACTIVATED||
       ota->progress.state==EG_OTA_ROLLBACK_SELECTED||ota->native_handle||ota->hash_active||
       ota->sequence==UINT32_MAX)return ESP_ERR_INVALID_STATE;
    if(!inactive(ota)){
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
        (void)acquire_hold(ota);
#endif
        return ESP_ERR_INVALID_STATE;
    }
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    if(ota->trial!=EG_OTA_TRIAL_VALID)return ESP_ERR_INVALID_STATE;
    esp_ota_img_states_t state;
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)||state!=ESP_OTA_IMG_VALID){
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
        (void)acquire_hold(ota);
        return ESP_ERR_INVALID_STATE;
    }
#endif
    eg_ota_manifest_info_t verified;
    esp_err_t err=eg_ota_manifest_check(ota,manifest,length,&verified);
    if(err)return err;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    bool already_held=ota->held;
    err=acquire_hold(ota);if(err)return err;
#endif
    mbedtls_sha256_init(&ota->hash);
    if(mbedtls_sha256_starts(&ota->hash,0)){
        mbedtls_sha256_free(&ota->hash);
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
        if(!already_held)(void)eg_ota_activation_release(ota);
#endif
        return ESP_FAIL;
    }
    ota->hash_active=true;
    memcpy(ota->expected_hash,verified.sha256,sizeof(ota->expected_hash));
    memcpy(ota->expected_version,verified.version,sizeof(ota->expected_version));
    ota->progress=(eg_ota_progress_t){.token=++ota->sequence,.image_bytes=verified.candidate.image_bytes,.state=EG_OTA_WRITING};
    *token=ota->progress.token;return ESP_OK;
}
static esp_err_t check_header(const void *data,size_t length)
{
    if(length<sizeof(esp_image_header_t))return ESP_ERR_INVALID_SIZE;
    esp_image_header_t h;
    memcpy(&h,data,sizeof(h));
#if CONFIG_IDF_TARGET_ESP32S3
    const esp_chip_id_t chip=ESP_CHIP_ID_ESP32S3;
#elif CONFIG_IDF_TARGET_ESP32P4
    const esp_chip_id_t chip=ESP_CHIP_ID_ESP32P4;
#else
#error Unsupported OTA target
#endif
    if(h.magic!=ESP_IMAGE_HEADER_MAGIC||!h.segment_count||h.segment_count>ESP_IMAGE_MAX_SEGMENTS||
       h.hash_appended!=1)return ESP_ERR_OTA_VALIDATE_FAILED;
    return h.chip_id==chip?ESP_OK:ESP_ERR_INVALID_VERSION;
}
esp_err_t eg_ota_write(eg_ota_t *ota,uint32_t token,uint32_t offset,const void *data,size_t length)
{
    if(!owns(ota,token))return ESP_ERR_INVALID_STATE;
    if(!ready(ota))return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_STATE);
    if(!data||offset!=ota->progress.written_bytes)return ESP_ERR_INVALID_ARG;
    if(!length||length>EG_OTA_CHUNK_MAX||length>ota->progress.image_bytes-offset||
       length%EG_OTA_WRITE_ALIGNMENT||(!offset&&length<sizeof(esp_image_header_t)))return ESP_ERR_INVALID_SIZE;
    const esp_partition_t *p=inactive(ota);
    if(!p){
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
#endif
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_STATE);
    }
    if(!offset){
        esp_err_t err=check_header(data,length);
        if(err)return close_session(ota,EG_OTA_FAILED,err);
        esp_ota_handle_t handle=0;
        err=esp_ota_begin(p,OTA_WITH_SEQUENTIAL_WRITES,&handle);
        ota->native_handle=handle;
        if(err)return close_session(ota,EG_OTA_FAILED,err);
        if(!handle)return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_STATE);
    }
    esp_err_t err=esp_ota_write(ota->native_handle,data,length);
    if(err)return close_session(ota,EG_OTA_FAILED,err);
    ota->progress.written_bytes+=(uint32_t)length;
    if(!ota->hash_active||mbedtls_sha256_update(&ota->hash,data,length))
        return close_session(ota,EG_OTA_FAILED,ESP_FAIL);
    return ESP_OK;
}
esp_err_t eg_ota_finish(eg_ota_t *ota,uint32_t token)
{
    if(!owns(ota,token))return ESP_ERR_INVALID_STATE;
    if(!ready(ota))return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_STATE);
    if(ota->progress.written_bytes!=ota->progress.image_bytes||!ota->native_handle)
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_SIZE);
    const esp_partition_t *p=inactive(ota);
    if(!p){
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
#endif
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_STATE);
    }
    uint8_t digest[32];
    if(!ota->hash_active||mbedtls_sha256_finish(&ota->hash,digest))
        return close_session(ota,EG_OTA_FAILED,ESP_FAIL);
    mbedtls_sha256_free(&ota->hash);ota->hash_active=false;
    if(memcmp(digest,ota->expected_hash,sizeof(digest)))
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_CRC);
    /* esp_ota_end consumes the handle even on verification failure. */
    esp_err_t err=esp_ota_end(ota->native_handle);
    ota->native_handle=0;
    if(err)return close_session(ota,EG_OTA_FAILED,err);
    /* The SDK validates against the full partition. Check the parsed image
     * length against the streamed bytes too, so a truncated transfer cannot
     * borrow stale trailing image bytes, and appended data is rejected.
     * Native secure-boot signature length policies are deferred to 10G-10I. */
    esp_partition_pos_t pos={.offset=p->address,.size=ota->progress.image_bytes};
    esp_image_metadata_t metadata;
    err=esp_image_get_metadata(&pos,&metadata);
    if(err)return close_session(ota,EG_OTA_FAILED,err);
    if(metadata.image_len!=ota->progress.image_bytes)
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_SIZE);
    esp_app_desc_t description;
    uint16_t actual_version[3];
    err=esp_ota_get_partition_description(p,&description);
    if(err)return close_session(ota,EG_OTA_FAILED,err);
    if(!eg_ota_version_parse(description.version,sizeof(description.version),actual_version)||
       memcmp(actual_version,ota->expected_version,sizeof(actual_version)))
        return close_session(ota,EG_OTA_FAILED,ESP_ERR_INVALID_VERSION);
    ota->progress.state=EG_OTA_STAGED;
    return ESP_OK;
}
esp_err_t eg_ota_cancel(eg_ota_t *ota,uint32_t token)
{
    if(!ota||!ota->caps||!token||ota->progress.token!=token||
       (ota->progress.state!=EG_OTA_WRITING&&ota->progress.state!=EG_OTA_STAGED))return ESP_ERR_INVALID_STATE;
    return close_session(ota,EG_OTA_CANCELLED,ESP_OK);
}
