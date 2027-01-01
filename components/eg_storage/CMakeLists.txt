idf_component_register(SRCS "eg_storage.c" "eg_fs.c" "eg_persist.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common PRIV_REQUIRES heap esp_timer)
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_managers" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_INSPECTOR=1)
endif()
# Explicitly selected service exposes its API even without concrete providers.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_storage_init" "-u eg_storage_status" "-u eg_storage_volume_info" "-u eg_storage_mount"
    "-u eg_storage_format" "-u eg_storage_unmount" "-u eg_storage_shutdown"
    "-u eg_fs_open" "-u eg_fs_close" "-u eg_fs_close_owner" "-u eg_fs_read" "-u eg_fs_write"
    "-u eg_fs_seek" "-u eg_fs_dir_open" "-u eg_fs_dir_next" "-u eg_fs_stat"
    "-u eg_fs_mkdir" "-u eg_fs_remove" "-u eg_fs_rename"
    "-u eg_persist_load" "-u eg_persist_save")
