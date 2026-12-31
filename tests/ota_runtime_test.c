#include "eg_ota.h"
#include "eg_board.h"
#include "eg_features_generated.h"
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
#include "eg_ota_activation.h"
#include "eg_firmware_ab.h"
#endif
#include "esp_partition.h"
#include "esp_flash.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include <assert.h>
#include <string.h>
#include <openssl/ecdsa.h>
#include <openssl/bn.h>
#include <openssl/evp.h>
static eg_board_info_t board={.id="generic",.variant="f4r0",.target=TARGET_NAME,.configured_flash_mb=4};
static esp_app_desc_t desc={.version="0.0.1"};
static esp_partition_t parts[]={
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,0x10000,0x100000,"ota_0",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,0x220000,0x100000,"ota_1",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,0x213000,0x2000,"otadata",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,0x9000,0x6000,"nvs",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_PHY,0xf000,0x1000,"phy_init",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,0x110000,0x3000,"eg_config",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,0x113000,0x100000,"eg_data",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,0x10000,0x100000,"factory",false}
};
static unsigned mask=0x3f;
static int running=0,boot=0;
static uint32_t flash_bytes=4*1048576;
static esp_err_t flash_error;
const eg_board_info_t *eg_board_info(void){return &board;}
const esp_app_desc_t *esp_app_get_description(void){return &desc;}
esp_err_t esp_flash_get_size(esp_flash_t *f,uint32_t *s){assert(!f);*s=flash_bytes;return flash_error;}
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t,esp_partition_subtype_t s,const char *name)
{
 for(unsigned i=0;i<sizeof(parts)/sizeof(*parts);++i)
  if((mask&(1u<<i))&&parts[i].type==t&&parts[i].subtype==s&&(!name||!strcmp(parts[i].label,name)))return &parts[i];
 return NULL;
}
const esp_partition_t *esp_ota_get_running_partition(void){return running<0?NULL:&parts[running];}
const esp_partition_t *esp_ota_get_boot_partition(void){return boot<0?NULL:&parts[boot];}
/* Stub only staging operations: boot activation symbols intentionally do not
 * exist in this host link. Track ownership, native consumption and faults. */
static unsigned begins,writes,ends,aborts,metadata_calls;
static uint32_t stream_bytes,parsed_bytes;
static int bad_next;
static bool live,partial_begin;
static esp_err_t begin_error,write_error,end_error,abort_error,metadata_error;
static uint8_t chunk[EG_OTA_CHUNK_MAX];
static EVP_PKEY *key;
static bool trusted=true;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
static uint8_t flash_image[EG_OTA_SLOT_BYTES];
static esp_ota_img_states_t native_states[2]={ESP_OTA_IMG_VALID,ESP_OTA_IMG_VALID};
static esp_err_t state_error,mutation_error,readback_error,hold_error,release_error;
static unsigned selections,accepts,rejects,acquires,releases;
static bool rollback_possible=true,hold_live,ignore_selection;
#ifdef EG_SERVICES_TEST
static size_t verified_bytes;
#endif
esp_err_t esp_partition_read(const esp_partition_t *p,size_t offset,void *data,size_t n)
{
    assert(p==&parts[1-running]&&offset+n<=stream_bytes);
#ifdef EG_SERVICES_TEST
    assert(n && n<=256 && offset==verified_bytes);
    verified_bytes+=n;
#endif
    if(readback_error)return readback_error;
    memcpy(data,flash_image+offset,n);return ESP_OK;
}
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p,esp_ota_img_states_t *state)
{
    assert(p==&parts[0]||p==&parts[1]);
    if(state_error)return state_error;
    *state=native_states[p==&parts[1]];return ESP_OK;
}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p)
{
    assert(p==&parts[1-running]&&boot==running&&!live);++selections;
    if(mutation_error)return mutation_error;
    if(!ignore_selection){boot=1-running;native_states[boot]=ESP_OTA_IMG_NEW;}
    return ESP_OK;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void)
{
    assert(boot==running&&native_states[running]==ESP_OTA_IMG_PENDING_VERIFY);++accepts;
    if(mutation_error)return mutation_error;
    native_states[running]=ESP_OTA_IMG_VALID;return ESP_OK;
}
bool esp_ota_check_rollback_is_possible(void){return rollback_possible;}
esp_err_t esp_ota_mark_app_invalid_rollback(void)
{
    assert(boot==running&&native_states[running]==ESP_OTA_IMG_PENDING_VERIFY&&rollback_possible);++rejects;
    if(mutation_error)return mutation_error;
    native_states[running]=ESP_OTA_IMG_INVALID;boot=1-running;return ESP_OK;
}
static esp_err_t hold_cb(bool acquire)
{
    if(acquire){++acquires;if(hold_error)return hold_error;assert(!hold_live);hold_live=true;}
    else {++releases;if(release_error)return release_error;hold_live=false;}
    return ESP_OK;
}
#endif

