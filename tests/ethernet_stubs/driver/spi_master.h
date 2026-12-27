#pragma once
#include "freertos/FreeRTOS.h"
typedef int spi_host_device_t;
#define SPI_DMA_CH_AUTO 1
typedef struct {int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,data4_io_num,data5_io_num,data6_io_num,data7_io_num,max_transfer_sz;} spi_bus_config_t;
typedef struct {int mode,clock_speed_hz,spics_io_num,queue_size;} spi_device_interface_config_t;
esp_err_t spi_bus_initialize(spi_host_device_t,const spi_bus_config_t *,int);
esp_err_t spi_bus_free(spi_host_device_t);
