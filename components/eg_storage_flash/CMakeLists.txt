idf_component_register(SRCS "eg_storage_flash.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage PRIV_REQUIRES eg_storage_fat wear_levelling esp_partition)