static esp_app_desc_t candidate_desc={.version="0.0.2"};
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p,esp_app_desc_t *out)
{assert(!live&&p==&parts[1-running]);*out=candidate_desc;return ESP_OK;}
/* Host backend executes real P-256 ECDSA and SHA-256 using OpenSSL.
 * A fresh ephemeral test key is never stored in the repository or firmware. */
esp_err_t eg_ota_verify_signature(const uint8_t *message,size_t length,const uint8_t signature[64])
{
    if(!trusted)return ESP_ERR_NOT_SUPPORTED;
    ECDSA_SIG *sig=ECDSA_SIG_new();
    assert(sig&&ECDSA_SIG_set0(sig,BN_bin2bn(signature,32,NULL),BN_bin2bn(signature+32,32,NULL)));
    unsigned char der[80],*ptr=der;
    int n=i2d_ECDSA_SIG(sig,&ptr);assert(n>0&&n<=(int)sizeof(der));
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();assert(ctx);
    assert(EVP_DigestVerifyInit(ctx,NULL,EVP_sha256(),NULL,key)==1);
    int ok=EVP_DigestVerify(ctx,der,(size_t)n,message,length);
    EVP_MD_CTX_free(ctx);ECDSA_SIG_free(sig);
    return ok==1?ESP_OK:ESP_ERR_INVALID_CRC;
}
static void sign_manifest(uint8_t m[EG_OTA_MANIFEST_BYTES])
{
    unsigned char der[80];size_t n=sizeof(der);
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();assert(ctx);
    assert(EVP_DigestSignInit(ctx,NULL,EVP_sha256(),NULL,key)==1);
    assert(EVP_DigestSign(ctx,der,&n,m,EG_OTA_MANIFEST_SIGNED_BYTES)==1);
    EVP_MD_CTX_free(ctx);
    const unsigned char *ptr=der;
    ECDSA_SIG *sig=d2i_ECDSA_SIG(NULL,&ptr,(long)n);assert(sig);
    const BIGNUM *r,*s;ECDSA_SIG_get0(sig,&r,&s);
    assert(BN_bn2binpad(r,m+EG_OTA_MANIFEST_SIGNED_BYTES,32)==32);
    assert(BN_bn2binpad(s,m+EG_OTA_MANIFEST_SIGNED_BYTES+32,32)==32);
    ECDSA_SIG_free(sig);
}
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *p)
{assert(p==&parts[running]);return bad_next?&parts[running]:&parts[1-running];}
esp_err_t esp_ota_begin(const esp_partition_t *p,size_t n,esp_ota_handle_t *h)
{
    assert(!live&&running==boot&&p==&parts[1-running]&&n==OTA_WITH_SEQUENTIAL_WRITES);
    ++begins;stream_bytes=0;parsed_bytes=0;
    if(begin_error&&!partial_begin)return begin_error;
    live=true;*h=7;return begin_error;
}
esp_err_t esp_ota_write(esp_ota_handle_t h,const void *data,size_t n)
{
    assert(live&&h==7&&data&&n&&n<=EG_OTA_CHUNK_MAX&&n%16==0&&stream_bytes+n<=EG_OTA_SLOT_BYTES);
    if(!stream_bytes)assert(*(const uint8_t *)data==ESP_IMAGE_HEADER_MAGIC);
    ++writes;
    if(write_error)return write_error;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    memcpy(flash_image+stream_bytes,data,n);
#endif
    stream_bytes+=(uint32_t)n;return ESP_OK;
}
esp_err_t esp_ota_end(esp_ota_handle_t h)
{
    assert(live&&h==7&&stream_bytes);++ends;live=false;return end_error;
}
esp_err_t esp_ota_abort(esp_ota_handle_t h)
{
    assert(live&&h==7);++aborts;
    if(abort_error&&abort_error!=ESP_ERR_NOT_FOUND)return abort_error;
    live=false;return abort_error;
}
esp_err_t esp_image_get_metadata(const esp_partition_pos_t *p,esp_image_metadata_t *m)
{
    assert(!live&&p->offset==parts[1-running].address&&p->size==stream_bytes);
    ++metadata_calls;
    if(metadata_error)return metadata_error;
    m->image_len=parsed_bytes?parsed_bytes:stream_bytes;return ESP_OK;
}
static void header(void)
{
    esp_image_header_t h={.magic=ESP_IMAGE_HEADER_MAGIC,.segment_count=1,.hash_appended=1,
#if CONFIG_IDF_TARGET_ESP32S3
        .chip_id=ESP_CHIP_ID_ESP32S3
#else
        .chip_id=ESP_CHIP_ID_ESP32P4
#endif
    };
    memset(chunk,0,sizeof(chunk));memcpy(chunk,&h,sizeof(h));
}
static unsigned hex(char c){return c<='9'?(unsigned)(c-'0'):(unsigned)(c-'a'+10);}
static void manifest(const eg_ota_candidate_t *c,uint8_t m[EG_OTA_MANIFEST_BYTES])
{
    memset(m,0,EG_OTA_MANIFEST_BYTES);memcpy(m,"EGU1",4);
    m[4]=1;m[5]=c->layout_version;m[6]=1;m[16]=2;
    for(unsigned i=0;i<4;++i)m[8+i]=(uint8_t)(c->image_bytes>>(8*i));
    for(unsigned i=0;i<32;++i)m[20+i]=(uint8_t)((hex(c->compatibility[2*i])<<4)|hex(c->compatibility[2*i+1]));
    header();
    mbedtls_sha256_context sha;mbedtls_sha256_init(&sha);assert(!mbedtls_sha256_starts(&sha,0));
    for(uint32_t off=0;off<c->image_bytes;){
        size_t n=c->image_bytes-off;if(n>sizeof(chunk))n=sizeof(chunk);
        assert(!mbedtls_sha256_update(&sha,chunk,n));off+=(uint32_t)n;
    }
    assert(!mbedtls_sha256_finish(&sha,m+52));mbedtls_sha256_free(&sha);
    sign_manifest(m);
}
static esp_err_t try_begin(eg_ota_t *ota,eg_ota_candidate_t *c,uint32_t *token)
{
    uint8_t m[EG_OTA_MANIFEST_BYTES];manifest(c,m);
    return eg_ota_begin(ota,m,sizeof(m),token);
}
static uint32_t begin(eg_ota_t *ota,eg_ota_candidate_t *c)
{
    uint32_t token=0;assert(try_begin(ota,c,&token)==ESP_OK&&token);
    assert(!live);return token;
}
static void check(eg_ota_t *ota,uint32_t token,unsigned state,uint32_t bytes,esp_err_t error)
{
    eg_ota_progress_t p;
    assert(eg_ota_progress(ota,&p)&&p.token==token&&p.state==state&&p.written_bytes==bytes&&p.error==error);
}
static void streaming(eg_ota_t *ota,eg_capabilities_t *caps,eg_ota_candidate_t *c)
{
    running=boot=0;
    assert(eg_ota_init(ota,caps)==ESP_OK);
    eg_ota_progress_t p;
    assert(eg_ota_progress(ota,&p)&&p.state==EG_OTA_IDLE&&!p.token);
    assert(!eg_ota_progress(ota,NULL));
    c->image_bytes=1;
    uint32_t token=1;
    assert(try_begin(ota,c,&token)==ESP_ERR_INVALID_SIZE&&!token&&!begins);
    c->image_bytes=65;assert(try_begin(ota,c,&token)==ESP_ERR_INVALID_SIZE&&!token);
    c->image_bytes=64;
    uint8_t signed_bytes[EG_OTA_MANIFEST_BYTES];
    eg_ota_manifest_info_t info;
    manifest(c,signed_bytes);
    assert(eg_ota_manifest_check(ota,signed_bytes,sizeof(signed_bytes),&info)==ESP_OK&&info.version[2]==2);
    assert(eg_ota_manifest_check(ota,signed_bytes,sizeof(signed_bytes)-1,&info)==ESP_ERR_INVALID_SIZE);
    trusted=false;assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_NOT_SUPPORTED&&!token&&!begins);
    trusted=true;
    signed_bytes[147]^=1;assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_CRC&&!token&&!begins);
    signed_bytes[147]^=1;signed_bytes[52]^=1;
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_CRC&&!begins);
    signed_bytes[52]^=1;signed_bytes[20]^=1;sign_manifest(signed_bytes);
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_VERSION&&!begins);
    manifest(c,signed_bytes);signed_bytes[16]=1;sign_manifest(signed_bytes);
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_VERSION&&!begins);
    signed_bytes[16]=0;sign_manifest(signed_bytes);
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_VERSION&&!begins);
    manifest(c,signed_bytes);signed_bytes[7]=1;sign_manifest(signed_bytes);
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_VERSION&&!begins);
    strcpy(desc.version,"0.0.01");manifest(c,signed_bytes);
    assert(eg_ota_begin(ota,signed_bytes,sizeof(signed_bytes),&token)==ESP_ERR_INVALID_VERSION&&!begins);
    strcpy(desc.version,"0.0.1");
    bad_next=1;
    assert(try_begin(ota,c,&token)==ESP_ERR_INVALID_STATE&&!token);bad_next=0;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    assert(eg_ota_trial_status(ota)==EG_OTA_TRIAL_UNKNOWN&&!eg_ota_sleep_quiescent(ota));
    assert(!eg_ota_shutdown(ota)&&!eg_ota_init(ota,caps));
