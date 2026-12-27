idf_component_register(SRCS "eg_storage_sdmmc.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage eg_resources
    PRIV_REQUIRES eg_storage_sd_media eg_board esp_driver_sdmmc esp_driver_gpio)
