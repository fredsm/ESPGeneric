#include "eg_ethernet.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_eth_netif_glue.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#if EG_ETH_SPI
#include "driver/spi_master.h"
#include "esp_eth_mac_spi.h"
#define PROVIDER eg_eth_spi_provider
#define BOARD_KIND EG_BOARD_ETH_W5500
#else
#include "esp_eth_mac_esp.h"
#define PROVIDER eg_eth_native_provider
#define BOARD_KIND EG_BOARD_ETH_IP101
#endif

ESP_EVENT_DEFINE_BASE(EG_ETH_FENCE);
#define STOP_MS 2000
#define MAX_KEYS 11

typedef struct {
    eg_net_config_t ip;
    esp_err_t uncertain;
    eg_network_t *network;
    eg_resources_t *resources;
    const eg_board_ethernet_t *binding;
    esp_eth_mac_t *mac;
    esp_eth_phy_t *phy;
    esp_eth_handle_t driver;
    esp_eth_netif_glue_handle_t glue;
    esp_netif_t *netif;
    esp_event_handler_instance_t eth_event, ip_event, fence_event;
    TaskHandle_t owner;
    portMUX_TYPE lock;
    uint32_t generation;
    uint8_t resource_owner;
    bool initialized, claimed, attached, hardware_attempted, start_attempted, started, linked, fenced;
#if EG_ETH_SPI
    bool spi, isr_owned;
#endif
} eth_t;

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eth_t) <= 128, "Ethernet metadata must remain bounded");
#endif
static eth_t eth;

static size_t keys(const eth_t *e, eg_resource_key_t out[MAX_KEYS])
{
    const eg_board_ethernet_t *b=e->binding;
#if EG_ETH_SPI
    const uint8_t pins[]={b->pins.spi.sclk,b->pins.spi.mosi,b->pins.spi.miso,
                          b->pins.spi.cs,b->pins.spi.irq,b->pins.spi.reset};
    out[0]=(eg_resource_key_t){EG_RESOURCE_SPI,b->instance};
#else
    const uint8_t pins[]={b->pins.rmii.mdc,b->pins.rmii.mdio,b->pins.rmii.tx_en,
                          b->pins.rmii.txd0,b->pins.rmii.txd1,b->pins.rmii.crs_dv,
                          b->pins.rmii.rxd0,b->pins.rmii.rxd1,b->pins.rmii.clock,b->pins.rmii.reset};
    out[0]=(eg_resource_key_t){EG_RESOURCE_ETHERNET,0};
#endif
    size_t n=1;
    for(size_t i=0;i<sizeof(pins);++i)
        if(pins[i]!=EG_BOARD_NO_PIN)out[n++]=(eg_resource_key_t){EG_RESOURCE_GPIO,pins[i]};
    return n;
}

/* SDK event-loop context only. Native glue handlers were registered first.
 * No core events, SDK queries or manager mutations on this task. */
static void event(void *arg,esp_event_base_t base,int32_t id,void *data)
{
    eth_t *e=arg;
    if(base==EG_ETH_FENCE){
        taskENTER_CRITICAL(&e->lock);
        e->fenced=true;
        taskEXIT_CRITICAL(&e->lock);
        xTaskNotifyGive(e->owner);
        return;
    }
    eg_net_state_t state;
    if(base==ETH_EVENT && data && *(esp_eth_handle_t *)data==e->driver){
        switch(id){
        case ETHERNET_EVENT_START:
        case ETHERNET_EVENT_STOP:
        case ETHERNET_EVENT_DISCONNECTED:e->linked=false;state=EG_NET_DOWN;break;
        case ETHERNET_EVENT_CONNECTED:e->linked=true;state=EG_NET_LINK;break;
        default:return;
        }
    }else if(base==IP_EVENT && e->linked){
        if(id==IP_EVENT_ETH_GOT_IP && data && ((ip_event_got_ip_t *)data)->esp_netif==e->netif)
            state=EG_NET_IP;
        else if(id==IP_EVENT_ETH_LOST_IP)state=EG_NET_LINK;
        else return;
    }else return;
    (void)eg_net_signal(e->network,EG_CONN_ETHERNET,e->generation,state);
}

static TickType_t remaining(int64_t end)
{
    int64_t us=end-esp_timer_get_time();
    return us>0?pdMS_TO_TICKS((uint32_t)((us+999)/1000))+1:0;
}

static esp_err_t fence(eth_t *e)
{
    taskENTER_CRITICAL(&e->lock);
    e->fenced=false;
    taskEXIT_CRITICAL(&e->lock);
    int64_t end=esp_timer_get_time()+STOP_MS*1000;
    esp_err_t err=esp_event_post(EG_ETH_FENCE,0,NULL,0,remaining(end));
    while(!err){
        taskENTER_CRITICAL(&e->lock);
        bool done=e->fenced;
        taskEXIT_CRITICAL(&e->lock);
        if(done)return ESP_OK;
        TickType_t ticks=remaining(end);
        if(!ticks)return ESP_ERR_TIMEOUT;
        (void)ulTaskNotifyTake(pdTRUE,ticks);
    }
    return err;
}

