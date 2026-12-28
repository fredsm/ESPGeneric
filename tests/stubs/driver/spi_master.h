#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
typedef unsigned TickType_t;
#define pdMS_TO_TICKS(ms) ((TickType_t)((ms) / 10))
typedef enum { SPI1_HOST=0, SPI2_HOST=1, SPI3_HOST=2 } spi_host_device_t;
typedef enum { SPI_DMA_DISABLED, SPI_DMA_CH_AUTO } spi_dma_chan_t;
typedef struct {
    int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num;
    int data4_io_num, data5_io_num, data6_io_num, data7_io_num;
    int max_transfer_sz;
    uint32_t flags;
    int intr_flags;
} spi_bus_config_t;
typedef struct {
    uint8_t mode, command_bits, address_bits;
    int clock_speed_hz, spics_io_num, queue_size;
    uint32_t flags;
} spi_device_interface_config_t;
#define SPI_DEVICE_POSITIVE_CS (1u << 3)
#define SPI_DEVICE_HALFDUPLEX (1u << 4)
#define SPI_TRANS_MODE_QIO (1u << 5)
#define SPICOMMON_BUSFLAG_QUAD (1u << 6)
typedef struct {
    size_t length, rxlength;
    uint32_t flags;
    uint16_t cmd;
    uint64_t addr;
    const void *tx_buffer;
    void *rx_buffer;
} spi_transaction_t;
typedef struct spi_stub_device *spi_device_handle_t;
esp_err_t spi_bus_initialize(spi_host_device_t, const spi_bus_config_t *, spi_dma_chan_t);
esp_err_t spi_bus_free(spi_host_device_t);
esp_err_t spi_bus_add_device(spi_host_device_t, const spi_device_interface_config_t *, spi_device_handle_t *);
esp_err_t spi_bus_remove_device(spi_device_handle_t);
esp_err_t spi_device_get_actual_freq(spi_device_handle_t, int *);
esp_err_t spi_device_queue_trans(spi_device_handle_t, spi_transaction_t *, TickType_t);
esp_err_t spi_device_get_trans_result(spi_device_handle_t, spi_transaction_t **, TickType_t);
