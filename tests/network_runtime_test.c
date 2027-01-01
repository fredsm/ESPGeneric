#include <assert.h>
#include "lwip/def.h"
#include "eg_network.h"

static unsigned stack_calls,loop_calls,notifies,waits;
static esp_err_t stack_error,loop_error;
static int task1,task2;
static TaskHandle_t task=&task1;
static esp_netif_t *native_default;
static eg_network_t *race_manager;
static uint32_t race_token;
static bool race;
TaskHandle_t xTaskGetCurrentTaskHandle(void){return task;}
void xTaskNotifyGive(TaskHandle_t t){assert(t==&task1);++notifies;}
uint32_t ulTaskNotifyTake(int clear,TickType_t ticks){assert(clear);(void)ticks;++waits;return 1;}
esp_err_t esp_netif_init(void){++stack_calls;return stack_error;}
esp_err_t esp_event_loop_create_default(void){++loop_calls;return loop_error;}
bool esp_netif_is_netif_up(esp_netif_t *n){return n->up;}
esp_netif_flags_t esp_netif_get_flags(esp_netif_t *n){return n->flags;}
esp_err_t esp_netif_dhcpc_get_status(esp_netif_t *n,esp_netif_dhcp_status_t *s){*s=n->dhcp;return ESP_OK;}
esp_err_t esp_netif_dhcpc_stop(esp_netif_t *n){n->dhcp=ESP_NETIF_DHCP_STOPPED;return ESP_OK;}
esp_err_t esp_netif_dhcps_get_status(esp_netif_t *n,esp_netif_dhcp_status_t *s){*s=n->dhcp;return ESP_OK;}
esp_err_t esp_netif_dhcps_stop(esp_netif_t *n){n->dhcp=ESP_NETIF_DHCP_STOPPED;return ESP_OK;}
esp_err_t esp_netif_set_ip_info(esp_netif_t *n,const esp_netif_ip_info_t *ip){n->ip=*ip;return n->config_error;}
esp_err_t esp_netif_get_ip_info(esp_netif_t *n,esp_netif_ip_info_t *ip)
{
    if (race) {race=false;task=&task2;assert(eg_net_signal(race_manager,EG_CONN_STA,race_token,EG_NET_DOWN));task=&task1;}
    *ip=n->ip;return n->ip_error;
}
esp_err_t esp_netif_set_dns_info(esp_netif_t *n,esp_netif_dns_type_t t,esp_netif_dns_info_t *d){n->dns[t]=d->ip.u_addr.ip4.addr;return ESP_OK;}
esp_err_t esp_netif_get_dns_info(esp_netif_t *n,esp_netif_dns_type_t t,esp_netif_dns_info_t *d){d->ip.u_addr.ip4.addr=n->dns[t];return ESP_OK;}
int esp_netif_set_route_prio(esp_netif_t *n,int p){return n->priority=p;}
esp_netif_t *esp_netif_get_default_netif(void){return native_default;}

typedef struct {
    eg_network_t *m;
    esp_netif_t n;
    eg_net_config_t config;
    unsigned kind;
    uint32_t token;
    bool attached,fail_stop;
} adapter_t;