static esp_err_t stop(void *arg)
{
    eth_t *e=arg;
    esp_err_t err;
#if !EG_ETH_SPI
    (void)eg_capabilities_set_ready(e->network->capabilities,EG_CAP_ETHERNET_MAC,false);
#endif
    if(e->attached&&(err=eg_net_quiesce(e->network,EG_CONN_ETHERNET,e->generation)))return err;
    if(e->uncertain)return e->uncertain;
    if(e->start_attempted){
        err=esp_eth_stop(e->driver);
        if(err && (e->started || err!=ESP_ERR_INVALID_STATE))return err;
        e->start_attempted=e->started=false;
    }
    if(e->fence_event && (err=fence(e)))return err;
    if(e->netif && esp_netif_is_netif_up(e->netif))return ESP_ERR_INVALID_STATE;
    if(e->eth_event){
        err=esp_event_handler_instance_unregister(ETH_EVENT,ESP_EVENT_ANY_ID,e->eth_event);
        if(err)return err;
        e->eth_event=NULL;
    }
    if(e->ip_event){
        err=esp_event_handler_instance_unregister(IP_EVENT,ESP_EVENT_ANY_ID,e->ip_event);
        if(err)return err;
        e->ip_event=NULL;
    }
    if(e->glue){
        err=esp_eth_del_netif_glue(e->glue);
        if(err)return err;
        e->glue=NULL;
    }
    /* Driver uninstall quiesces SDK receive path before destroying its netif. */
    if(e->driver){
        err=esp_eth_driver_uninstall(e->driver);
        if(err)return err;
        e->driver=NULL;
    }
    if(e->fence_event){
        if((err=fence(e)))return err;
        err=esp_event_handler_instance_unregister(EG_ETH_FENCE,0,e->fence_event);
        if(err)return err;
        e->fence_event=NULL;
    }
    if(e->attached){
        err=eg_net_detach(e->network,EG_CONN_ETHERNET,e->generation);
        if(err)return err;
        e->attached=false;
    }
    if(e->netif){esp_netif_destroy(e->netif);e->netif=NULL;}
    if(e->phy){if((err=e->phy->del(e->phy)))return err;e->phy=NULL;}
    if(e->mac){if((err=e->mac->del(e->mac)))return err;e->mac=NULL;}
#if EG_ETH_SPI
    if(e->spi){
        if((err=spi_bus_free(e->binding->instance)))return err;
        e->spi=false;
    }
    if(e->isr_owned){gpio_uninstall_isr_service();e->isr_owned=false;}
#endif
    if(e->claimed){
        eg_resource_key_t list[MAX_KEYS];
        size_t n=keys(e,list);
        /* All native objects are destroyed before returning pins to registry. */
        if(e->hardware_attempted)
            for(size_t i=1;i<n;++i)if((err=gpio_reset_pin(list[i].index)))return err;
        e->hardware_attempted=false;
        if(!eg_resources_release(e->resources,e->resource_owner,list,n))return ESP_ERR_INVALID_STATE;
        e->claimed=false;
    }
    e->linked=false;
    e->generation=0;
    return ESP_OK;
}

static esp_err_t prepare(eth_t *e)
{
    const eg_board_ethernet_t *b=e->binding;
    eth_mac_config_t mc=ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t pc=ETH_PHY_DEFAULT_CONFIG();
#if EG_ETH_SPI
    spi_bus_config_t bus={
        .mosi_io_num=b->pins.spi.mosi,.miso_io_num=b->pins.spi.miso,.sclk_io_num=b->pins.spi.sclk,
        .quadwp_io_num=-1,.quadhd_io_num=-1,.data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,
        .max_transfer_sz=1600
    };
    esp_err_t err=spi_bus_initialize(b->instance,&bus,SPI_DMA_CH_AUTO);
    if(err)return err;
    e->spi=true;
    err=gpio_install_isr_service(0);
    if(err && err!=ESP_ERR_INVALID_STATE)return err;
    e->isr_owned=err==ESP_OK;
    spi_device_interface_config_t dev={.mode=0,.clock_speed_hz=(int)b->rate,
        .spics_io_num=b->pins.spi.cs,.queue_size=4};
    eth_w5500_config_t wc=ETH_W5500_DEFAULT_CONFIG(b->instance,&dev);
    wc.int_gpio_num=b->pins.spi.irq;
    pc.phy_addr=0;
    pc.reset_gpio_num=b->pins.spi.reset==EG_BOARD_NO_PIN?-1:b->pins.spi.reset;
    e->mac=esp_eth_mac_new_w5500(&wc,&mc);
    if(!e->mac)return ESP_ERR_NO_MEM;
    e->phy=esp_eth_phy_new_w5500(&pc);
#else
    eth_esp32_emac_config_t ec=ETH_ESP32_EMAC_DEFAULT_CONFIG();
    ec.smi_gpio.mdc_num=b->pins.rmii.mdc;
    ec.smi_gpio.mdio_num=b->pins.rmii.mdio;
    ec.clock_config.rmii.clock_mode=EMAC_CLK_EXT_IN;
    ec.clock_config.rmii.clock_gpio=b->pins.rmii.clock;
    ec.emac_dataif_gpio.rmii=(eth_mac_rmii_gpio_config_t){
        .tx_en_num=b->pins.rmii.tx_en,.txd0_num=b->pins.rmii.txd0,.txd1_num=b->pins.rmii.txd1,
        .crs_dv_num=b->pins.rmii.crs_dv,.rxd0_num=b->pins.rmii.rxd0,.rxd1_num=b->pins.rmii.rxd1};
    pc.phy_addr=b->phy_address;
    pc.reset_gpio_num=b->pins.rmii.reset;
    e->mac=esp_eth_mac_new_esp32(&ec,&mc);
    if(!e->mac)return ESP_ERR_NO_MEM;
    e->phy=esp_eth_phy_new_ip101(&pc);
#endif
    if(!e->phy)return ESP_ERR_NO_MEM;
    esp_eth_config_t dc=ETH_DEFAULT_CONFIG(e->mac,e->phy);
    esp_err_t install=esp_eth_driver_install(&dc,&e->driver);
    /* Pinned SDK install rollback ignores native deinit errors. When install
     * fails, retain the objects and claims rather than assume quiescence. */
    if(install)e->uncertain=install;
    return install;
}

