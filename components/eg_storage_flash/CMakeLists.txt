idf_component_register(SRCS "eg_storage_flash.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage PRIV_REQUIRES fatfs wear_levelling esp_partition)
