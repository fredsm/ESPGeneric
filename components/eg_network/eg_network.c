#include "eg_network.h"
#ifdef EG_LIMIT_INTERFACES_MAX
#include "eg_workload.h"
#endif
#include "esp_event.h"
#include "lwip/def.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_network_t) <= 208, "network registry must remain compact");
#endif

static bool kind_valid(unsigned kind)
{
    return kind == EG_CONN_STA || kind == EG_CONN_AP ||
           kind == EG_CONN_ETHERNET || kind == EG_CONN_USB;
}

static bool owner(const eg_network_t *m)
{
    return m && m->initialized && m->owner == xTaskGetCurrentTaskHandle();
}

static bool mutable(const eg_network_t *m)
{
    return owner(m) && m->running && !m->busy &&
           !(m->events && m->events->dispatching);
}

/* Owner task only, or bridge with lock held. */
static eg_net_slot_t *find(eg_network_t *m, unsigned kind)
{
    for (unsigned i = 0; i < EG_NET_LIMIT; ++i)
        if (m->slots[i].netif && m->slots[i].status.kind == kind) return &m->slots[i];
    return NULL;
}

static const eg_net_slot_t *find_const(const eg_network_t *m, unsigned kind)
{
    for (unsigned i = 0; i < EG_NET_LIMIT; ++i)
        if (m->slots[i].netif && m->slots[i].status.kind == kind) return &m->slots[i];
    return NULL;
}

int eg_net_priority(unsigned kind)
{
    switch (kind) {
    case EG_CONN_ETHERNET: return 300;
    case EG_CONN_STA: return 200;
    case EG_CONN_USB: return 100;
    case EG_CONN_AP: return 0;
    default: return -1;
    }
}

static bool unicast(uint32_t network_order)
{
    uint32_t ip = lwip_ntohl(network_order);
    uint32_t first = ip >> 24;
    return first != 0 && first != 127 && first < 224 && ip != UINT32_MAX;
}

static bool ip_valid(const esp_netif_ip_info_t *ip)
{
    const uint32_t mask = lwip_ntohl(ip->netmask.addr);
    const uint32_t address = lwip_ntohl(ip->ip.addr);
    const uint32_t gateway = lwip_ntohl(ip->gw.addr);
    const uint32_t host = ~mask;
    /* Conservative IPv4 LAN support: contiguous /1..30 only. */
    if (!unicast(ip->ip.addr) || !mask || host < 3 || (host & (host + 1u)) ||
        !(address & host) || (address & host) == host) return false;
    return !gateway || (unicast(ip->gw.addr) && gateway != address &&
           (gateway & mask) == (address & mask) &&
           (gateway & host) && (gateway & host) != host);
}

static bool config_valid(unsigned kind, const eg_net_config_t *c)
{
    if (!c || c->mode > EG_NET_STATIC || (c->dns[1] && !c->dns[0])) return false;
    if (c->mode == EG_NET_DHCP)
        return kind != EG_CONN_AP && !c->ip.ip.addr && !c->ip.netmask.addr &&
               !c->ip.gw.addr && !c->dns[0] && !c->dns[1];
    return ip_valid(&c->ip) && (kind != EG_CONN_AP || (!c->ip.gw.addr && !c->dns[0] && !c->dns[1])) &&
           (!c->dns[0] || unicast(c->dns[0])) && (!c->dns[1] || unicast(c->dns[1]));
}

static esp_err_t configure(esp_netif_t *n, unsigned kind, const eg_net_config_t *c)
{
    esp_netif_flags_t flags = esp_netif_get_flags(n);
    if ((flags & ESP_NETIF_DHCP_CLIENT) && (flags & ESP_NETIF_DHCP_SERVER)) return ESP_ERR_INVALID_ARG;
    if ((kind == EG_CONN_AP && (flags & ESP_NETIF_DHCP_CLIENT)) ||
        (kind != EG_CONN_AP && (flags & ESP_NETIF_DHCP_SERVER))) return ESP_ERR_INVALID_ARG;
    if (c->mode == EG_NET_DHCP && !(flags & ESP_NETIF_DHCP_CLIENT)) return ESP_ERR_NOT_SUPPORTED;
    esp_err_t err;
    esp_netif_dhcp_status_t status;
    if (flags & ESP_NETIF_DHCP_CLIENT) {
        err = esp_netif_dhcpc_get_status(n, &status);
        if (err) return err;
        if (c->mode == EG_NET_DHCP) {
            /* Native link action starts a fresh INIT client. Re-starting a
             * stopped client here clears shared SDK DNS, so reject reuse. */
            if (status != ESP_NETIF_DHCP_INIT) return ESP_ERR_INVALID_STATE;
        } else if (status != ESP_NETIF_DHCP_STOPPED && (err = esp_netif_dhcpc_stop(n))) return err;
    }
    if (flags & ESP_NETIF_DHCP_SERVER) {
        err = esp_netif_dhcps_get_status(n, &status);
        if (err) return err;
        /* AP adapter may explicitly enable its server after configuration. */
        if (status != ESP_NETIF_DHCP_STOPPED && (err = esp_netif_dhcps_stop(n))) return err;
    }
    if (c->mode == EG_NET_STATIC) {
        err = esp_netif_set_ip_info(n, &c->ip);
        if (err) return err;
        for (unsigned i = 0; i < 2; ++i) {
            if (!c->dns[i]) continue;
            esp_netif_dns_info_t dns = {0};
            dns.ip.type = ESP_IPADDR_TYPE_V4;
            dns.ip.u_addr.ip4.addr = c->dns[i];
            err = esp_netif_set_dns_info(n, i == 0 ? ESP_NETIF_DNS_MAIN : ESP_NETIF_DNS_BACKUP, &dns);
            if (err) return err;
        }
    }
    const int priority = eg_net_priority(kind);
    return esp_netif_set_route_prio(n, priority) == priority ? ESP_OK : ESP_FAIL;
}

