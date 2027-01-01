#include "eg_ota_stream.h"
#ifdef EG_LIMIT_OTA_MAX
#include "eg_workload.h"
#endif

_Static_assert(EG_OTA_STREAM_BUFFER_BYTES<=EG_OTA_CHUNK_MAX &&
    EG_OTA_STREAM_BUFFER_BYTES%EG_OTA_WRITE_ALIGNMENT==0,"stream alignment");
_Static_assert(sizeof(eg_ota_stream_result_t)<=24,"stream result budget");

static esp_err_t read_exact(const eg_ota_stream_source_t *s,uint8_t *p,size_t bytes)
{
    while(bytes){
        size_t n=0;
        esp_err_t e=s->read(s->context,p,bytes,&n);
        if(e)return e;
        if(!n||n>bytes)return ESP_ERR_INVALID_SIZE;
        p+=n;bytes-=n;
    }
    return ESP_OK;
}
static void cleanup(eg_ota_stream_result_t *r,esp_err_t e)
{if(e&&!r->cleanup_error)r->cleanup_error=e;}

esp_err_t eg_ota_stream_install(eg_ota_t *ota,const uint8_t *manifest,size_t manifest_bytes,
    const eg_ota_stream_source_t *s,void *scratch,size_t capacity,eg_ota_stream_result_t *r)
{
    if(!r)return ESP_ERR_INVALID_ARG;
    *r=(eg_ota_stream_result_t){0};
    if(!ota||!manifest||!s||!s->open||!s->read||!s->close||!scratch||
       capacity<EG_OTA_STREAM_BUFFER_BYTES)return r->error=ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_ota_begin(ota,manifest,manifest_bytes,&r->token);
    eg_ota_progress_t p;
    if(e){
        if(eg_ota_progress(ota,&p)&&p.state==EG_OTA_QUARANTINED)cleanup(r,p.cleanup_error);
        return r->error=e;
    }
    if(!eg_ota_progress(ota,&p)||p.token!=r->token||p.state!=EG_OTA_WRITING)
        e=ESP_ERR_INVALID_STATE;
    else{
        r->image_bytes=p.image_bytes;
        e=s->open(s->context,r->image_bytes);
        while(!e&&r->written_bytes<r->image_bytes){
            size_t n=r->image_bytes-r->written_bytes;
            size_t limit=EG_OTA_STREAM_BUFFER_BYTES;
#ifdef EG_LIMIT_OTA_MAX
            limit=EG_WORK_ALLOWANCE(OTA,limit,EG_RESOURCE_BYTES,eg_work_pressure());
            limit-=limit%EG_OTA_WRITE_ALIGNMENT;
#endif
            if(n>limit)n=limit;
            e=read_exact(s,scratch,n);
            if(!e)e=eg_ota_write(ota,r->token,r->written_bytes,scratch,n);
            if(!e)r->written_bytes+=(uint32_t)n;
        }
        if(!e){
            size_t n=0;
            e=s->read(s->context,scratch,1,&n);
            if(!e&&n)e=ESP_ERR_INVALID_SIZE;
        }
        cleanup(r,s->close(s->context));
        if(!e&&r->cleanup_error)e=r->cleanup_error;
    }
    if(!e)e=eg_ota_finish(ota,r->token);
    if(e&&eg_ota_progress(ota,&p)&&p.token==r->token){
        r->written_bytes=p.written_bytes;
        if(p.state==EG_OTA_WRITING||p.state==EG_OTA_STAGED)
            cleanup(r,eg_ota_cancel(ota,r->token));
        else cleanup(r,p.cleanup_error);
    }
    return r->error=e;
}
