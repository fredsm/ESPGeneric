idf_component_register(SRCS "eg_storage_sdspi.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage eg_resources
    PRIV_REQUIRES eg_storage_fat eg_board esp_driver_spi esp_driver_sdspi esp_driver_gpio sdmmc)