esp_err_t eg_net_init(eg_network_t *m, eg_connectivity_t *conn,
                      eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !conn || !caps) return ESP_ERR_INVALID_ARG;
    if (m->initialized || !conn->initialized || !conn->running ||
        conn->capabilities != caps || conn->events != events ||
        !(caps->compiled & EG_CAP_NETWORK) || (caps->ready & EG_CAP_NETWORK) ||
        (events && events->dispatching)) return ESP_ERR_INVALID_STATE;
    *m = (eg_network_t){.connections=conn, .capabilities=caps, .events=events,
        .owner=xTaskGetCurrentTaskHandle(), .lock=portMUX_INITIALIZER_UNLOCKED,
        .preferred=EG_NET_NONE, .native_default=EG_NET_NONE, .initialized=true, .running=true};
    return ESP_OK;
}

esp_err_t eg_net_start(eg_network_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (m->started) return ESP_OK;
    if (m->attempted) return m->stack_error;
    m->attempted = true;
    m->stack_error = esp_netif_init();
    if (!m->stack_error) {
        m->stack_error = esp_event_loop_create_default();
        /* Existing default loop is shareable. Never delete either global service. */
        if (m->stack_error == ESP_ERR_INVALID_STATE) m->stack_error = ESP_OK;
    }
    m->started = m->stack_error == ESP_OK;
    return m->stack_error;
}

esp_err_t eg_net_attach(eg_network_t *m, unsigned kind, uint32_t generation,
                        esp_netif_t *n, const eg_net_config_t *config)
{
    if (!kind_valid(kind) || !generation || !n || !config_valid(kind,config)) return ESP_ERR_INVALID_ARG;
    if (!mutable(m) || !m->started || find(m,kind) || esp_netif_is_netif_up(n))
        return ESP_ERR_INVALID_STATE;
    eg_conn_status_t conn;
    if (eg_conn_status(m->connections,kind,&conn) || conn.generation != generation ||
        conn.state != EG_CONN_STARTING) return ESP_ERR_INVALID_STATE;
    eg_net_slot_t *free_slot = NULL;
    for (unsigned i = 0; i < EG_NET_LIMIT; ++i) {
        if (m->slots[i].netif == n) return ESP_ERR_INVALID_ARG;
        if (!m->slots[i].netif && !free_slot) free_slot = &m->slots[i];
    }
    if (!free_slot) return ESP_ERR_NO_MEM;
#ifdef EG_LIMIT_INTERFACES_MAX
    unsigned attached=0;
    for (unsigned i=0; i<EG_NET_LIMIT; ++i) attached+=m->slots[i].netif!=NULL;
    if (attached>=EG_WORK_ALLOWANCE(INTERFACES,EG_NET_LIMIT,EG_RESOURCE_COUNT,eg_work_pressure())){
        eg_work_refused(EG_REFUSE_INTERFACE);
        return ESP_ERR_NO_MEM;
    }
#endif
    esp_err_t err = configure(n,kind,config);
    if (err) return err;
    taskENTER_CRITICAL(&m->lock);
    *free_slot = (eg_net_slot_t){.netif=n,
        .status={.generation=generation,.kind=(uint8_t)kind,.mode=config->mode}};
    taskEXIT_CRITICAL(&m->lock);
    return ESP_OK;
}

static bool live(const eg_network_t *m, const eg_net_slot_t *s)
{
    eg_conn_status_t c;
    return !eg_conn_status(m->connections,s->status.kind,&c) &&
           c.generation == s->status.generation && c.state >= EG_CONN_STARTING &&
           c.state <= EG_CONN_READY;
}

