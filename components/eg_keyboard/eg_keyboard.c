#include "eg_keyboard.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_keyboard_t)<=40,"keyboard session must remain compact");
#endif

static bool dispatching(const eg_event_bus_t *events) { return events && events->dispatching; }
static bool ready(const eg_keyboard_t *k)
{
    const uint32_t required=EG_CAP_UI|EG_CAP_KEYBOARD;
    return k && k->caps && (k->caps->ready&required)==required;
}
static bool mutable(const eg_keyboard_t *k)
{ return k && k->caps && !k->busy && !dispatching(k->events); }
static bool matches(const eg_keyboard_t *k,uint32_t token)
{ return k && k->active && token && token==k->serial; }
static bool editing(const eg_keyboard_t *k,uint32_t token)
{ return mutable(k) && ready(k) && matches(k,token); }
static bool printable(char c) { return (unsigned char)c>=32 && (unsigned char)c<=126; }

/* Integer range arithmetic avoids unrelated pointer subtraction and overflow. */
static bool overlap(const void *a,size_t n,const void *b,size_t m)
{
    if (!n || !m) return false;
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y ? y-x<n : x-y<m;
}
static void wipe(char *p,size_t n)
{
    volatile char *out=p;
    while(n--) *out++=0;
}
static void close_session(eg_keyboard_t *k)
{
    wipe(k->workspace,(size_t)k->maximum+1);
    k->workspace=NULL;k->destination=NULL;k->validate=NULL;k->context=NULL;
    k->length=0;k->cursor=0;k->maximum=0;
    k->active=false;k->busy=false;k->allow_empty=false;k->sensitive=false;
}

esp_err_t eg_keyboard_init(eg_keyboard_t *k,eg_capabilities_t *caps,const eg_event_bus_t *events)
{
    if (!k || !caps) return ESP_ERR_INVALID_ARG;
    if (k->caps || k->active || k->busy || dispatching(events) ||
        !(caps->compiled&EG_CAP_KEYBOARD) || (caps->ready&EG_CAP_KEYBOARD)) return ESP_ERR_INVALID_STATE;
    if ((caps->ready&EG_CAP_UI) && !eg_capabilities_set_ready(caps,EG_CAP_KEYBOARD,true))
        return ESP_ERR_INVALID_STATE;
    uint32_t serial=k->serial;
    *k=(eg_keyboard_t){.caps=caps,.events=events,.serial=serial};
    return ESP_OK;
}
esp_err_t eg_keyboard_shutdown(eg_keyboard_t *k)
{
    if (!k) return ESP_ERR_INVALID_ARG;
    if (!k->caps) return ESP_OK;
    if (!mutable(k)) return ESP_ERR_INVALID_STATE;
    if (k->active) close_session(k);
    (void)eg_capabilities_set_ready(k->caps,EG_CAP_KEYBOARD,false);
    uint32_t serial=k->serial;
    *k=(eg_keyboard_t){.serial=serial};
    return ESP_OK;
}
bool eg_keyboard_active(const eg_keyboard_t *k) { return k && k->active; }

esp_err_t eg_keyboard_open(eg_keyboard_t *k,const eg_keyboard_request_t *r,uint32_t *token)
{
    if (!token) return ESP_ERR_INVALID_ARG;
    *token=0;
    if (!k || !r) return ESP_ERR_INVALID_ARG;
    if (!mutable(k) || !ready(k) || k->active || k->serial==UINT32_MAX) return ESP_ERR_INVALID_STATE;
    size_t bytes=(size_t)r->maximum+1;
    if (!r->workspace || !r->destination || !r->maximum ||
        r->workspace_capacity<bytes || r->destination_capacity<bytes ||
        r->initial_length>r->maximum || (!r->initial && r->initial_length) ||
        overlap(r->workspace,bytes,r->destination,bytes) ||
        overlap(r->workspace,bytes,r->initial,r->initial_length) ||
        overlap(r->workspace,bytes,k,sizeof(*k)) || overlap(r->destination,bytes,k,sizeof(*k)))
        return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<r->initial_length;++i) if(!printable(r->initial[i])) return ESP_ERR_INVALID_ARG;
    /* All validation precedes mutation; no hidden allocation or retained initial pointer. */
    wipe(r->workspace,bytes);
    if(r->initial_length) memcpy(r->workspace,r->initial,r->initial_length);
    k->workspace=r->workspace;k->destination=r->destination;k->validate=r->validate;k->context=r->context;
    k->length=(uint16_t)r->initial_length;k->cursor=k->length;k->maximum=r->maximum;
    k->allow_empty=r->allow_empty;k->sensitive=r->sensitive;k->active=true;
    *token=++k->serial;
    return ESP_OK;
}
esp_err_t eg_keyboard_view(const eg_keyboard_t *k,uint32_t token,eg_keyboard_view_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_keyboard_view_t){0};
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    *out=(eg_keyboard_view_t){.text=k->workspace,.length=k->length,.cursor=k->cursor,
        .maximum=k->maximum,.sensitive=k->sensitive};
    return ESP_OK;
}
esp_err_t eg_keyboard_insert(eg_keyboard_t *k,uint32_t token,char c)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(!printable(c))return ESP_ERR_INVALID_ARG;
    if(k->length==k->maximum)return ESP_ERR_NO_MEM;
    memmove(k->workspace+k->cursor+1,k->workspace+k->cursor,(size_t)(k->length-k->cursor)+1);
    k->workspace[k->cursor++]=c;++k->length;
    return ESP_OK;
}
esp_err_t eg_keyboard_cursor(eg_keyboard_t *k,uint32_t token,uint16_t position)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(position>k->length)return ESP_ERR_INVALID_ARG;
    k->cursor=position;return ESP_OK;
}
static void erase_at(eg_keyboard_t *k,uint16_t pos)
{
    memmove(k->workspace+pos,k->workspace+pos+1,(size_t)(k->length-pos));
    k->workspace[k->length--]=0;
}
esp_err_t eg_keyboard_backspace(eg_keyboard_t *k,uint32_t token)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(k->cursor)erase_at(k,--k->cursor);
    return ESP_OK;
}
esp_err_t eg_keyboard_delete(eg_keyboard_t *k,uint32_t token)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(k->cursor<k->length)erase_at(k,k->cursor);
    return ESP_OK;
}
esp_err_t eg_keyboard_clear(eg_keyboard_t *k,uint32_t token)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    wipe(k->workspace,(size_t)k->maximum+1);k->length=0;k->cursor=0;
    return ESP_OK;
}
esp_err_t eg_keyboard_confirm(eg_keyboard_t *k,uint32_t token)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(!k->allow_empty && !k->length)return ESP_ERR_INVALID_ARG;
    if(k->validate){
        k->busy=true;
        esp_err_t err=k->validate(k->context,k->workspace,k->length);
        k->busy=false;
        if(err)return err;
        if(!ready(k))return ESP_ERR_INVALID_STATE;
    }
    /* Clear stale tail bytes in the caller's declared destination span. */
    wipe(k->destination,(size_t)k->maximum+1);
    memcpy(k->destination,k->workspace,(size_t)k->length+1);
    close_session(k);return ESP_OK;
}
esp_err_t eg_keyboard_cancel(eg_keyboard_t *k,uint32_t token)
{
    if(!mutable(k) || !matches(k,token))return ESP_ERR_INVALID_STATE;
    close_session(k);return ESP_OK;
}
