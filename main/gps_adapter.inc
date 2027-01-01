#include "eg_gps.h"
#ifdef EG_BUILD_HAS_GNSS_NMEA
static eg_peripheral_session_t gps_port;
static eg_gnss_t gps_rx;
static esp_err_t gps_power(bool on)
{
    if(!on)return eg_peripheral_close(&gps_port);
    if(gps_port.self)return ESP_ERR_INVALID_STATE;
    gps_rx.resources=&resources;
    return eg_peripheral_open(&peripherals,&gps_port,eg_gps.device,M_UI,&gps_rx);
}
static void gps_read(uint64_t now)
{
    uint8_t block[EG_UART_MAX_TRANSFER];
    size_t n=0;
    esp_err_t err=eg_uart_read(&gps_rx.uart,block,sizeof(block),&n,0);
    if((err && err!=ESP_ERR_TIMEOUT) || n==sizeof(block)){
        gps_rx.draining=true;eg_gps_loss();eg_gps.gaps++;return;
    }
    if(gps_rx.draining){gps_rx.draining=false;return;}
    eg_gps_feed(block,n,now);
    gps_rx.last_poll=now;gps_rx.polled=true;
    gps_rx.fix=eg_gps.stream.fix;gps_rx.gga=eg_gps.stream.gga;
}
#endif
static esp_err_t gps_store(bool write,void *data,size_t n)
{
    if(write && !eg_config_writable(&config))return ESP_ERR_INVALID_STATE;
    return eg_manager_store(6,write,data,n);
}
#ifdef EG_BUILD_HAS_SYSTEM_TIME
static uint64_t gps_clock_us(uint64_t now)
{
    eg_time_status_t status;
    return !eg_time_status(&system_time,now,&status) && status.valid?status.epoch_us:0;
}
static void gps_observe(uint64_t epoch,uint64_t sampled,uint64_t now)
{
    eg_time_status_t status;
    if(eg_time_status(&system_time,now,&status))return;
    /* Preserve explicit manual time and fresh network synchronization. */
    if(status.valid && (status.source==EG_TIME_MANUAL ||
        (status.source==EG_TIME_SNTP && status.age_us<3600000000ULL)))return;
    const eg_time_sample_t sample={.epoch_us=epoch,.sampled_us=sampled,.source=EG_TIME_GNSS};
    (void)eg_time_accept(&system_time,&sample,now);
}
#endif
static void gps_configure(void)
{
    eg_gps.store=gps_store;
#ifdef EG_BUILD_HAS_SYSTEM_TIME
    eg_gps.clock_us=gps_clock_us;
    eg_gps.observe=gps_observe;
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
    size_t count=0;
    const eg_board_device_t *d=eg_board_devices(&count);
    for(size_t i=0;i<count;i++)if(d[i].peripheral && !strcmp(d[i].driver,"gnss-nmea")){
        eg_gps.device=d[i].id;eg_gps.power=gps_power;eg_gps.read=gps_read;break;
    }
#endif
}
