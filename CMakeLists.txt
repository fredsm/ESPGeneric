cmake_minimum_required(VERSION 3.16)

# Guard direct native idf.py builds as well as the Python frontend.
include("$ENV{IDF_PATH}/tools/cmake/version.cmake")
if(NOT "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}.${IDF_VERSION_PATCH}" STREQUAL "5.5.2")
    message(FATAL_ERROR "ESPGeneric requires ESP-IDF v5.5.2")
endif()

# Resolve the physical profile before ESP-IDF resolves component dependencies.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ESPGENERIC_RESOURCE_PROFILE "" CACHE FILEPATH "Selected firmware configuration snapshot")
if(ESPGENERIC_RESOURCE_PROFILE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ESPGENERIC_RESOURCE_PROFILE}")
endif()
set(ESPGENERIC_BOARD "" CACHE STRING "Board profile ID")
set(ESPGENERIC_MEMORY "" CACHE STRING "Board memory variant")
set(ESPGENERIC_MODE "board-specific" CACHE STRING "Firmware build mode")
set(ESPGENERIC_PRESET "minimal" CACHE STRING "Build preset")
set(ESPGENERIC_FEATURES "" CACHE STRING "Comma-separated optional features")
set(ESPGENERIC_DRIVERS "" CACHE STRING "Comma-separated additional drivers")
set(ESPGENERIC_EXCLUDE "" CACHE STRING "Comma-separated excluded modules")
set(EG_REQUESTED_TARGET "${IDF_TARGET}")
if(NOT EG_REQUESTED_TARGET AND DEFINED ENV{IDF_TARGET})
    set(EG_REQUESTED_TARGET "$ENV{IDF_TARGET}")
