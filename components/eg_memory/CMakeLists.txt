idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/board/selection.cmake")
set(eg_memory_deps heap spi_flash)
if(EG_ENABLE_PSRAM)
    list(APPEND eg_memory_deps esp_psram)
endif()
idf_component_register(SRCS "eg_memory.c" "eg_capacity.c" "eg_capacity_idf.c" "eg_memory_arena.c" "eg_memory_service.c"
    INCLUDE_DIRS "include" REQUIRES eg_resources
    PRIV_INCLUDE_DIRS "${eg_build_dir}/generated/board" "${eg_build_dir}/generated/composition"
    PRIV_REQUIRES eg_events ${eg_memory_deps})