static esp_err_t start(void *ctx,uint32_t generation)
{
    adapter_t *a=ctx;
    a->token=generation;
    esp_err_t err=eg_net_start(a->m);
    if (!err) err=eg_net_attach(a->m,a->kind,generation,&a->n,&a->config);
    a->attached=err==ESP_OK;
    return err;
}
static esp_err_t stop(void *ctx)
{
    adapter_t *a=ctx;
    if (!a->attached) return ESP_OK;
    esp_err_t revoked=eg_net_quiesce(a->m,a->kind,a->token);
    if(revoked)return revoked;
    if (a->fail_stop) return ESP_FAIL;
    a->n.up=false;
    esp_err_t err=eg_net_detach(a->m,a->kind,a->token);
    if (!err) a->attached=false;
    return err;
}
static const eg_conn_ops_t ops={.start=start,.stop=stop};
static esp_netif_ip_info_t ip(uint32_t address,uint32_t mask,uint32_t gateway)
{
    return (esp_netif_ip_info_t){{lwip_htonl(address)},{lwip_htonl(mask)},{lwip_htonl(gateway)}};
}
static eg_net_status_t status(eg_network_t *m,unsigned k)
{
    eg_net_status_t s;assert(eg_net_status(m,k,&s)==ESP_OK);return s;
}
static void route(eg_network_t *m,unsigned preferred,unsigned observed)
{
    uint8_t a,b;assert(!eg_net_route(m,&a,&b));assert(a==preferred&&b==observed);
}
static void signal(adapter_t *a,eg_net_state_t state)
{
    task=&task2;
    eg_net_status_t out;
    assert(eg_net_status(a->m,a->kind,&out)==ESP_ERR_INVALID_STATE);
    assert(eg_net_signal(a->m,a->kind,a->token,state));
    task=&task1;
}
static void setup(eg_network_t *m,eg_connectivity_t *c,eg_capabilities_t *caps,eg_event_bus_t *ev,
                  adapter_t a[4],eg_conn_provider_t p[4])
{
    *m=(eg_network_t){0};*c=(eg_connectivity_t){0};
    stack_calls=loop_calls=notifies=waits=0; stack_error=loop_error=ESP_OK;native_default=NULL;
    eg_events_init(ev);
    assert(eg_capabilities_init(caps,0,0,EG_CAP_CONNECTIVITY|EG_CAP_NETWORK));
    unsigned kinds[]={EG_CONN_STA,EG_CONN_ETHERNET,EG_CONN_AP,EG_CONN_USB};
    for (unsigned i=0;i<4;++i) {
        a[i]=(adapter_t){.m=m,.kind=kinds[i],.n={.flags=ESP_NETIF_DHCP_CLIENT}};
        p[i]=(eg_conn_provider_t){&ops,&a[i],(uint8_t)kinds[i],EG_CONN_MASK&~EG_CONN_BIT(kinds[i])};
    }
    a[2].n.flags=ESP_NETIF_DHCP_SERVER;
    a[2].config=(eg_net_config_t){.mode=EG_NET_STATIC,.ip=ip(0xC0A80401,0xFFFFFF00,0)};
    assert(!eg_conn_init(c,p,4,EG_CONN_MASK,caps,ev));
    assert(!eg_net_init(m,c,caps,ev));
    assert(!stack_calls&&!loop_calls&&!caps->ready);
    assert(eg_net_sleep_quiescent(m));
    task=&task2;assert(!eg_net_sleep_quiescent(m));task=&task1;
    assert(!eg_net_pump(m,100)&&!waits);
}

static void routing_and_bridge(void)
{
    eg_network_t m;eg_connectivity_t c;eg_capabilities_t caps;eg_event_bus_t ev;
    adapter_t a[4];eg_conn_provider_t p[4];setup(&m,&c,&caps,&ev,a,p);
    loop_error=ESP_ERR_INVALID_STATE;
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON));
#ifdef EG_LIMIT_INTERFACES_MAX
    extern bool test_pressure;
    test_pressure=true;
    assert(eg_conn_set_mode(&c,EG_CONN_ETHERNET,EG_CONN_ON)==ESP_ERR_NO_MEM);
    extern void test_recover(void);
    test_recover();
    assert(!eg_conn_set_mode(&c,EG_CONN_ETHERNET,EG_CONN_OFF));
