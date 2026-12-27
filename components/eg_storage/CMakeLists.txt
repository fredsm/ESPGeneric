idf_component_register(SRCS "eg_storage.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities esp_common)
# Explicitly selected service exposes its API even without concrete providers.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_storage_init" "-u eg_storage_status" "-u eg_storage_mount"
    "-u eg_storage_unmount" "-u eg_storage_shutdown")
