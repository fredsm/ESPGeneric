idf_component_register(SRCS "eg_storage_fat.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage fatfs PRIV_REQUIRES heap esp_timer)
