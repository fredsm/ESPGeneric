#include "eg_peripherals.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_peripherals_t)<=32, "peripheral manager context budget");
_Static_assert(sizeof(eg_peripheral_session_t)<=24, "peripheral session budget");
_Static_assert(sizeof(eg_peripheral_provider_t)<=24, "immutable provider budget");
_Static_assert(sizeof(eg_peripheral_reading_t)<=32, "caller-owned reading budget");
#endif
_Static_assert(EG_MEASURE_COUNT<32, "measurement mask budget");

static bool mutable(const eg_peripherals_t *m)
{
    return m && m->initialized && !m->busy && !(m->events && m->events->dispatching);
}

static uint32_t hardware(uint8_t kind)
{
    switch(kind){
        case EG_BOARD_GPIO:return EG_CAP_GPIO;
        case EG_BOARD_I2C:return EG_CAP_I2C;
        case EG_BOARD_SPI:return EG_CAP_SPI;
        case EG_BOARD_UART:return EG_CAP_UART;
        default:return 0;
    }
}

static const eg_peripheral_provider_t *provider(const eg_peripherals_t *m,const eg_board_device_t *d)
{
    for(size_t i=0;i<m->provider_count;++i){
        const eg_peripheral_provider_t *p=&m->providers[i];
        if(p->kind==d->kind && !strcmp(p->driver,d->driver))return p;
    }
    return NULL;
}

/* Board device indices are the existing stable generated table positions,
 * not a second registry. Only explicitly marked entries are visible. */
static const eg_board_device_t *lookup(const char *id,uint8_t *index)
{
    if(!id || !eg_board_info()->routing_verified)return NULL;
    size_t count;
    const eg_board_device_t *d=eg_board_devices(&count);
    if(count>EG_PERIPHERAL_LIMIT)return NULL;
    for(size_t i=0;i<count;++i)if(d[i].peripheral && !strcmp(d[i].id,id)){
        if(index)*index=(uint8_t)i;
        return &d[i];
    }
    return NULL;
}

esp_err_t eg_peripherals_init(eg_peripherals_t *m,const eg_peripheral_provider_t *p,
                              size_t count,eg_capabilities_t *caps,eg_event_bus_t *events)
{
    if(!m || !caps || count>EG_PERIPHERAL_LIMIT || (count && !p))return ESP_ERR_INVALID_ARG;
    if(m->initialized || (events && events->dispatching) ||
       !(caps->compiled&EG_CAP_PERIPHERALS) || (caps->ready&EG_CAP_PERIPHERALS))return ESP_ERR_INVALID_STATE;
    size_t n;
    const eg_board_device_t *devices=eg_board_devices(&n);
    if(n>EG_PERIPHERAL_LIMIT || (n && (!devices || !eg_board_info()->routing_verified)))return ESP_ERR_INVALID_STATE;
    const uint32_t known=(EG_MEASURE_BIT(EG_MEASURE_COUNT)-1u)&~UINT32_C(1);
    for(size_t i=0;i<count;++i){
        if(!p[i].driver || !p[i].driver[0] || !hardware(p[i].kind) ||
           !p[i].open || !p[i].close || (p[i].measurements&~known) ||
           (!!p[i].sample!=!!p[i].measurements))return ESP_ERR_INVALID_ARG;
        for(size_t j=0;j<i;++j)
            if(p[j].kind==p[i].kind && !strcmp(p[j].driver,p[i].driver))return ESP_ERR_INVALID_ARG;
    }
    if(!eg_capabilities_set_ready(caps,EG_CAP_PERIPHERALS,true))return ESP_ERR_INVALID_STATE;
    *m=(eg_peripherals_t){.providers=p,.caps=caps,.events=events,.provider_count=(uint8_t)count,.initialized=true};
    return ESP_OK;
}