endif()
set(EG_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/board")
set(EG_COMPOSITION_DIR "${CMAKE_BINARY_DIR}/generated/composition")
# Keep firmware/configuration identity isolated per native build directory.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig" CACHE FILEPATH "Generated SDK configuration")
get_filename_component(EG_CONFIG_PATH "${SDKCONFIG}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
if(NOT EG_CONFIG_PATH STREQUAL "${CMAKE_BINARY_DIR}/sdkconfig")
    message(FATAL_ERROR "Use the per-build SDKCONFIG at <build directory>/sdkconfig")
endif()
file(GLOB_RECURSE EG_BOARD_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boards/*/board.json" "${CMAKE_CURRENT_SOURCE_DIR}/boards/shared/*.json")
file(GLOB_RECURSE EG_MODULE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/features/*/manifest.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/*/manifest.json")
file(GLOB EG_PRESET_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/profiles/presets/*.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/board_profiles.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/board_bindings.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_selection.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/resource_config.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/flash_layout.py"
    ${EG_BOARD_FILES} ${EG_MODULE_FILES} ${EG_PRESET_FILES})
execute_process(COMMAND "${Python3_EXECUTABLE}"
    -m tools.build_selection
    "--board=${ESPGENERIC_BOARD}" "--variant=${ESPGENERIC_MEMORY}"
    "--target=${EG_REQUESTED_TARGET}" "--out=${CMAKE_BINARY_DIR}/generated"
    "--mode=${ESPGENERIC_MODE}" "--preset=${ESPGENERIC_PRESET}"
    "--features=${ESPGENERIC_FEATURES}" "--drivers=${ESPGENERIC_DRIVERS}"
    "--exclude=${ESPGENERIC_EXCLUDE}" "--resource-profile=${ESPGENERIC_RESOURCE_PROFILE}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE EG_RESOLVER_RESULT)
if(NOT EG_RESOLVER_RESULT EQUAL 0)
    message(FATAL_ERROR "ESPGeneric build selection failed")
endif()
include("${EG_GENERATED_DIR}/selection.cmake")
include("${EG_COMPOSITION_DIR}/selection.cmake")
set(IDF_TARGET "${EG_RESOLVED_TARGET}" CACHE STRING "Processor selected by board" FORCE)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.defaults;${EG_GENERATED_DIR}/sdkconfig.board")
if(EG_OPTIONAL_PSRAM)
    list(APPEND SDKCONFIG_DEFAULTS "${EG_COMPOSITION_DIR}/sdkconfig.optional-psram")
endif()
# The lightweight SPI transport does not require cache-disabled interrupts.
if("eg_spi" IN_LIST EG_SELECTED_COMPONENTS OR "eg_storage_sdspi" IN_LIST EG_SELECTED_COMPONENTS OR "eg_ethernet_spi" IN_LIST EG_SELECTED_COMPONENTS OR "eg_lcd_spi" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.spi.defaults")
endif()
# Current UART transport uses flash-resident ISR/ring-buffer functions.
if("eg_uart" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.uart.defaults")
endif()
# Both native FAT providers share the same bounded configuration.
if("eg_storage_flash" IN_LIST EG_SELECTED_COMPONENTS OR "eg_storage_sdspi" IN_LIST EG_SELECTED_COMPONENTS OR "eg_storage_sdmmc" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.storage-fat.defaults")
endif()
# Only the internal flash provider selects the additional data partition.
if("eg_storage_flash" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.storage-flash.defaults")
endif()
# OTA layouts preserve the existing configuration and optional FAT offsets.
if("eg_ota" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ota.defaults")
    if("eg_storage_flash" IN_LIST EG_SELECTED_COMPONENTS)
        list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ota-storage-flash.defaults")
    endif()
endif()
# Independent factory recovery layout. Main image is release-only; never flash it
# over the factory recovery slot selected by the native SDK flash target.
if("eg_firmware_recovery_https" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ota-single-net.defaults")
elseif("eg_ota_single" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ota-single.defaults")
endif()
# OTA-only HTTPS client uses on-demand native TLS buffers.
if("eg_ota_https" IN_LIST EG_SELECTED_COMPONENTS OR "eg_firmware_update" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ota-https.defaults")
endif()
# The local firmware command runs synchronous HTTPS on the existing main task.
if("eg_firmware_update" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.firmware-update.defaults")
endif()
# Native HTTPS is explicit; keep TLS memory tuning isolated to its composition.
if("eg_management_https" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.management-https.defaults")
endif()
# Native PM is opt-in with the central power feature. Safe boot keeps DFS off.
if("eg_power" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.power.defaults")
endif()
# Networking defaults are isolated to explicit network selections.
if("eg_network" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.network.defaults")
endif()
if("eg_wifi_native" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.wifi-native.defaults")
    if("eg_wifi_hotspot" IN_LIST EG_SELECTED_COMPONENTS)
        list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.wifi-hotspot.defaults")
    else()
        list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.wifi-sta-only.defaults")
    endif()
endif()
if("eg_ble_native" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ble-native.defaults")
    if("eg_wifi_native" IN_LIST EG_SELECTED_COMPONENTS)
        list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ble-wifi-coex.defaults")
    endif()
endif()
if("eg_ethernet_native" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ethernet-native.defaults")
elseif("eg_ethernet_spi" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.ethernet-spi.defaults")
endif()
if("eg_wifi_hosted" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/optional_components/eg_wifi_hosted")
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.wifi-hosted.defaults")
endif()
if(EG_PLANNED_LAYOUT)
    list(APPEND SDKCONFIG_DEFAULTS "${EG_COMPOSITION_DIR}/sdkconfig.layout")
endif()
set(COMPONENTS main ${EG_SELECTED_COMPONENTS})
if(EG_ENABLE_PSRAM)
    list(APPEND COMPONENTS esp_psram)
endif()
set(PROJECT_VER "0.0.1")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
if("eg_wifi_hosted" IN_LIST EG_SELECTED_COMPONENTS)
    idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_BINARY_DIR}/dependencies.lock")
endif()
project(espgeneric)

if(EG_ADAPTIVE)
    idf_build_get_property(eg_components BUILD_COMPONENTS)
    foreach(component IN LISTS eg_components)
        if(component MATCHES "^eg_" OR component STREQUAL "main")
            idf_component_get_property(lib ${component} COMPONENT_LIB)
            get_target_property(kind ${lib} TYPE)
            if(NOT kind STREQUAL "INTERFACE_LIBRARY")
                target_compile_options(${lib} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-include${EG_COMPOSITION_DIR}/eg_adaptive_generated.h>")
            endif()
        endif()
    endforeach()
endif()
if(EG_PLANNED_LAYOUT AND NOT CONFIG_PARTITION_TABLE_FILENAME STREQUAL "${EG_COMPOSITION_DIR}/partitions.csv")
    message(FATAL_ERROR "Stale partition selection. Use a fresh build directory.")
endif()

if("eg_ota_single" IN_LIST EG_SELECTED_COMPONENTS)
    add_custom_target(eg_single_release_only
        COMMAND ${CMAKE_COMMAND} -E echo "Single-slot main image is release-only; provision the independent recovery build."
        COMMAND ${CMAKE_COMMAND} -E false)
    foreach(t flash app-flash encrypted-flash encrypted-app-flash)
        if(TARGET ${t})
            add_dependencies(${t} eg_single_release_only)
        endif()
    endforeach()
endif()
