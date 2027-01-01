idf_component_register(SRCS "eg_lock.c" INCLUDE_DIRS "include" PRIV_REQUIRES eg_resources mbedtls esp_hw_support nvs_flash)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_lock_init")

idf_build_get_property(eg_dir BUILD_DIR)
include("${eg_dir}/generated/composition/selection.cmake")
if(EG_HAS_BUDGETS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_PRIVATE_CONFIG=1)
endif()