#endif
    assert(!eg_conn_set_mode(&c,EG_CONN_ETHERNET,EG_CONN_ON));
    assert(!eg_conn_set_mode(&c,EG_CONN_AP,EG_CONN_ON));
    assert(!eg_net_sleep_quiescent(&m));
    assert(stack_calls==1&&loop_calls==1&&a[0].n.priority==200&&a[1].n.priority==300&&a[2].n.priority==0);
    assert(eg_conn_set_mode(&c,EG_CONN_USB,EG_CONN_ON)==ESP_ERR_NO_MEM);
    assert(a[2].n.dhcp==ESP_NETIF_DHCP_STOPPED);
    a[0].n.up=a[1].n.up=a[2].n.up=true;
    a[0].n.ip=ip(0xC0A80102,0xFFFFFF00,0xC0A80101);
    a[1].n.ip=ip(0x0A000002,0xFFFFFF00,0x0A000001);
    a[0].n.dns[0]=lwip_htonl(0x08080808); a[1].n.dns[0]=lwip_htonl(0x01010101);
    signal(&a[0],EG_NET_LINK);signal(&a[0],EG_NET_IP);signal(&a[1],EG_NET_LINK);signal(&a[2],EG_NET_LINK);
    assert(notifies==3&&!caps.ready);
    native_default=&a[0].n;
    assert(!eg_net_pump(&m,0));
    assert(status(&m,EG_CONN_STA).state==EG_NET_IP&&status(&m,EG_CONN_ETHERNET).state==EG_NET_LINK);
    assert(status(&m,EG_CONN_STA).dns[0]==a[0].n.dns[0]&&status(&m,EG_CONN_AP).state==EG_NET_IP);
    assert(caps.ready==(EG_CAP_NETWORK|EG_CAP_CONNECTIVITY));route(&m,EG_CONN_STA,EG_CONN_STA);
    signal(&a[1],EG_NET_IP);assert(!eg_net_pump(&m,0));
    route(&m,EG_CONN_ETHERNET,EG_CONN_STA);
    native_default=&a[1].n;assert(!eg_net_pump(&m,0));route(&m,EG_CONN_ETHERNET,EG_CONN_ETHERNET);
    signal(&a[1],EG_NET_LINK);assert(!eg_net_pump(&m,0));
    assert(!status(&m,EG_CONN_ETHERNET).ip.ip.addr);route(&m,EG_CONN_STA,EG_NET_NONE);
    /* Cached native IP after disconnect is never treated as a DHCP lease. */
    signal(&a[0],EG_NET_DOWN);signal(&a[0],EG_NET_LINK);assert(!eg_net_pump(&m,0));
    assert(status(&m,EG_CONN_STA).state==EG_NET_LINK&&!status(&m,EG_CONN_STA).ip.ip.addr);
    route(&m,EG_NET_NONE,EG_NET_NONE);
    race_manager=&m;race_token=a[0].token;race=true;signal(&a[0],EG_NET_IP);
    assert(!eg_net_pump(&m,0));assert(status(&m,EG_CONN_STA).state==EG_NET_LINK);
    assert(!eg_net_pump(&m,0));assert(status(&m,EG_CONN_STA).state==EG_NET_DOWN);
    uint32_t old=a[0].token;
    assert(eg_net_detach(&m,EG_CONN_STA,old)==ESP_ERR_INVALID_STATE);
    assert(eg_net_shutdown(&m)==ESP_ERR_INVALID_STATE);
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_OFF));
    assert(!eg_net_signal(&m,EG_CONN_STA,old,EG_NET_IP));
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON)&&a[0].token!=old);
    assert(!eg_net_signal(&m,EG_CONN_STA,old,EG_NET_IP));
    assert(!eg_conn_shutdown(&c));assert(eg_net_sleep_quiescent(&m));
    assert(!eg_net_shutdown(&m));assert(!eg_net_sleep_quiescent(&m));
    assert(!caps.ready);
}