static void event(eg_network_t *m, unsigned kind, unsigned state, esp_err_t err)
{
    if (m->events)
        (void)eg_events_post(m->events, (eg_event_t){EG_EVENT_NETWORK_INTERFACE,(uint8_t)kind,(uint8_t)state,err});
}

static void refresh_route(eg_network_t *m)
{
    uint8_t preferred=EG_NET_NONE, actual=EG_NET_NONE;
    int priority=-1;
    bool any=false;
    esp_netif_t *n = m->started ? esp_netif_get_default_netif() : NULL;
    for (unsigned i=0;i<EG_NET_LIMIT;++i) {
        const eg_net_slot_t *s=&m->slots[i];
        if (!s->netif || !live(m,s) || s->status.state!=EG_NET_IP) continue;
        any=true;
        if (s->status.kind==EG_CONN_AP || !s->status.ip.gw.addr) continue;
        int p=eg_net_priority(s->status.kind);
        if (p>priority) {priority=p;preferred=s->status.kind;}
        if (n==s->netif) actual=s->status.kind;
    }
    (void)eg_capabilities_set_ready(m->capabilities,EG_CAP_NETWORK,any);
    m->preferred=preferred;
    m->native_default=actual;
}

esp_err_t eg_net_quiesce(eg_network_t *m, unsigned kind, uint32_t generation)
{
    if (!kind_valid(kind) || !generation) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    eg_net_slot_t *s=find(m,kind);
    eg_conn_status_t c;
    if (!s || s->status.generation!=generation ||
        eg_conn_status(m->connections,kind,&c) || c.generation!=generation ||
        c.state!=EG_CONN_STOPPING) return ESP_ERR_INVALID_STATE;
    bool changed=s->status.state!=EG_NET_DOWN || s->status.error;
    taskENTER_CRITICAL(&m->lock);
    s->status=(eg_net_status_t){.generation=generation,.kind=(uint8_t)kind,.mode=s->status.mode};
    s->dirty=false;s->pending=EG_NET_DOWN;
    taskEXIT_CRITICAL(&m->lock);
    refresh_route(m);
    if(changed)event(m,kind,EG_NET_DOWN,ESP_OK);
    return ESP_OK;
}

esp_err_t eg_net_detach(eg_network_t *m, unsigned kind, uint32_t generation)
{
    if (!kind_valid(kind) || !generation) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    eg_net_slot_t *s=find(m,kind);
    if (!s || s->status.generation!=generation || esp_netif_is_netif_up(s->netif))
        return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&m->lock);
    *s=(eg_net_slot_t){0};
    taskEXIT_CRITICAL(&m->lock);
    refresh_route(m);
    event(m,kind,EG_NET_DOWN,ESP_OK);
    return ESP_OK;
}

bool eg_net_signal(eg_network_t *m, unsigned kind, uint32_t generation, eg_net_state_t state)
{
    /* Initialization precedes callback registration, and manager outlives it. */
    if (!m || !m->initialized || !kind_valid(kind) || !generation ||
        (unsigned)state>EG_NET_IP) return false;
    bool accepted=false,wake=false;
    taskENTER_CRITICAL(&m->lock);
    eg_net_slot_t *s=find(m,kind);
    if (s && s->status.generation==generation) {
        accepted=true; wake=!s->dirty; s->pending=(uint8_t)state; s->dirty=true;
    }
    taskEXIT_CRITICAL(&m->lock);
    if (wake) xTaskNotifyGive(m->owner);
    return accepted;
}

static void sample(eg_network_t *m, eg_net_slot_t *s, uint8_t hint, eg_net_status_t *out)
{
    *out=(eg_net_status_t){.generation=s->status.generation,.kind=s->status.kind,.mode=s->status.mode};
    if (!live(m,s) || hint==EG_NET_DOWN || !esp_netif_is_netif_up(s->netif)) return;
    out->state=EG_NET_LINK;
    if (hint!=EG_NET_IP && out->mode!=EG_NET_STATIC) return;
    out->error=esp_netif_get_ip_info(s->netif,&out->ip);
    if (!out->error && !ip_valid(&out->ip)) out->error=ESP_ERR_INVALID_STATE;
    if (out->error) {out->ip=(esp_netif_ip_info_t){0};return;}
    for (unsigned i=0;i<2;++i) {
        esp_netif_dns_info_t dns={0};
        esp_err_t err=esp_netif_get_dns_info(s->netif,i==0?ESP_NETIF_DNS_MAIN:ESP_NETIF_DNS_BACKUP,&dns);
        /* DNS diagnostics are optional; no DNS does not mean no local IP. */
        if (!err && dns.ip.type==ESP_IPADDR_TYPE_V4) out->dns[i]=dns.ip.u_addr.ip4.addr;
    }
    out->state=EG_NET_IP;
}

