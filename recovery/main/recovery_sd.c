#include "recovery_sd.h"
#include "recovery_sd_config.h"
#include "esp_vfs_fat.h"
#ifdef EG_REC_SD_SPI
#include "driver/spi_master.h"
#include "driver/sdspi_host.h"
#else
#include "driver/sdmmc_host.h"
#endif

/* One board-authorized dedicated SD memory interface, fixed 3.3 V.
 * Never format; no hotplug polling, PSRAM or application storage manager. */
static sdmmc_card_t *card;
esp_err_t eg_rec_sd_mount(void)
{
    if(card)return ESP_ERR_INVALID_STATE;
    const esp_vfs_fat_sdmmc_mount_config_t mount={.format_if_mount_failed=false,.max_files=2};
#ifdef EG_REC_SD_SPI
    const spi_bus_config_t bus={.mosi_io_num=EG_REC_SD_MOSI,.miso_io_num=EG_REC_SD_MISO,
        .sclk_io_num=EG_REC_SD_SCLK,.quadwp_io_num=-1,.quadhd_io_num=-1,
        .data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,.max_transfer_sz=1024};
    esp_err_t e=spi_bus_initialize(EG_REC_SD_SLOT,&bus,SPI_DMA_CH_AUTO);
    if(e)return e;
    sdmmc_host_t host=SDSPI_HOST_DEFAULT();
    host.slot=EG_REC_SD_SLOT;
    host.max_freq_khz=400;
    sdspi_device_config_t slot=SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id=EG_REC_SD_SLOT;
    slot.gpio_cs=EG_REC_SD_CS;
    e=esp_vfs_fat_sdspi_mount(EG_REC_SD_ROOT,&host,&slot,&mount,&card);
    if(e&&spi_bus_free(EG_REC_SD_SLOT))return ESP_ERR_INVALID_STATE;
    return e;
#else
    sdmmc_host_t host=SDMMC_HOST_DEFAULT();
    host.slot=EG_REC_SD_SLOT;
    host.max_freq_khz=400;
    host.flags=SDMMC_HOST_FLAG_1BIT|SDMMC_HOST_FLAG_DEINIT_ARG;
    if(EG_REC_SD_WIDTH==4)host.flags|=SDMMC_HOST_FLAG_4BIT;
    const sdmmc_slot_config_t slot={.clk=EG_REC_SD_CLK,.cmd=EG_REC_SD_CMD,.d0=EG_REC_SD_D0,
        .d1=EG_REC_SD_D1,.d2=EG_REC_SD_D2,.d3=EG_REC_SD_D3,.d4=-1,.d5=-1,.d6=-1,.d7=-1,
        .cd=SDMMC_SLOT_NO_CD,.wp=SDMMC_SLOT_NO_WP,.width=EG_REC_SD_WIDTH,.flags=0};
    return esp_vfs_fat_sdmmc_mount(EG_REC_SD_ROOT,&host,&slot,&mount,&card);
#endif
}
esp_err_t eg_rec_sd_unmount(void)
{
    if(!card)return ESP_ERR_INVALID_STATE;
    esp_err_t e=esp_vfs_fat_sdcard_unmount(EG_REC_SD_ROOT,card);
    if(e)return ESP_ERR_INVALID_STATE;
    card=NULL;
#ifdef EG_REC_SD_SPI
    if(spi_bus_free(EG_REC_SD_SLOT))return ESP_ERR_INVALID_STATE;
#endif
    return ESP_OK;
}
