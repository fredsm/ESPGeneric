idf_component_register(SRCS "eg_console.c" "eg_console_transport.c" INCLUDE_DIRS "include" PRIV_REQUIRES esp_driver_uart esp_driver_usb_serial_jtag freertos esp_system)

# The diagnostics command exists only if storage is also selected.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_storage" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_CONSOLE_STORAGE=1)
endif()
if("eg_connectivity" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_CONSOLE_CONNECTIVITY=1)
endif()
if("eg_power" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_CONSOLE_POWER_ENABLED=1)
endif()
