idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/board/selection.cmake")
if(EG_SDMMC_LDO4)
    set(eg_sd_power_deps esp_hw_support freertos)
endif()
idf_component_register(SRCS "eg_storage_sdmmc.c" INCLUDE_DIRS "include"
    REQUIRES eg_storage eg_resources
    PRIV_REQUIRES eg_storage_sd_media eg_board esp_driver_sdmmc esp_driver_gpio ${eg_sd_power_deps})
if(EG_SDMMC_LDO4)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_SDMMC_LDO4=1)
endif()
