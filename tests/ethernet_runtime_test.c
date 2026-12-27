#include <assert.h>
#include "eg_ethernet.h"
#include "esp_eth.h"
#include "esp_eth_netif_glue.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_mac_spi.h"
#include "esp_mac.h"
#include "esp_timer.h"

static unsigned starts, stops, deletes, signals, stack, spi, isr;
static bool fail_stop, fail_install, bound=true;
static int token;
static esp_netif_t netif;
static esp_eth_handle_t handle=&token;
static eg_conn_provider_t const *provider;
static eg_net_state_t last;
static uint32_t generation;
static struct {esp_event_base_t base;esp_event_handler_t fn;void *arg;} handlers[3];
esp_event_base_t ETH_EVENT="ETH",IP_EVENT="IP";
static eg_board_ethernet_t binding={
#if EG_ETH_SPI
 .kind=EG_BOARD_ETH_W5500,.instance=1,.rate=10000000,.pins.spi={1,2,3,4,5,EG_BOARD_NO_PIN}
#else
 .kind=EG_BOARD_ETH_IP101,.phy_address=1,.pins.rmii={1,2,3,4,5,6,7,8,9,10}
#endif
};
const eg_board_ethernet_t *eg_board_ethernet(void){return bound?&binding:NULL;}
TaskHandle_t xTaskGetCurrentTaskHandle(void){return &token;}
void xTaskNotifyGive(TaskHandle_t t){assert(t==&token);}
uint32_t ulTaskNotifyTake(int clear,TickType_t ticks){(void)clear;(void)ticks;return 1;}
int64_t esp_timer_get_time(void){return 0;}
esp_err_t esp_event_handler_instance_register(esp_event_base_t b,int32_t id,esp_event_handler_t fn,void *arg,esp_event_handler_instance_t *h)
{(void)id;for(unsigned i=0;i<3;i++)if(!handlers[i].fn){handlers[i].base=b;handlers[i].fn=fn;handlers[i].arg=arg;*h=&handlers[i];return ESP_OK;}return ESP_FAIL;}
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t b,int32_t id,esp_event_handler_instance_t h)
{(void)id;for(unsigned i=0;i<3;i++)if(h==&handlers[i]&&handlers[i].base==b){handlers[i].fn=NULL;return ESP_OK;}return ESP_FAIL;}
static void emit(esp_event_base_t b,int32_t id,void *data)
{for(unsigned i=0;i<3;i++)if(handlers[i].fn&&handlers[i].base==b)handlers[i].fn(handlers[i].arg,b,id,data);}
esp_err_t esp_event_post(esp_event_base_t b,int32_t id,const void *data,size_t n,TickType_t ticks)
{(void)n;(void)ticks;emit(b,id,(void *)data);return ESP_OK;}
esp_err_t eg_net_start(eg_network_t *m){(void)m;++stack;return ESP_OK;}
esp_err_t eg_net_attach(eg_network_t *m,unsigned k,uint32_t g,esp_netif_t *n,const eg_net_config_t *c)
{(void)m;assert(k==EG_CONN_ETHERNET&&g&&n==&netif&&c->mode==EG_NET_DHCP);generation=g;return ESP_OK;}
esp_err_t eg_net_quiesce(eg_network_t *m,unsigned k,uint32_t g)
{(void)m;assert(k==EG_CONN_ETHERNET&&g==generation);return ESP_OK;}
esp_err_t eg_net_detach(eg_network_t *m,unsigned k,uint32_t g)
{(void)m;assert(k==EG_CONN_ETHERNET&&g==generation&&!netif.up);return ESP_OK;}
bool eg_net_signal(eg_network_t *m,unsigned k,uint32_t g,eg_net_state_t s)
{(void)m;assert(k==EG_CONN_ETHERNET&&g==generation);++signals;last=s;return true;}
bool esp_netif_is_netif_up(esp_netif_t *n){return n->up;}
esp_netif_t *esp_netif_new(const esp_netif_config_t *c){(void)c;return &netif;}
void esp_netif_destroy(esp_netif_t *n){assert(n==&netif&&!n->up);}
esp_err_t esp_netif_attach(esp_netif_t *n,void *g){assert(n==&netif&&g==handle);return ESP_OK;}
esp_eth_netif_glue_handle_t esp_eth_new_netif_glue(esp_eth_handle_t h){assert(h==handle);return h;}
esp_err_t esp_eth_del_netif_glue(esp_eth_netif_glue_handle_t h){assert(h==handle);return ESP_OK;}
esp_err_t esp_eth_driver_install(const esp_eth_config_t *c,esp_eth_handle_t *h)
{assert(c->mac&&c->phy);if(fail_install)return ESP_FAIL;*h=handle;return ESP_OK;}
esp_err_t esp_eth_driver_uninstall(esp_eth_handle_t h){assert(h==handle);return ESP_OK;}
esp_err_t esp_eth_start(esp_eth_handle_t h){assert(h==handle);++starts;emit(ETH_EVENT,ETHERNET_EVENT_START,&handle);return ESP_OK;}
esp_err_t esp_eth_stop(esp_eth_handle_t h){assert(h==handle);++stops;if(fail_stop)return ESP_FAIL;netif.up=false;emit(ETH_EVENT,ETHERNET_EVENT_STOP,&handle);return ESP_OK;}
esp_err_t esp_eth_ioctl(esp_eth_handle_t h,int c,void *v){assert(h==handle&&c==ETH_CMD_S_MAC_ADDR&&v);return ESP_OK;}
static esp_err_t mac_del(esp_eth_mac_t *m){assert(m);++deletes;return ESP_OK;}
static esp_err_t phy_del(esp_eth_phy_t *p){assert(p);++deletes;return ESP_OK;}
static esp_eth_mac_t mac={mac_del};
static esp_eth_phy_t phy={phy_del};
esp_eth_mac_t *esp_eth_mac_new_esp32(const eth_esp32_emac_config_t *c,const eth_mac_config_t *m){assert(c->clock_config.rmii.clock_gpio==9&&m);return &mac;}
esp_eth_mac_t *esp_eth_mac_new_w5500(const eth_w5500_config_t *c,const eth_mac_config_t *m){assert(c->int_gpio_num==5&&m);return &mac;}
esp_eth_phy_t *esp_eth_phy_new_ip101(const eth_phy_config_t *c){assert(c->phy_addr==1);return &phy;}
esp_eth_phy_t *esp_eth_phy_new_w5500(const eth_phy_config_t *c){assert(c->reset_gpio_num==-1);return &phy;}
esp_err_t gpio_reset_pin(int p){assert(p>0&&p<=10);return ESP_OK;}
esp_err_t gpio_install_isr_service(int n){(void)n;++isr;return ESP_OK;}
void gpio_uninstall_isr_service(void){--isr;}
esp_err_t spi_bus_initialize(spi_host_device_t h,const spi_bus_config_t *c,int dma){assert(h==1&&c->sclk_io_num==1&&dma);++spi;return ESP_OK;}
esp_err_t spi_bus_free(spi_host_device_t h){assert(h==1);--spi;return ESP_OK;}
esp_err_t esp_read_mac(uint8_t *m,int t){assert(t==ESP_MAC_ETH);for(unsigned i=0;i<6;i++)m[i]=(uint8_t)i;return ESP_OK;}
int main(int argc,char **argv)
{
    eg_network_t network={0};
    eg_connectivity_t conn={0};
    eg_resources_t resources;
    eg_capabilities_t caps;
    eg_resource_policy_t rp={.gpio=0x7fe,.controllers={[EG_RESOURCE_SPI-1]=2,[EG_RESOURCE_ETHERNET-1]=1}};
    eg_resources_init(&resources,&rp);
    assert(eg_capabilities_init(&caps,EG_CAP_ETHERNET_MAC,EG_CAP_ETHERNET_MAC,
                     EG_CAP_CONNECTIVITY|EG_CAP_NETWORK|EG_CAP_ETHERNET_MAC));
    network.capabilities=&caps;
    bound=argc==1 || argv[1][0]!='u';
#if EG_ETH_SPI
    provider=eg_eth_spi_provider(&network,&resources,2);
#else
    provider=eg_eth_native_provider(&network,&resources,2);
#endif
    assert(provider&&stack==0&&resources.count==0);
    assert(eg_conn_init(&conn,provider,1,bound?EG_CONN_BIT(EG_CONN_ETHERNET):0,&caps,NULL)==ESP_OK);
    if(!bound){assert(eg_conn_set_mode(&conn,EG_CONN_ETHERNET,EG_CONN_AUTO)==ESP_ERR_NOT_SUPPORTED);return 0;}
    assert(eg_conn_set_mode(&conn,EG_CONN_ETHERNET,EG_CONN_AUTO)==ESP_OK);
    const eg_resource_key_t conflict={EG_RESOURCE_GPIO,1};
    assert(eg_resources_claim(&resources,7,&conflict,1));
    assert(eg_conn_request(&conn,EG_CONN_ETHERNET,1)!=ESP_OK&&stack==0);
    assert(eg_resources_release(&resources,7,&conflict,1));
    fail_install=argc>1&&argv[1][0]=='i';
    esp_err_t err=eg_conn_request(&conn,EG_CONN_ETHERNET,1);
    if(fail_install){assert(err&&conn.slots[EG_CONN_ETHERNET].state==EG_CONN_QUARANTINED&&resources.count);return 0;}
    assert(!err&&starts==1&&resources.count>0);
    emit(ETH_EVENT,ETHERNET_EVENT_CONNECTED,&handle);assert(last==EG_NET_LINK);
    ip_event_got_ip_t ip={&netif};emit(IP_EVENT,IP_EVENT_ETH_GOT_IP,&ip);assert(last==EG_NET_IP);
    emit(ETH_EVENT,ETHERNET_EVENT_DISCONNECTED,&handle);assert(last==EG_NET_DOWN);
    unsigned count=signals;emit(IP_EVENT,IP_EVENT_ETH_GOT_IP,&ip);assert(signals==count);
    assert(eg_conn_request(&conn,EG_CONN_ETHERNET,3)==ESP_OK&&starts==1);
    assert(eg_conn_release(&conn,EG_CONN_ETHERNET,1)==ESP_OK&&stops==0);
    fail_stop=argc>1&&argv[1][0]=='s';
    err=eg_conn_release(&conn,EG_CONN_ETHERNET,3);
    if(fail_stop){assert(err&&conn.slots[EG_CONN_ETHERNET].state==EG_CONN_QUARANTINED&&resources.count);return 0;}
    assert(!err&&stops==1&&deletes==2&&!resources.count&&!spi&&!isr);
    assert(eg_conn_request(&conn,EG_CONN_ETHERNET,1)==ESP_OK&&starts==2);
    assert(eg_conn_release(&conn,EG_CONN_ETHERNET,1)==ESP_OK&&stops==2&&!resources.count);
    return 0;
}
