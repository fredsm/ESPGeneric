#pragma once
#include "driver/gpio.h"
#include "sdmmc_cmd.h"
#define GPIO_NUM_NC (-1)
#define SDMMC_SLOT_NO_CD GPIO_NUM_NC
#define SDMMC_SLOT_NO_WP GPIO_NUM_NC
#define SDMMC_HOST_FLAG_1BIT 1u
#define SDMMC_HOST_FLAG_4BIT 2u
#define SDMMC_HOST_FLAG_DEINIT_ARG 4u
#define SDMMC_HOST_FLAG_SPI 8u
typedef struct { unsigned opcode; } sdmmc_command_t;
esp_err_t sdmmc_host_do_transaction(int, sdmmc_command_t *);
#define SDMMC_HOST_DEFAULT() {.slot=1,.max_freq_khz=20000,.flags=7}
typedef struct {
    gpio_num_t clk,cmd,d0,d1,d2,d3,d4,d5,d6,d7,cd,wp;
    uint8_t width;
    uint32_t flags;
} sdmmc_slot_config_t;
typedef struct { bool host_initialized; int num_of_init_slots; } sdmmc_host_state_t;
esp_err_t sdmmc_host_get_state(sdmmc_host_state_t *);
esp_err_t sdmmc_host_init(void);
esp_err_t sdmmc_host_init_slot(int, const sdmmc_slot_config_t *);
esp_err_t sdmmc_host_deinit_slot(int);
esp_err_t sdmmc_host_get_real_freq(int, int *);