const eg_board_device_t *eg_peripherals_at(const eg_peripherals_t *m,size_t index)
{
    if(!m || !m->initialized || !eg_board_info()->routing_verified)return NULL;
    size_t count;
    const eg_board_device_t *d=eg_board_devices(&count);
    for(size_t i=0;i<count;++i)if(d[i].peripheral){
        if(!index)return &d[i];
        --index;
    }
    return NULL;
}
size_t eg_peripherals_count(const eg_peripherals_t *m)
{
    if(!m || !m->initialized || !eg_board_info()->routing_verified)return 0;
    size_t count,n=0;
    const eg_board_device_t *d=eg_board_devices(&count);
    for(size_t i=0;i<count;++i)if(d[i].peripheral)++n;
    return n;
}
const eg_board_device_t *eg_peripherals_find(const eg_peripherals_t *m,const char *id)
{
    return m && m->initialized?lookup(id,NULL):NULL;
}
eg_peripheral_availability_t eg_peripherals_availability(const eg_peripherals_t *m,const char *id)
{
    if(!m || !m->initialized || !(m->caps->ready&EG_CAP_PERIPHERALS))return EG_PERIPHERAL_UNAVAILABLE;
    uint8_t i;
    const eg_board_device_t *d=lookup(id,&i);
    if(!d)return EG_PERIPHERAL_NOT_CONFIGURED;
    uint32_t bit=UINT32_C(1)<<i;
    if(m->quarantined&bit)return EG_PERIPHERAL_QUARANTINED;
    uint32_t hw=hardware(d->kind);
    if(!hw || !(m->caps->silicon&hw))return EG_PERIPHERAL_UNSUPPORTED;
    if(!(m->caps->board&hw))return EG_PERIPHERAL_NOT_CONFIGURED;
    if(!provider(m,d))return EG_PERIPHERAL_MISSING_PROVIDER;
    return (m->occupied&bit)?EG_PERIPHERAL_ACTIVE:EG_PERIPHERAL_IDLE;
}