static esp_err_t start(void *arg,uint32_t generation)
{
    eth_t *e=arg;
    if(!e->binding || e->binding->kind!=BOARD_KIND || e->owner!=xTaskGetCurrentTaskHandle() || e->claimed)return ESP_ERR_INVALID_STATE;
    eg_resource_key_t list[MAX_KEYS];
    size_t n=keys(e,list);
    /* Never allow idempotent same-owner claims to mask shared resources. */
    for(size_t i=0;i<n;++i)
        if(eg_resources_owner(e->resources,list[i])!=EG_RESOURCE_NO_OWNER)return ESP_ERR_INVALID_STATE;
    if(!eg_resources_claim(e->resources,e->resource_owner,list,n))return ESP_ERR_INVALID_STATE;
    e->claimed=true;
    e->generation=generation;
    esp_err_t err=eg_net_start(e->network);
    if(err)return err;
    e->hardware_attempted=true;
    if((err=prepare(e)))return err;
#if EG_ETH_SPI
    uint8_t mac[6];
    if((err=esp_read_mac(mac,ESP_MAC_ETH)))return err;
    if((err=esp_eth_ioctl(e->driver,ETH_CMD_S_MAC_ADDR,mac)))return err;
#endif
    esp_netif_config_t nc=ESP_NETIF_DEFAULT_ETH();
    e->netif=esp_netif_new(&nc);
    if(!e->netif)return ESP_ERR_NO_MEM;
    if((err=eg_net_attach(e->network,EG_CONN_ETHERNET,generation,e->netif,&e->ip)))return err;
    e->attached=true;
    if((err=esp_event_handler_instance_register(EG_ETH_FENCE,0,event,e,&e->fence_event)))return err;
    e->glue=esp_eth_new_netif_glue(e->driver);
    if(!e->glue)return ESP_ERR_NO_MEM;
    if((err=esp_netif_attach(e->netif,e->glue)))return err;
    if((err=esp_event_handler_instance_register(ETH_EVENT,ESP_EVENT_ANY_ID,event,e,&e->eth_event)))return err;
    if((err=esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,event,e,&e->ip_event)))return err;
    e->start_attempted=true;
    if((err=esp_eth_start(e->driver)))return err;
    e->started=true;
#if !EG_ETH_SPI
    (void)eg_capabilities_set_ready(e->network->capabilities,EG_CAP_ETHERNET_MAC,true);
#endif
    return ESP_OK;
}

static const eg_conn_ops_t ops={.start=start,.stop=stop};
static const eg_conn_provider_t provider={
    .ops=&ops,.context=&eth,.kind=EG_CONN_ETHERNET,
    .coexist=EG_CONN_MASK & ~EG_CONN_BIT(EG_CONN_ETHERNET)
};
const eg_conn_provider_t *PROVIDER(eg_network_t *network,eg_resources_t *resources,uint8_t owner)
{
    const eg_board_ethernet_t *b=eg_board_ethernet();
    if((b && b->kind!=BOARD_KIND) || !network || !resources || owner>=EG_RESOURCE_OWNER_LIMIT || eth.initialized)
        return NULL;
    eth.binding=b;
    eth.network=network;
    eth.resources=resources;
    eth.resource_owner=owner;
    eth.owner=xTaskGetCurrentTaskHandle();
    eth.lock=(portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
    eth.ip.mode=EG_NET_DHCP;
    eth.initialized=true;
    return &provider;
}
