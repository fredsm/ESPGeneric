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
enum { MODE_MASK=3u, UPPER=4u, RETURN_SHIFT=3u, STATE_MASK=7u };
static eg_keyboard_mode_t mode_of(const eg_keyboard_t *k)
{ return (eg_keyboard_mode_t)(k->mode_state&MODE_MASK); }
static bool digit(char c){return c>='0'&&c<='9';}
static void remember_page(eg_keyboard_t *k,uint8_t page)
{ k->mode_state=(uint8_t)((k->mode_state&STATE_MASK)|(page<<RETURN_SHIFT)); }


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
    k->mode_state=0;k->page=0;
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
    if (!r->workspace || !r->destination || !r->maximum || r->initial_mode>EG_KEYBOARD_MODE_DIGITS_ONLY ||
        r->workspace_capacity<bytes || r->destination_capacity<bytes ||
        r->initial_length>r->maximum || (!r->initial && r->initial_length) ||
        overlap(r->workspace,bytes,r->destination,bytes) ||
        overlap(r->workspace,bytes,r->initial,r->initial_length) ||
        overlap(r->workspace,bytes,k,sizeof(*k)) || overlap(r->destination,bytes,k,sizeof(*k)))
        return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<r->initial_length;++i)
        if(!printable(r->initial[i]) || (r->initial_mode==EG_KEYBOARD_MODE_DIGITS_ONLY&&!digit(r->initial[i])))return ESP_ERR_INVALID_ARG;
    /* All validation precedes mutation; no hidden allocation or retained initial pointer. */
    wipe(r->workspace,bytes);
    if(r->initial_length) memcpy(r->workspace,r->initial,r->initial_length);
    k->workspace=r->workspace;k->destination=r->destination;k->validate=r->validate;k->context=r->context;
    k->length=(uint16_t)r->initial_length;k->cursor=k->length;k->maximum=r->maximum;
    k->allow_empty=r->allow_empty;k->sensitive=r->sensitive;k->active=true;
    k->mode_state=r->initial_mode;k->page=0;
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
    if(!printable(c)||(mode_of(k)==EG_KEYBOARD_MODE_DIGITS_ONLY&&!digit(c)))return ESP_ERR_INVALID_ARG;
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
/* Uppercase is persistent within the session; direct editor insertion
 * still takes literal ASCII. Mode changes reset to the first data page,
 * MORE restores the last data page within the current mode. */
esp_err_t eg_keyboard_mode_view(const eg_keyboard_t *k,uint32_t token,const eg_keyboard_layout_t *l,eg_keyboard_mode_view_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_keyboard_mode_view_t){0};
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    if(!l)return ESP_ERR_INVALID_ARG;
    eg_keyboard_mode_t mode=mode_of(k);
    uint8_t edit,pages=eg_keyboard_mode_pages(l,mode,&edit);
    if(!pages||!edit)return ESP_ERR_NOT_SUPPORTED;
    /* The packed return page has five bits. All current groups are <= 16
     * pages; fail closed if a future geometry grows beyond the encoding. */
    if(edit>32)return ESP_ERR_NOT_SUPPORTED;
    *out=(eg_keyboard_mode_view_t){.mode=(uint8_t)mode,.page=k->page<pages?k->page:0,
        .pages=pages,.first_edit=edit,.uppercase=(k->mode_state&UPPER)!=0};
    return ESP_OK;
}
esp_err_t eg_keyboard_mode_reset_page(eg_keyboard_t *k,uint32_t token)
{
    if(!editing(k,token))return ESP_ERR_INVALID_STATE;
    k->page=0;remember_page(k,0);return ESP_OK;
}
static esp_err_t switch_mode(eg_keyboard_t *k,const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode)
{
    if(mode_of(k)==EG_KEYBOARD_MODE_DIGITS_ONLY)return ESP_ERR_INVALID_STATE;
    if(!eg_keyboard_mode_pages(l,mode,NULL))return ESP_ERR_NOT_SUPPORTED;
    k->mode_state=(uint8_t)((k->mode_state&UPPER)|mode);k->page=0;return ESP_OK;
}
esp_err_t eg_keyboard_activate(eg_keyboard_t *k,uint32_t token,const eg_keyboard_layout_t *l,uint8_t index)
{
    eg_keyboard_mode_view_t v;esp_err_t err=eg_keyboard_mode_view(k,token,l,&v);
    if(err)return err;
    eg_keyboard_key_t key;
    if(!eg_keyboard_mode_page_at(l,(eg_keyboard_mode_t)v.mode,v.page,index,&key))return ESP_ERR_INVALID_ARG;
    switch(key.action){
    case EG_KEYBOARD_KEY_CHARACTER:{
        char c=key.character;
        if(v.uppercase&&v.mode==EG_KEYBOARD_MODE_ALPHABET&&c>='a'&&c<='z')c=(char)(c-'a'+'A');
        return eg_keyboard_insert(k,token,c);
    }
    case EG_KEYBOARD_KEY_SPACE:return eg_keyboard_insert(k,token,' ');
    case EG_KEYBOARD_KEY_CASE:k->mode_state^=UPPER;return ESP_OK;
    case EG_KEYBOARD_KEY_ALPHABET:return switch_mode(k,l,EG_KEYBOARD_MODE_ALPHABET);
    case EG_KEYBOARD_KEY_NUMERIC:return switch_mode(k,l,EG_KEYBOARD_MODE_NUMERIC);
    case EG_KEYBOARD_KEY_SYMBOLS:return switch_mode(k,l,EG_KEYBOARD_MODE_SYMBOLS);
    case EG_KEYBOARD_KEY_BACKSPACE:return eg_keyboard_backspace(k,token);
    case EG_KEYBOARD_KEY_DELETE:return eg_keyboard_delete(k,token);
    case EG_KEYBOARD_KEY_LEFT:return eg_keyboard_cursor(k,token,k->cursor?k->cursor-1u:0);
    case EG_KEYBOARD_KEY_RIGHT:return eg_keyboard_cursor(k,token,k->cursor<k->length?k->cursor+1u:k->length);
    case EG_KEYBOARD_KEY_CLEAR:return eg_keyboard_clear(k,token);
    case EG_KEYBOARD_KEY_ENTER:return eg_keyboard_confirm(k,token);
    case EG_KEYBOARD_KEY_CANCEL:return eg_keyboard_cancel(k,token);
    case EG_KEYBOARD_KEY_MORE:
        if(v.page<v.first_edit){
            if(v.first_edit==v.pages)return ESP_ERR_NOT_SUPPORTED;
            remember_page(k,v.page);k->page=v.first_edit;
        }else{
            uint8_t saved=k->mode_state>>RETURN_SHIFT;
            k->page=saved<v.first_edit?saved:0;
        }
        return ESP_OK;
    case EG_KEYBOARD_KEY_PAGE_NEXT:
    case EG_KEYBOARD_KEY_PAGE_PREVIOUS:{
        uint8_t start=v.page<v.first_edit?0:v.first_edit;
        uint8_t end=v.page<v.first_edit?v.first_edit:v.pages;
        if(key.action==EG_KEYBOARD_KEY_PAGE_NEXT)k->page=v.page+1u<end?(uint8_t)(v.page+1u):start;
        else k->page=v.page>start?(uint8_t)(v.page-1u):(uint8_t)(end-1u);
        return ESP_OK;
    }
    default:return ESP_ERR_INVALID_ARG;
    }
}