static bool session(const eg_peripheral_session_t *s)
{
    return s && s->self==s && s->manager && s->manager->initialized &&
           s->provider && s->index<EG_PERIPHERAL_LIMIT &&
           (s->manager->occupied&(UINT32_C(1)<<s->index));
}
static esp_err_t finish(eg_peripheral_session_t *s)
{
    eg_peripherals_t *m=s->manager;
    const uint32_t bit=UINT32_C(1)<<s->index;
    esp_err_t e=s->provider->close(s->context);
    if(e){s->cleanup_error=e;m->quarantined|=bit;}
    else {m->occupied&=~bit;*s=(eg_peripheral_session_t){0};}
    return e;
}
esp_err_t eg_peripheral_open(eg_peripherals_t *m,eg_peripheral_session_t *s,
                             const char *id,uint8_t owner,void *context)
{
    if(!s || !id || owner>=EG_RESOURCE_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    if(!mutable(m) || s->self || s->manager || s->provider || s->context || s->cleanup_error ||
       s->index || s->owner)return ESP_ERR_INVALID_STATE;
    eg_peripheral_availability_t a=eg_peripherals_availability(m,id);
    if(a==EG_PERIPHERAL_NOT_CONFIGURED)return ESP_ERR_NOT_FOUND;
    if(a==EG_PERIPHERAL_UNSUPPORTED || a==EG_PERIPHERAL_MISSING_PROVIDER)return ESP_ERR_NOT_SUPPORTED;
    if(a!=EG_PERIPHERAL_IDLE)return ESP_ERR_INVALID_STATE;
    uint8_t i;
    const eg_board_device_t *d=lookup(id,&i);
    if(!d)return ESP_ERR_INVALID_STATE;
    const eg_peripheral_provider_t *p=provider(m,d);
    if(!p)return ESP_ERR_INVALID_STATE;
    m->busy=true;
    m->occupied|=UINT32_C(1)<<i;
    *s=(eg_peripheral_session_t){.self=s,.manager=m,.provider=p,.context=context,.index=i,.owner=owner};
    esp_err_t e=p->open(context,d,owner);
    if(e)(void)finish(s);
    m->busy=false;
    return e;
}
esp_err_t eg_peripheral_read(eg_peripheral_session_t *s,eg_measure_kind_t kind,
                             uint64_t now,eg_peripheral_reading_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_peripheral_reading_t){.next_due_us=EG_PERIPHERAL_NO_DEADLINE};
    if(kind<=EG_MEASURE_NONE || kind>=EG_MEASURE_COUNT || now==EG_PERIPHERAL_NO_DEADLINE)return ESP_ERR_INVALID_ARG;
    if(!session(s) || !mutable(s->manager) || s->cleanup_error ||
       !(s->manager->caps->ready&EG_CAP_PERIPHERALS))return ESP_ERR_INVALID_STATE;
    if(!(s->provider->measurements&EG_MEASURE_BIT(kind)))return ESP_ERR_NOT_SUPPORTED;
    eg_peripheral_reading_t r={.next_due_us=EG_PERIPHERAL_NO_DEADLINE};
    s->manager->busy=true;
    esp_err_t e=s->provider->sample(s->context,kind,now,&r);
    s->manager->busy=false;
    if(e)return e;
    if(r.valid){
        if(r.next_due_us!=EG_PERIPHERAL_NO_DEADLINE || r.vector!=eg_measure_is_vector(kind))
            return ESP_ERR_INVALID_RESPONSE;
        if(r.vector){
            const int32_t limit=kind==EG_MEASURE_ACCEL_MG?16000:2000000;
            for(unsigned i=0;i<3;++i)if(r.axes[i]<-limit || r.axes[i]>limit)return ESP_ERR_INVALID_RESPONSE;
        }
        if((kind==EG_MEASURE_LEVEL && (r.value<0 || r.value>1)) ||
           (kind==EG_MEASURE_HUMIDITY_MPCT && (r.value<0 || r.value>100000)) ||
           (kind==EG_MEASURE_LATITUDE_E7 && (r.value< -900000000 || r.value>900000000)) ||
           (kind==EG_MEASURE_LONGITUDE_E7 && (r.value< -1800000000 || r.value>1800000000)))
            return ESP_ERR_INVALID_RESPONSE;
        *out=(eg_peripheral_reading_t){.sampled_us=now,.next_due_us=EG_PERIPHERAL_NO_DEADLINE,
                                      .kind=(uint8_t)kind,.valid=true,.vector=r.vector};
        if(r.vector)memcpy(out->axes,r.axes,sizeof(out->axes));
        else out->value=r.value;
    }else{
        if(r.next_due_us<=now || r.next_due_us==EG_PERIPHERAL_NO_DEADLINE)return ESP_ERR_INVALID_RESPONSE;
        out->next_due_us=r.next_due_us;out->kind=(uint8_t)kind;
    }
    return ESP_OK;
}
esp_err_t eg_peripheral_close(eg_peripheral_session_t *s)
{
    if(!s)return ESP_ERR_INVALID_ARG;
    if(!session(s) || !mutable(s->manager))return ESP_ERR_INVALID_STATE;
    if(s->cleanup_error)return s->cleanup_error;
    eg_peripherals_t *m=s->manager;
    m->busy=true;
    esp_err_t e=finish(s);
    m->busy=false;
    return e;
}
bool eg_peripherals_quiescent(const eg_peripherals_t *m)
{
    return m && m->initialized && !m->busy && !m->occupied && !m->quarantined;
}
esp_err_t eg_peripherals_shutdown(eg_peripherals_t *m)
{
    if(!m)return ESP_ERR_INVALID_ARG;
    if(!m->initialized)return ESP_OK;
    if(!mutable(m) || !eg_peripherals_quiescent(m))return ESP_ERR_INVALID_STATE;
    if(!eg_capabilities_set_ready(m->caps,EG_CAP_PERIPHERALS,false))return ESP_ERR_INVALID_STATE;
    *m=(eg_peripherals_t){0};
    return ESP_OK;
}
