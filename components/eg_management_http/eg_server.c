#include "eg_server.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_server_t)<=64,"server owner state budget");
#endif
static bool owner(const eg_server_t *s)
{return s&&s->initialized&&s->owner_task==xTaskGetCurrentTaskHandle();}
static bool mutable(const eg_server_t *s)
{return owner(s)&&!s->busy&&!(s->connections->events&&s->connections->events->dispatching);}
static bool ip_kind(unsigned k)
{return k==EG_CONN_STA||k==EG_CONN_AP||k==EG_CONN_ETHERNET;}
static bool ready(const eg_server_t *s,unsigned kind,eg_conn_status_t *c,eg_net_status_t *n)
{
    return ip_kind(kind)&&eg_conn_status(s->connections,kind,c)==ESP_OK&&c->state==EG_CONN_READY&&
        c->mode!=EG_CONN_OFF&&c->generation&&eg_net_status(s->network,kind,n)==ESP_OK&&
        n->state==EG_NET_IP&&n->generation==c->generation&&n->ip.ip.addr;
}
static bool live(const eg_server_t *s)
{
    eg_conn_status_t c;eg_net_status_t n;
    return ready(s,s->kind,&c,&n)&&(c.owners&(UINT32_C(1)<<s->owner))&&
        c.generation==s->generation&&n.ip.ip.addr==s->ip;
}

esp_err_t eg_server_init(eg_server_t *s,eg_network_t *n,eg_connectivity_t *c,
    unsigned id,eg_server_hold_t hold,void *context)
{
    if(!s||!n||!c||id>=EG_CONN_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    if(s->initialized||!n->initialized||!c->initialized||n->connections!=c||
        n->owner!=xTaskGetCurrentTaskHandle())return ESP_ERR_INVALID_STATE;
    *s=(eg_server_t){.network=n,.connections=c,.owner_task=n->owner,.owner=(uint8_t)id,
        .hold=hold,.hold_context=context,.initialized=true};
    return ESP_OK;
}

/* Caller holds busy; retain ownership if native cleanup is uncertain. */
static esp_err_t cleanup(eg_server_t *s)
{
    esp_err_t e=ESP_OK;s->active=false;
    if(s->attempted){
        e=s->backend->stop(s,s->context);
        if(e)goto fail;
        s->attempted=false;s->handle=NULL;
    }
    if(s->leased){
        e=eg_conn_release(s->connections,s->kind,s->owner);
        if(e)goto fail;
        s->leased=false;
    }
    if(s->held){
        e=s->hold(s->hold_context,false);
        if(e)goto fail;
        s->held=false;
    }
    s->backend=NULL;s->context=NULL;s->generation=0;s->ip=0;
    return ESP_OK;
fail:
    s->cleanup_error=e;s->quarantined=true;return e;
}

esp_err_t eg_server_start(eg_server_t *s,unsigned kind,uint16_t port,
    const eg_server_backend_t *backend,void *context)
{
    if(!port||!backend||!backend->start||!backend->stop||!ip_kind(kind))return ESP_ERR_INVALID_ARG;
    if(!mutable(s)||!eg_server_sleep_quiescent(s))return ESP_ERR_INVALID_STATE;
    eg_conn_status_t c;eg_net_status_t n;
    if(!ready(s,kind,&c,&n)||(c.owners&(UINT32_C(1)<<s->owner)))return ESP_ERR_INVALID_STATE;
    s->busy=true;s->kind=(uint8_t)kind;s->generation=c.generation;s->ip=n.ip.ip.addr;
    s->backend=backend;s->context=context;s->error=ESP_OK;s->cleanup_error=ESP_OK;
    esp_err_t e=eg_conn_request(s->connections,kind,s->owner);
    if(e==ESP_OK){
        s->leased=true;
        if(s->hold){
            /* Even failed acquisition may need native lock reconciliation. */
            s->held=true;e=s->hold(s->hold_context,true);
        }
        if(e==ESP_OK&&!live(s))e=ESP_ERR_INVALID_STATE;
        if(e==ESP_OK){s->attempted=true;e=backend->start(s,context,port);}
    }
    if(e){s->error=e;(void)cleanup(s);}else s->active=true;
    s->busy=false;return e;
}

esp_err_t eg_server_pump(eg_server_t *s)
{
    if(!mutable(s)||s->quarantined)return ESP_ERR_INVALID_STATE;
    if(!s->active)return ESP_OK;
    s->busy=true;
    esp_err_t e=eg_net_pump(s->network,0);
    if(e==ESP_OK&&!live(s))e=ESP_ERR_INVALID_STATE;
    if(e){s->error=e;(void)cleanup(s);}
    else if(s->backend->pump)s->backend->pump(s,s->context);
    s->busy=false;return e;
}
esp_err_t eg_server_stop(eg_server_t *s)
{
    if(!s)return ESP_ERR_INVALID_ARG;
    if(!s->initialized)return ESP_OK;
    if(!mutable(s)||s->quarantined)return ESP_ERR_INVALID_STATE;
    s->busy=true;esp_err_t e=cleanup(s);s->busy=false;return e;
}
bool eg_server_sleep_quiescent(const eg_server_t *s)
{
    return s&&s->initialized&&!s->busy&&!s->active&&!s->leased&&!s->held&&!s->attempted&&!s->quarantined;
}
