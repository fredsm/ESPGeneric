idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
set(eg_resource_sources "eg_resources.c" "eg_resource_contract.c" "eg_resource_budget.c")
if(EG_HAS_BUDGETS)
    list(APPEND eg_resource_sources "${eg_build_dir}/generated/composition/eg_budget_generated.c")
endif()
if("eg_wifi_hosted" IN_LIST EG_SELECTED_COMPONENTS AND "eg_storage_sdmmc" IN_LIST EG_SELECTED_COMPONENTS)
    idf_component_register(SRCS ${eg_resource_sources} "eg_sdmmc_shared.c" INCLUDE_DIRS "include"
                           PRIV_REQUIRES esp_driver_sdmmc sdmmc freertos)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_SDMMC_SHARED=1)
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=sdmmc_host_init_slot" "-Wl,--wrap=sdmmc_host_deinit_slot"
        "-Wl,--wrap=sdmmc_host_deinit" "-Wl,--wrap=sdmmc_host_do_transaction"
        "-Wl,--wrap=sdmmc_card_init")
else()
    idf_component_register(SRCS ${eg_resource_sources} INCLUDE_DIRS "include")
endif()
if(EG_HAS_BUDGETS)
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,-u,eg_budget_config")
endif()