esp_err_t eg_net_pump(eg_network_t *m, TickType_t wait_ticks)
{
    if (!mutable(m) || m->connections->busy) return ESP_ERR_INVALID_STATE;
    bool attached=false,dirty=false;
    taskENTER_CRITICAL(&m->lock);
    for (unsigned i=0;i<EG_NET_LIMIT;++i) {
        attached|=m->slots[i].netif!=NULL;dirty|=m->slots[i].dirty;
    }
    taskEXIT_CRITICAL(&m->lock);
    if (attached) (void)ulTaskNotifyTake(pdTRUE,(dirty || (m->events && m->events->count))?0:wait_ticks);
    m->busy=true;
    for (unsigned i=0;i<EG_NET_LIMIT;++i) {
        eg_net_slot_t *s=&m->slots[i];
        if (!s->netif) continue;
        taskENTER_CRITICAL(&m->lock);
        bool pending=s->dirty;
        uint8_t hint=s->pending;
        s->dirty=false;
        taskEXIT_CRITICAL(&m->lock);
        if (!pending && live(m,s)) continue;
        eg_net_status_t next;
        sample(m,s,hint,&next);
        bool changed=s->status.state!=next.state || s->status.error!=next.error ||
            s->status.ip.ip.addr!=next.ip.ip.addr || s->status.ip.netmask.addr!=next.ip.netmask.addr ||
            s->status.ip.gw.addr!=next.ip.gw.addr || s->status.dns[0]!=next.dns[0] ||
            s->status.dns[1]!=next.dns[1];
        /* Callback readers use only immutable kind/generation; do not write
         * the complete shared status struct outside the lock. */
        taskENTER_CRITICAL(&m->lock);
        bool superseded=s->dirty;
        if (!superseded) s->status=next;
        taskEXIT_CRITICAL(&m->lock);
        if (superseded) continue; /* newer hint handled on next bounded pump */
        if (live(m,s)) {
            eg_conn_state_t c=next.state==EG_NET_IP?EG_CONN_READY:
                next.state==EG_NET_LINK?EG_CONN_LINK_UP:EG_CONN_CONNECTING;
            (void)eg_conn_report(m->connections,next.kind,next.generation,c,ESP_OK);
        }
        if (changed) event(m,next.kind,next.state,next.error);
    }
    refresh_route(m);
    m->busy=false;
    if (m->events) (void)eg_events_dispatch(m->events,EG_EVENT_CAPACITY);
    return ESP_OK;
}

esp_err_t eg_net_status(const eg_network_t *m, unsigned kind, eg_net_status_t *out)
{
    if (!out || !kind_valid(kind)) return ESP_ERR_INVALID_ARG;
    *out=(eg_net_status_t){0};
    if (!owner(m)) return ESP_ERR_INVALID_STATE;
    const eg_net_slot_t *s=find_const(m,kind);
    if (!s) return ESP_ERR_NOT_FOUND;
    *out=s->status;
    if (!live(m,s)) {out->state=EG_NET_DOWN;out->ip=(esp_netif_ip_info_t){0};out->dns[0]=out->dns[1]=0;}
    return ESP_OK;
}

esp_err_t eg_net_route(const eg_network_t *m, uint8_t *preferred, uint8_t *native_default)
{
    if (!preferred || !native_default) return ESP_ERR_INVALID_ARG;
    *preferred=*native_default=EG_NET_NONE;
    if (!owner(m)) return ESP_ERR_INVALID_STATE;
    *preferred=m->preferred;*native_default=m->native_default;
    return ESP_OK;
}

esp_err_t eg_net_shutdown(eg_network_t *m)
{
    if (!owner(m) || m->busy || (m->events && m->events->dispatching)) return ESP_ERR_INVALID_STATE;
    for (unsigned i=0;i<EG_NET_LIMIT;++i)
        if (m->slots[i].netif) return ESP_ERR_INVALID_STATE;
    m->running=false;
    (void)eg_capabilities_set_ready(m->capabilities,EG_CAP_NETWORK,false);
    /* No esp_netif_deinit or default event loop deletion: shared boot lifetime. */
    return ESP_OK;
}

bool eg_net_sleep_quiescent(eg_network_t *m)
{
    if (!mutable(m) || m->stack_error || (m->attempted && !m->started) ||
        m->preferred!=EG_NET_NONE || m->native_default!=EG_NET_NONE) return false;
    /* No attached interface means callbacks cannot enqueue a new hint. */
    for (unsigned i=0;i<EG_NET_LIMIT;++i)
        if (m->slots[i].netif || m->slots[i].dirty) return false;
    return true;
}
