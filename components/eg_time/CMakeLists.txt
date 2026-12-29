idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
set(sources "eg_time.c" "eg_time_native.c")
set(providers "")
set(source_symbols "")
if("eg_ds3231" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND providers eg_ds3231)
    list(APPEND source_symbols "-u eg_time_rtc_observe")
endif()
if("eg_gnss" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND providers eg_gnss)
    list(APPEND source_symbols "-u eg_time_gnss_observe")
endif()
if(providers)
    list(APPEND sources "eg_time_sources.c")
endif()
idf_component_register(SRCS ${sources} INCLUDE_DIRS "include" REQUIRES eg_management eg_system esp_common ${providers}
    PRIV_INCLUDE_DIRS "${eg_build_dir}/generated/composition")
if(source_symbols)
    target_link_libraries(${COMPONENT_LIB} INTERFACE ${source_symbols})
endif()
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_time_init"
    "-u eg_time_shutdown"
    "-u eg_time_accept"
    "-u eg_time_status"
    "-u eg_time_management_status"
    "-u eg_time_management_set"
)