static void configuration_and_failure(void)
{
    eg_network_t m;eg_connectivity_t c;eg_capabilities_t caps;eg_event_bus_t ev;
    adapter_t a[4];eg_conn_provider_t p[4];setup(&m,&c,&caps,&ev,a,p);
    a[0].config=(eg_net_config_t){.mode=EG_NET_STATIC,.ip=ip(0xC0A80102,0xFF00FF00,0xC0A80101)};
    assert(eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON)==ESP_ERR_INVALID_ARG);
    a[0].config.ip=ip(0xC0A80102,0xFFFFFF00,0xC0A80201);
    assert(eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON)==ESP_ERR_INVALID_ARG);
    a[0].config.ip=ip(0xC0A80102,0xFFFFFF00,0xC0A80101);
    a[0].config.dns[0]=lwip_htonl(0x01010101);
    a[0].n.config_error=ESP_FAIL;
    assert(eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON)==ESP_FAIL&&!a[0].attached);
    a[0].n.config_error=ESP_OK;
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON));
    assert(a[0].n.dhcp==ESP_NETIF_DHCP_STOPPED && a[0].n.dns[0]==a[0].config.dns[0]);
    a[0].n.up=true;signal(&a[0],EG_NET_LINK);assert(!eg_net_pump(&m,0));
    assert(status(&m,EG_CONN_STA).state==EG_NET_IP);
    a[0].n.ip_error=ESP_FAIL;signal(&a[0],EG_NET_IP);assert(!eg_net_pump(&m,0));
    assert(status(&m,EG_CONN_STA).state==EG_NET_LINK&&!caps.ready);
    a[0].fail_stop=true;assert(eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_OFF)==ESP_FAIL);
    assert(!eg_net_pump(&m,0));assert(!caps.ready&&status(&m,EG_CONN_STA).state==EG_NET_DOWN);
    assert(eg_net_shutdown(&m)==ESP_ERR_INVALID_STATE);

    /* Fresh simulated boot; a partial stack-init failure is latched. */
    setup(&m,&c,&caps,&ev,a,p);stack_error=ESP_FAIL;
    assert(eg_net_start(&m)==ESP_FAIL&&eg_net_start(&m)==ESP_FAIL&&stack_calls==1&&!loop_calls);
    assert(!eg_net_sleep_quiescent(&m));
    assert(!eg_net_shutdown(&m));
}
static void quarantine_route(void)
{
    eg_network_t m;eg_connectivity_t c;eg_capabilities_t caps;eg_event_bus_t ev;
    adapter_t a[4];eg_conn_provider_t p[4];setup(&m,&c,&caps,&ev,a,p);
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON));
    assert(!eg_conn_set_mode(&c,EG_CONN_ETHERNET,EG_CONN_ON));
    a[0].n.up=a[1].n.up=true;
    a[0].n.ip=ip(0xC0A80102,0xFFFFFF00,0xC0A80101);
    a[1].n.ip=ip(0x0A000002,0xFFFFFF00,0x0A000001);
    native_default=&a[1].n;signal(&a[0],EG_NET_IP);signal(&a[1],EG_NET_IP);
    assert(!eg_net_pump(&m,0));route(&m,EG_CONN_ETHERNET,EG_CONN_ETHERNET);
    assert(eg_net_quiesce(&m,EG_CONN_STA,a[0].token)==ESP_ERR_INVALID_STATE);
    a[1].fail_stop=true;assert(eg_conn_set_mode(&c,EG_CONN_ETHERNET,EG_CONN_OFF)==ESP_FAIL);
    /* Before any further pump, fallback is visible; failed native handle stays owned. */
    assert(status(&m,EG_CONN_ETHERNET).state==EG_NET_DOWN&&a[1].attached);
    assert(!eg_net_sleep_quiescent(&m));
    route(&m,EG_CONN_STA,EG_NET_NONE);assert(caps.ready&EG_CAP_NETWORK);
    signal(&a[1],EG_NET_IP);assert(!eg_net_pump(&m,0));
    route(&m,EG_CONN_STA,EG_NET_NONE);
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_OFF));
    route(&m,EG_NET_NONE,EG_NET_NONE);assert(!caps.ready);
    assert(eg_conn_shutdown(&c)==ESP_FAIL&&eg_net_shutdown(&m)==ESP_ERR_INVALID_STATE);
}
int main(void){routing_and_bridge();configuration_and_failure();quarantine_route();return 0;}