#endif
    token=begin(ota,c);
    uint32_t stale=token;
    uint32_t another=1;
    assert(try_begin(ota,c,&another)==ESP_ERR_INVALID_STATE&&!another&&!begins);
    assert(eg_ota_write(ota,token,1,chunk,32)==ESP_ERR_INVALID_ARG);
    assert(eg_ota_write(ota,token,0,NULL,32)==ESP_ERR_INVALID_ARG);
    assert(eg_ota_write(ota,token,0,chunk,16)==ESP_ERR_INVALID_SIZE);
    assert(eg_ota_write(ota,token,0,chunk,0)==ESP_ERR_INVALID_SIZE);
    assert(eg_ota_write(ota,token,0,chunk,EG_OTA_CHUNK_MAX+1)==ESP_ERR_INVALID_SIZE);
    assert(eg_ota_write(ota,token,0,chunk,80)==ESP_ERR_INVALID_SIZE);
    assert(eg_ota_write(ota,token,0,chunk,33)==ESP_ERR_INVALID_SIZE);
    check(ota,token,EG_OTA_WRITING,0,ESP_OK);assert(!begins);
    assert(eg_ota_cancel(ota,token)==ESP_OK&&!aborts);
    check(ota,token,EG_OTA_CANCELLED,0,ESP_OK);
    token=begin(ota,c);
    assert(token!=stale&&eg_ota_write(ota,stale,0,chunk,32)==ESP_ERR_INVALID_STATE);
    assert(eg_ota_cancel(ota,stale)==ESP_ERR_INVALID_STATE);
    header();chunk[0]=0;
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_ERR_OTA_VALIDATE_FAILED&&!begins);
    check(ota,token,EG_OTA_FAILED,0,ESP_ERR_OTA_VALIDATE_FAILED);
    token=begin(ota,c);header();chunk[12]=0;chunk[13]=0;
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_ERR_INVALID_VERSION&&!begins);
    token=begin(ota,c);header();chunk[23]=0;
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_ERR_OTA_VALIDATE_FAILED&&!begins);
    token=begin(ota,c);header();begin_error=ESP_ERR_OTA_ROLLBACK_INVALID_STATE;
    assert(eg_ota_write(ota,token,0,chunk,32)==begin_error&&!live&&!aborts);
    check(ota,token,EG_OTA_FAILED,0,begin_error);
    token=begin(ota,c);begin_error=ESP_FAIL;partial_begin=true;
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_FAIL&&!live&&aborts==1);
    begin_error=0;partial_begin=false;
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK&&live);
    check(ota,token,EG_OTA_WRITING,32,ESP_OK);
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_ERR_INVALID_ARG&&live);
    assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_SIZE&&!live&&aborts==2&&!ends);
    token=begin(ota,c);write_error=ESP_FAIL;
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_FAIL&&!live&&aborts==3);
    check(ota,token,EG_OTA_FAILED,0,ESP_FAIL);write_error=0;
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK);
    boot=1;assert(eg_ota_write(ota,token,32,chunk,32)==ESP_ERR_INVALID_STATE&&!live&&aborts==4);boot=0;
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
    assert(eg_ota_trial_status(ota)==EG_OTA_TRIAL_UNKNOWN&&!eg_ota_sleep_quiescent(ota));
    assert(!eg_ota_shutdown(ota)&&!eg_ota_init(ota,caps));
