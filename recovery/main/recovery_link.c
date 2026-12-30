#include "recovery_link.h"
#include "recovery_net_config.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <time.h>
#include <string.h>
#ifdef EG_REC_NET_WIFI
#include "esp_wifi.h"
#include "esp_wifi_default.h"
static bool initialized,started;
#else
#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_netif_glue.h"
static esp_eth_mac_t *mac;
static esp_eth_phy_t *phy;
static esp_eth_handle_t driver;
static esp_eth_netif_glue_handle_t glue;
static bool started;
#endif
static esp_netif_t *iface;
static bool attempted;

static esp_err_t clock_ready(void)
{
    /* TLS validity checks remain enabled. A cold boot can need time sync;
     * SNTP is not a firmware trust anchor (the signed digest is mandatory). */
    if(time(NULL)>=1700000000)return ESP_OK;
    esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_err_t e=esp_netif_sntp_init(&cfg);if(e)return e;
    e=esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000));
    esp_netif_sntp_deinit();return e?e:time(NULL)>=1700000000?ESP_OK:ESP_ERR_INVALID_STATE;
}
esp_err_t eg_rec_link_start(const eg_rec_wifi_t *wifi,esp_netif_t **out)
{
    if(!out||attempted)return ESP_ERR_INVALID_STATE;
    *out=NULL;attempted=true;
#ifdef EG_REC_NET_WIFI
    if(!eg_rec_wifi_valid(wifi))return ESP_ERR_INVALID_ARG;
#else
    (void)wifi;
#endif
    esp_err_t e=esp_netif_init();if(e)return e;
    if((e=esp_event_loop_create_default()))return e;
#ifdef EG_REC_NET_WIFI
    iface=esp_netif_create_default_wifi_sta();if(!iface)return ESP_ERR_NO_MEM;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
    if((e=esp_wifi_init(&init)))return e;
    initialized=true;
    if((e=esp_wifi_set_storage(WIFI_STORAGE_RAM))||(e=esp_wifi_set_mode(WIFI_MODE_STA)))return e;
    wifi_config_t cfg={0};memcpy(cfg.sta.ssid,wifi->ssid,wifi->ssid_len);memcpy(cfg.sta.password,wifi->password,wifi->pass_len);
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    e=esp_wifi_set_config(WIFI_IF_STA,&cfg);eg_rec_wipe(&cfg,sizeof(cfg));if(e)return e;
    if((e=esp_wifi_start()))return e;
    started=true;
    if((e=esp_wifi_connect()))return e;
#else
    eth_mac_config_t mc=ETH_MAC_DEFAULT_CONFIG();eth_phy_config_t pc=ETH_PHY_DEFAULT_CONFIG();
    eth_esp32_emac_config_t ec=ETH_ESP32_EMAC_DEFAULT_CONFIG();
    ec.smi_gpio.mdc_num=EG_REC_NET_MDC;ec.smi_gpio.mdio_num=EG_REC_NET_MDIO;
    ec.clock_config.rmii.clock_mode=EMAC_CLK_EXT_IN;ec.clock_config.rmii.clock_gpio=EG_REC_NET_CLOCK;
    ec.emac_dataif_gpio.rmii=(eth_mac_rmii_gpio_config_t){.tx_en_num=EG_REC_NET_TX_EN,.txd0_num=EG_REC_NET_TXD0,
        .txd1_num=EG_REC_NET_TXD1,.crs_dv_num=EG_REC_NET_CRS_DV,.rxd0_num=EG_REC_NET_RXD0,.rxd1_num=EG_REC_NET_RXD1};
    pc.phy_addr=EG_REC_NET_PHY;pc.reset_gpio_num=EG_REC_NET_RESET;
    mac=esp_eth_mac_new_esp32(&ec,&mc);if(!mac)return ESP_ERR_NO_MEM;
    phy=esp_eth_phy_new_ip101(&pc);if(!phy)return ESP_ERR_NO_MEM;
    esp_eth_config_t dc=ETH_DEFAULT_CONFIG(mac,phy);
    if((e=esp_eth_driver_install(&dc,&driver)))return e;
    esp_netif_config_t nc=ESP_NETIF_DEFAULT_ETH();iface=esp_netif_new(&nc);if(!iface)return ESP_ERR_NO_MEM;
    glue=esp_eth_new_netif_glue(driver);if(!glue)return ESP_ERR_NO_MEM;
    if((e=esp_netif_attach(iface,glue)))return e;
    if((e=esp_eth_start(driver)))return e;
    started=true;
#endif
    const int64_t start=esp_timer_get_time();
    do {
        esp_netif_ip_info_t ip;
        if(esp_netif_is_netif_up(iface)&&!esp_netif_get_ip_info(iface,&ip)&&ip.ip.addr){
            if(esp_netif_get_default_netif()!=iface)return ESP_ERR_INVALID_STATE;
            e=clock_ready();if(!e)*out=iface;return e;
        }
        vTaskDelay(pdMS_TO_TICKS(100)?pdMS_TO_TICKS(100):1);
    }while(esp_timer_get_time()-start<INT64_C(20000000));
    return ESP_ERR_TIMEOUT;
}
esp_err_t eg_rec_link_stop(void)
{
    esp_err_t e=ESP_OK;
#ifdef EG_REC_NET_WIFI
    if(started){e=esp_wifi_stop();if(e)return e;started=false;}
    if(initialized){e=esp_wifi_deinit();if(e)return e;initialized=false;}
    if(iface){esp_netif_destroy_default_wifi(iface);iface=NULL;}
#else
    if(started){e=esp_eth_stop(driver);if(e)return e;started=false;}
    if(glue){e=esp_eth_del_netif_glue(glue);if(e)return e;glue=NULL;}
    if(iface){esp_netif_destroy(iface);iface=NULL;}
    if(driver){e=esp_eth_driver_uninstall(driver);if(e)return e;driver=NULL;}
    if(phy){e=phy->del(phy);if(e)return e;phy=NULL;}
    if(mac){e=mac->del(mac);if(e)return e;mac=NULL;}
#endif
    /* SDK netif/event core lives until reset; no second startup attempt. */
    return e;
}
