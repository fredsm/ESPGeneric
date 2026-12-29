#include "eg_auth_store.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <string.h>

#define PARTITION "eg_config"
#define NAMESPACE "management"
#define KEY "auth_v1"

bool eg_auth_record_valid(const eg_auth_record_t *v)
{
    if(!v||(v->read_groups&~EG_AUTH_GROUP_MASK)||(v->write_groups&~v->read_groups))return false;
    uint8_t any=0;
    for(unsigned i=0;i<EG_AUTH_DIGEST_BYTES;++i)any|=v->digest[i];
    return (v->read_groups!=0)==(any!=0);
}

static void encode(const eg_auth_record_t *v,uint8_t *wire)
{
    wire[0]='E';wire[1]='A';wire[2]=1;wire[3]=EG_AUTH_WIRE_SIZE;
    wire[4]=(uint8_t)v->read_groups;wire[5]=(uint8_t)(v->read_groups>>8);
    wire[6]=(uint8_t)v->write_groups;wire[7]=(uint8_t)(v->write_groups>>8);
    memcpy(wire+8,v->digest,EG_AUTH_DIGEST_BYTES);
}

static eg_config_status_t decode(const uint8_t *wire,eg_auth_record_t *v)
{
    if(wire[0]!='E'||wire[1]!='A'||wire[3]!=EG_AUTH_WIRE_SIZE)return EG_CONFIG_INVALID;
    if(wire[2]!=1)return EG_CONFIG_UNSUPPORTED;
    eg_auth_record_t candidate={.read_groups=(uint16_t)(wire[4]|((uint16_t)wire[5]<<8)),
        .write_groups=(uint16_t)(wire[6]|((uint16_t)wire[7]<<8))};
    memcpy(candidate.digest,wire+8,EG_AUTH_DIGEST_BYTES);
    if(!eg_auth_record_valid(&candidate))return EG_CONFIG_INVALID;
    *v=candidate;
    return EG_CONFIG_LOADED;
}

static void fail(eg_auth_store_t *state,esp_err_t error)
{
    *state=(eg_auth_store_t){.status=EG_CONFIG_UNAVAILABLE,.error=error};
}

void eg_auth_store_load(eg_auth_store_t *state)
{
    if(!state)return;
    *state=(eg_auth_store_t){.status=EG_CONFIG_DEFAULTS};
    esp_err_t error=nvs_flash_init_partition(PARTITION);
    if(error){fail(state,error);return;}
    nvs_handle_t handle;
    error=nvs_open_from_partition(PARTITION,NAMESPACE,NVS_READONLY,&handle);
    if(error==ESP_OK){
        uint8_t wire[EG_AUTH_WIRE_SIZE];size_t size=sizeof(wire);
        error=nvs_get_blob(handle,KEY,wire,&size);
        if(error==ESP_OK)state->status=size==sizeof(wire)?decode(wire,&state->value):EG_CONFIG_INVALID;
        else if(error==ESP_ERR_NVS_INVALID_LENGTH||error==ESP_ERR_NVS_TYPE_MISMATCH){
            state->status=EG_CONFIG_INVALID;state->error=error;
        }else if(error!=ESP_ERR_NVS_NOT_FOUND)fail(state,error);
        nvs_close(handle);
    }else if(error!=ESP_ERR_NVS_NOT_FOUND)fail(state,error);
    error=nvs_flash_deinit_partition(PARTITION);
    if(error)fail(state,error);
}

eg_config_save_result_t eg_auth_store_save(eg_auth_store_t *state,const eg_config_state_t *core,
    const eg_auth_record_t *next)
{
    if(!eg_auth_record_valid(next))return EG_SAVE_INVALID;
    if(!state||!core||!eg_config_writable(core)||
       (state->status!=EG_CONFIG_DEFAULTS&&state->status!=EG_CONFIG_LOADED)||
       !eg_auth_record_valid(&state->value))return EG_SAVE_BLOCKED;
    if(state->value.read_groups==next->read_groups&&state->value.write_groups==next->write_groups&&
       !memcmp(state->value.digest,next->digest,EG_AUTH_DIGEST_BYTES))return EG_SAVE_UNCHANGED;
    uint8_t wire[EG_AUTH_WIRE_SIZE];encode(next,wire);
    esp_err_t error=nvs_flash_init_partition(PARTITION);
    if(error){fail(state,error);return EG_SAVE_IO;}
    nvs_handle_t handle;
    error=nvs_open_from_partition(PARTITION,NAMESPACE,NVS_READWRITE,&handle);
    if(error==ESP_OK){
        error=nvs_set_blob(handle,KEY,wire,sizeof(wire));
        if(error==ESP_OK)error=nvs_commit(handle);
        nvs_close(handle);
    }
    const esp_err_t cleanup=nvs_flash_deinit_partition(PARTITION);
    if(error==ESP_OK)error=cleanup;
    if(error){fail(state,error);return EG_SAVE_IO;}
    state->value=*next;state->status=EG_CONFIG_LOADED;state->error=ESP_OK;
    return EG_SAVE_OK;
}