#endif
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    end_error=ESP_ERR_OTA_VALIDATE_FAILED;
    assert(eg_ota_finish(ota,token)==end_error&&!live&&aborts==4&&ends==1&&!metadata_calls);
    end_error=0;
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    parsed_bytes=80;assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_SIZE&&!live&&ends==2);
    check(ota,token,EG_OTA_FAILED,64,ESP_ERR_INVALID_SIZE);
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    parsed_bytes=48;assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_SIZE&&!live);
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    metadata_error=ESP_FAIL;assert(eg_ota_finish(ota,token)==ESP_FAIL&&!live);metadata_error=0;
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    assert(eg_ota_finish(ota,token)==ESP_OK&&!live);
    check(ota,token,EG_OTA_STAGED,64,ESP_OK);
    assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_STATE);
    assert(eg_ota_cancel(ota,token)==ESP_OK&&aborts==4);
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK);
    assert(eg_capabilities_set_ready(caps,EG_CAP_OTA,false));
    assert(eg_ota_write(ota,token,32,chunk,32)==ESP_ERR_INVALID_STATE&&!live&&aborts==5);
    assert(eg_ota_shutdown(ota)==ESP_OK);running=boot=1;
    assert(eg_ota_init(ota,caps)==ESP_OK);
    c->image_bytes=EG_OTA_SLOT_BYTES;stale=token;token=begin(ota,c);
    assert(token>stale&&eg_ota_finish(ota,stale)==ESP_ERR_INVALID_STATE);
    for(uint32_t off=0;off<c->image_bytes;off+=sizeof(chunk))
        assert(eg_ota_write(ota,token,off,chunk,sizeof(chunk))==ESP_OK);
    assert(eg_ota_write(ota,token,c->image_bytes,chunk,16)==ESP_ERR_INVALID_SIZE);
    assert(eg_ota_finish(ota,token)==ESP_OK&&!live);
    check(ota,token,EG_OTA_STAGED,c->image_bytes,ESP_OK);
    c->image_bytes=64;token=begin(ota,c);
    chunk[63]^=1;
    assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    unsigned old_ends=ends;
    assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_CRC&&!live&&ends==old_ends);
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,64)==ESP_OK);
    strcpy(candidate_desc.version,"0.0.1");
    assert(eg_ota_finish(ota,token)==ESP_ERR_INVALID_VERSION&&!live);
    strcpy(candidate_desc.version,"0.0.2");
    token=begin(ota,c);
    assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK);
    abort_error=ESP_ERR_NOT_FOUND;assert(eg_ota_cancel(ota,token)==ESP_OK&&!live);abort_error=0;
    token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK);
    assert(eg_ota_shutdown(ota)==ESP_OK&&!live);
    assert(eg_ota_init(ota,caps)==ESP_OK);
    ota->sequence=UINT32_MAX;assert(try_begin(ota,c,&token)==ESP_ERR_INVALID_STATE&&!token);
    ota->sequence=1000;token=begin(ota,c);assert(eg_ota_write(ota,token,0,chunk,32)==ESP_OK);
    write_error=ESP_FAIL;abort_error=ESP_ERR_TIMEOUT;
    assert(eg_ota_write(ota,token,32,chunk,32)==ESP_FAIL&&live&&!(caps->ready&EG_CAP_OTA));
    check(ota,token,EG_OTA_QUARANTINED,32,ESP_FAIL);
    assert(eg_ota_progress(ota,&p)&&p.cleanup_error==ESP_ERR_TIMEOUT&&ota->native_handle);
    unsigned old_aborts=aborts;
    assert(eg_ota_shutdown(ota)==ESP_ERR_TIMEOUT&&aborts==old_aborts&&live);
    assert(eg_ota_cancel(ota,token)==ESP_ERR_INVALID_STATE);
    assert(try_begin(ota,c,&another)==ESP_ERR_INVALID_STATE&&!another);
}
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
static void reset_activation(eg_ota_t *ota,eg_capabilities_t *caps,esp_ota_img_states_t state)
{
    *ota=(eg_ota_t){0};assert(eg_capabilities_init(caps,0,0,EG_CAP_OTA));
    running=boot=0;native_states[0]=state;native_states[1]=ESP_OTA_IMG_VALID;
    state_error=mutation_error=readback_error=hold_error=release_error=0;
    live=hold_live=ignore_selection=false;rollback_possible=true;
    write_error=abort_error=end_error=begin_error=metadata_error=0;bad_next=0;
    selections=accepts=rejects=acquires=releases=0;
    assert(!eg_ota_init(ota,caps));
}
static uint32_t stage(eg_ota_t *ota,eg_ota_candidate_t *c)
{
    c->image_bytes=64;uint32_t t=begin(ota,c);
    assert(!eg_ota_write(ota,t,0,chunk,64));assert(!eg_ota_finish(ota,t));return t;
}
static void unified(eg_ota_t *ota,eg_capabilities_t *caps,eg_ota_candidate_t *c)
{
    const eg_manager_t manager={.name="core",.id=0,.flags=EG_MANAGER_REQUIRED};
    eg_lifecycle_t lc={.managers=&manager,.count=1,.valid=true,.attempted=true,.mode=EG_BOOT_NORMAL};
    lc.states[0]=EG_MANAGER_ACTIVE;
    eg_firmware_health_t h={.required=EG_FW_CHECK_SELF_TEST|2u};
    eg_firmware_t fw={0};eg_firmware_status_t status;
    uint8_t scratch[EG_OTA_ACTIVATION_BUFFER_BYTES];
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);
    assert(eg_firmware_status(&fw,&status)==ESP_ERR_INVALID_STATE&&status.phase==EG_FW_UNKNOWN);
    assert(eg_firmware_ab_bind(&fw,ota)==ESP_OK&&eg_firmware_ab_bind(&fw,ota)==ESP_ERR_INVALID_STATE);
    assert(!eg_firmware_status(&fw,&status)&&status.strategy==EG_FW_AB&&status.phase==EG_FW_READY);
    assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_WAITING);
    h.failed=2;assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_FAILED);h.failed=0;
    h.passed=3;assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_READY);
    h.passed=7;assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_BLOCKED);h.passed=3;
    eg_event_bus_t events={0};lc.events=&events;events.dispatching=true;
    assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_BLOCKED);events.dispatching=false;
    h.required=2;h.passed=2;assert(eg_firmware_health(&lc,&h)==EG_FW_HEALTH_BLOCKED);
    h.required=h.passed=3;

    uint32_t t=stage(ota,c);
    assert(!eg_firmware_status(&fw,&status)&&status.phase==EG_FW_STAGED);
    lc.states[0]=EG_MANAGER_STOPPED;
    assert(eg_firmware_activate(&fw,&lc,t,scratch,sizeof(scratch))==ESP_ERR_INVALID_STATE&&!selections);
    lc.states[0]=EG_MANAGER_ACTIVE;
    assert(eg_firmware_activate(&fw,&lc,t+1,scratch,sizeof(scratch))==ESP_ERR_INVALID_STATE&&!selections);
    assert(!eg_firmware_activate(&fw,&lc,t,scratch,sizeof(scratch))&&selections==1&&eg_firmware_restart_ready(&fw));
    assert(!eg_firmware_status(&fw,&status)&&status.phase==EG_FW_RESTART_SELECTED&&status.boot==EG_FW_SLOT_B);
    native_states[1]=ESP_OTA_IMG_ABORTED;assert(!eg_firmware_restart_ready(&fw));native_states[1]=ESP_OTA_IMG_NEW;
    assert(!eg_ota_shutdown(ota));
    reset_activation(ota,caps,ESP_OTA_IMG_PENDING_VERIFY);fw=(eg_firmware_t){0};assert(!eg_firmware_ab_bind(&fw,ota));
    assert(!eg_firmware_status(&fw,&status)&&status.phase==EG_FW_TRIAL&&!accepts);
    h.passed=1;assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepts);h.passed=3;
    lc.busy=true;assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepts);lc.busy=false;
    lc.mode=EG_BOOT_SAFE;assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepts);lc.mode=EG_BOOT_NORMAL;
    assert(!eg_firmware_accept(&fw,&lc,&h)&&accepts==1);
    assert(!eg_firmware_status(&fw,&status)&&status.phase==EG_FW_READY);
    assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&accepts==1);
    assert(!eg_ota_shutdown(ota));
    reset_activation(ota,caps,ESP_OTA_IMG_PENDING_VERIFY);fw=(eg_firmware_t){0};assert(!eg_firmware_ab_bind(&fw,ota));
    lc.mode=EG_BOOT_DEGRADED;rollback_possible=false;
    assert(eg_firmware_reject(&fw,&lc)==ESP_ERR_NOT_SUPPORTED&&!rejects);rollback_possible=true;
    assert(!eg_firmware_reject(&fw,&lc)&&rejects==1&&eg_firmware_restart_ready(&fw));
    assert(!eg_ota_shutdown(ota));
}
static void activation(eg_ota_t *ota,eg_capabilities_t *caps,eg_ota_candidate_t *c)
{
    uint8_t scratch[EG_OTA_ACTIVATION_BUFFER_BYTES];uint32_t t,ignored;
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);
    assert(eg_ota_trial_status(ota)==EG_OTA_TRIAL_VALID&&eg_ota_sleep_quiescent(ota));
    assert(!eg_ota_power_bind(ota,hold_cb)&&!acquires);
    assert(eg_ota_power_bind(ota,hold_cb)==ESP_ERR_INVALID_STATE);
    hold_error=ESP_FAIL;
    assert(try_begin(ota,c,&t)==ESP_FAIL&&!t&&!hold_live&&acquires==1&&releases==1);
    hold_error=0;
    t=stage(ota,c);assert(hold_live&&!eg_ota_sleep_quiescent(ota));
    assert(eg_ota_activate(ota,t+1,scratch,sizeof(scratch))==ESP_ERR_INVALID_STATE&&!selections);
    assert(eg_ota_activate(ota,t,scratch,EG_OTA_ACTIVATION_MIN_BYTES-1)==ESP_ERR_INVALID_ARG&&!selections);
    flash_image[63]^=1;
    assert(eg_ota_activate(ota,t,scratch,sizeof(scratch))==ESP_ERR_INVALID_CRC&&!selections&&!hold_live);
    assert(eg_ota_sleep_quiescent(ota));
    t=stage(ota,c);readback_error=ESP_FAIL;
    assert(eg_ota_activate(ota,t,scratch,sizeof(scratch))==ESP_FAIL&&!selections&&!hold_live);
    readback_error=0;
    t=stage(ota,c);assert(!eg_ota_activate(ota,t,scratch,sizeof(scratch))&&selections==1&&hold_live&&boot==1);
    assert(ota->progress.state==EG_OTA_ACTIVATED&&!eg_ota_sleep_quiescent(ota));
    assert(eg_ota_cancel(ota,t)==ESP_ERR_INVALID_STATE);
    assert(try_begin(ota,c,&ignored)==ESP_ERR_INVALID_STATE&&!ignored);
    assert(!eg_ota_shutdown(ota)&&!hold_live);
    /* Simulated native first trial boot. Acceptance is deliberate. */
    running=boot=1;native_states[1]=ESP_OTA_IMG_PENDING_VERIFY;
    assert(!eg_ota_init(ota,caps)&&eg_ota_trial_status(ota)==EG_OTA_TRIAL_PENDING);
    assert(!eg_ota_power_bind(ota,hold_cb)&&hold_live&&!eg_ota_sleep_quiescent(ota));
    assert(try_begin(ota,c,&ignored)==ESP_ERR_INVALID_STATE&&!ignored);
    assert(eg_ota_trial_accept(ota,false)==ESP_ERR_INVALID_ARG&&!accepts);
    assert(!eg_ota_trial_accept(ota,true)&&accepts==1&&!hold_live&&eg_ota_sleep_quiescent(ota));
    assert(eg_ota_trial_accept(ota,true)==ESP_ERR_INVALID_STATE);
    assert(!eg_ota_shutdown(ota));
    reset_activation(ota,caps,ESP_OTA_IMG_PENDING_VERIFY);
    assert(!eg_ota_power_bind(ota,hold_cb)&&hold_live);rollback_possible=false;
    assert(eg_ota_trial_reject(ota)==ESP_ERR_NOT_SUPPORTED&&!rejects&&hold_live);
    rollback_possible=true;
    assert(!eg_ota_trial_reject(ota)&&rejects==1&&boot==1&&ota->progress.state==EG_OTA_ROLLBACK_SELECTED);
    assert(!eg_ota_sleep_quiescent(ota)&&hold_live&&!eg_ota_shutdown(ota)&&!hold_live);

    reset_activation(ota,caps,ESP_OTA_IMG_ABORTED);
    assert(eg_ota_trial_status(ota)==EG_OTA_TRIAL_UNKNOWN&&!eg_ota_sleep_quiescent(ota));
    assert(!eg_ota_power_bind(ota,hold_cb)&&hold_live);
    assert(try_begin(ota,c,&ignored)==ESP_ERR_INVALID_STATE&&!ignored);
    assert(!eg_ota_shutdown(ota)&&!hold_live);

    reset_activation(ota,caps,ESP_OTA_IMG_VALID);assert(!eg_ota_power_bind(ota,hold_cb));
    t=stage(ota,c);mutation_error=ESP_FAIL;
    assert(eg_ota_activate(ota,t,scratch,sizeof(scratch))==ESP_FAIL&&ota->progress.state==EG_OTA_QUARANTINED);
    assert(hold_live&&!eg_ota_sleep_quiescent(ota)&&eg_ota_shutdown(ota)==ESP_FAIL);
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);assert(!eg_ota_power_bind(ota,hold_cb));
    t=stage(ota,c);ignore_selection=true;
    assert(eg_ota_activate(ota,t,scratch,sizeof(scratch))==ESP_ERR_INVALID_STATE&&ota->progress.state==EG_OTA_QUARANTINED);
    reset_activation(ota,caps,ESP_OTA_IMG_PENDING_VERIFY);assert(!eg_ota_power_bind(ota,hold_cb));
    release_error=ESP_FAIL;
    assert(eg_ota_trial_accept(ota,true)==ESP_FAIL&&ota->progress.state==EG_OTA_QUARANTINED&&hold_live);
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);assert(!eg_ota_power_bind(ota,hold_cb));
    t=begin(ota,c);release_error=ESP_FAIL;
    assert(eg_ota_cancel(ota,t)==ESP_FAIL&&ota->progress.state==EG_OTA_QUARANTINED&&hold_live);

    /* Native metadata drift cannot make an aborted write sleep-eligible. */
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);assert(!eg_ota_power_bind(ota,hold_cb));
    t=begin(ota,c);assert(!eg_ota_write(ota,t,0,chunk,32));boot=1;
    assert(eg_ota_write(ota,t,32,chunk,32)==ESP_ERR_INVALID_STATE&&!live);
    assert(eg_ota_trial_status(ota)==EG_OTA_TRIAL_UNKNOWN&&hold_live&&!eg_ota_sleep_quiescent(ota));
    assert(!eg_ota_shutdown(ota)&&!hold_live);
    /* A stale boot slot before selection is uncertain metadata, not retryable. */
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);assert(!eg_ota_power_bind(ota,hold_cb));
    t=stage(ota,c);boot=1;
    assert(eg_ota_activate(ota,t,scratch,sizeof(scratch))==ESP_ERR_INVALID_STATE&&!selections);
    assert(ota->progress.state==EG_OTA_QUARANTINED&&hold_live&&!eg_ota_sleep_quiescent(ota));
    assert(eg_ota_shutdown(ota)==ESP_ERR_INVALID_STATE&&hold_live);
    reset_activation(ota,caps,ESP_OTA_IMG_VALID);
    t=stage(ota,c);assert(!eg_ota_activate(ota,t,scratch,sizeof(scratch))&&!hold_live);
    assert(!eg_ota_shutdown(ota)); /* activation without optional power */
}
#endif
#ifdef EG_SERVICES_TEST
void service_image(uint8_t *wire,uint8_t *image,uint32_t bytes)
{
    board.id="guition-jc4880p443c-i-w-y";
    board.variant="f16r32-hex-rev3";
    board.configured_flash_mb=16;
    flash_bytes=16*1048576;
    key=EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1");assert(key);
    eg_ota_candidate_t c={.compatibility=EG_OTA_COMPATIBILITY_ID,.layout_version=1,.image_bytes=bytes};
    manifest(&c,wire);
    for(uint32_t i=0;i<bytes;++i)image[i]=chunk[i%sizeof(chunk)];
}
void service_trial(void)
{
    assert(verified_bytes==stream_bytes && verified_bytes>256);
    assert(!live && selections==1 && running==0 && boot==1 && native_states[1]==ESP_OTA_IMG_NEW);
    running=boot;native_states[1]=ESP_OTA_IMG_PENDING_VERIFY;
    EVP_PKEY_free(key);key=NULL;
}
void service_trial_check(bool accept)
{
    assert(!live && (accept ? (accepts==1 && !rejects && boot==1 && native_states[1]==ESP_OTA_IMG_VALID)
                            : (rejects==1 && !accepts && boot==0 && native_states[1]==ESP_OTA_IMG_INVALID)));
}
int standalone_ota(void)
#else
int main(void)
#endif
{
#ifdef EG_BUILD_HAS_STORAGE_FLASH
 mask|=1u<<6;
#endif
 eg_capabilities_t caps;eg_ota_t ota={0};eg_ota_status_t status;
 eg_ota_identity_t identity=eg_ota_identity();
 assert(!strcmp(identity.target,TARGET_NAME)&&!strcmp(identity.version,"0.0.1"));
 assert(!strcmp(identity.compatibility,EG_OTA_COMPATIBILITY_ID)&&identity.layout_version==1);
 assert(eg_capabilities_init(&caps,0,0,0));
 assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 assert(eg_capabilities_init(&caps,0,0,EG_CAP_OTA));
 assert(!eg_ota_status(&ota,&status)&&!status.slot_bytes);
 assert(!eg_ota_status(&ota,NULL));
 flash_error=ESP_FAIL;assert(eg_ota_init(&ota,&caps)==ESP_FAIL&&!caps.ready);flash_error=0;
 flash_bytes=2*1048576;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_SIZE);flash_bytes=4*1048576;
 unsigned valid=mask;
 for(unsigned i=0;i<6;++i){mask=valid&~(1u<<i);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE&&!caps.ready);}
 mask=valid^(1u<<6);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 mask=valid|(1u<<7);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);mask=valid;
 parts[1].size--;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);parts[1].size++;
 parts[2].address++;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);parts[2].address--;
 running=-1;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);running=0;
 boot=7;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);boot=0;
 assert(eg_ota_init(&ota,&caps)==ESP_OK&&(caps.ready&EG_CAP_OTA));
 assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_status(&ota,&status)&&status.running_slot==0&&status.boot_slot==0&&status.inactive_slot==1&&status.slot_bytes==EG_OTA_SLOT_BYTES);
 eg_ota_candidate_t c={.compatibility=EG_OTA_COMPATIBILITY_ID,.layout_version=1,.image_bytes=EG_OTA_SLOT_BYTES};
 assert(eg_ota_compatible(&ota,&c)==ESP_OK);
 c.image_bytes++;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_SIZE);
 c.image_bytes=0;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_SIZE);
 c.image_bytes=1;c.compatibility[64]='x';assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_VERSION);c.compatibility[64]=0;
 c.layout_version=2;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_VERSION);c.layout_version=1;
 assert(eg_ota_compatible(&ota,NULL)==ESP_ERR_INVALID_ARG);
 assert(eg_ota_shutdown(&ota)==ESP_OK&&!caps.ready&&!ota.caps);
 assert(eg_ota_shutdown(&ota)==ESP_ERR_INVALID_STATE);
 running=1;boot=0;assert(eg_ota_init(&ota,&caps)==ESP_OK);
 assert(eg_ota_status(&ota,&status)&&status.inactive_slot==0&&status.boot_slot==0);
 assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_shutdown(&ota)==ESP_OK);boot=1;
 assert(eg_ota_init(&ota,&caps)==ESP_OK&&eg_ota_compatible(&ota,&c)==ESP_OK);
 assert(eg_capabilities_set_ready(&caps,EG_CAP_OTA,false));
 assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_shutdown(&ota)==ESP_OK);
 key=EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1");assert(key);
 streaming(&ota,&caps,&c);
#ifdef EG_BUILD_HAS_OTA_ACTIVATION
 activation(&ota,&caps,&c);
 unified(&ota,&caps,&c);
#endif
 EVP_PKEY_free(key);
 return 0;
}
