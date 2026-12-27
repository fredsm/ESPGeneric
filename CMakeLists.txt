cmake_minimum_required(VERSION 3.16)

# Resolve the physical profile before ESP-IDF resolves component dependencies.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ESPGENERIC_BOARD "" CACHE STRING "Board profile ID")
set(ESPGENERIC_MEMORY "" CACHE STRING "Board memory variant")
set(EG_REQUESTED_TARGET "${IDF_TARGET}")
if(NOT EG_REQUESTED_TARGET AND DEFINED ENV{IDF_TARGET})
    set(EG_REQUESTED_TARGET "$ENV{IDF_TARGET}")
endif()
set(EG_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/board")
# Keep firmware/configuration identity isolated per native build directory.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig" CACHE FILEPATH "Generated SDK configuration")
get_filename_component(EG_CONFIG_PATH "${SDKCONFIG}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
if(NOT EG_CONFIG_PATH STREQUAL "${CMAKE_BINARY_DIR}/sdkconfig")
    message(FATAL_ERROR "Use the per-build SDKCONFIG at <build directory>/sdkconfig")
endif()
file(GLOB_RECURSE EG_BOARD_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boards/*/board.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/board_profiles.py" ${EG_BOARD_FILES})
execute_process(COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/board_profiles.py"
    "--board=${ESPGENERIC_BOARD}" "--variant=${ESPGENERIC_MEMORY}"
    "--target=${EG_REQUESTED_TARGET}" "--out=${EG_GENERATED_DIR}"
    RESULT_VARIABLE EG_RESOLVER_RESULT)
if(NOT EG_RESOLVER_RESULT EQUAL 0)
    message(FATAL_ERROR "ESPGeneric board selection failed")
endif()
include("${EG_GENERATED_DIR}/selection.cmake")
set(IDF_TARGET "${EG_RESOLVED_TARGET}" CACHE STRING "Processor selected by board" FORCE)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.defaults;${EG_GENERATED_DIR}/sdkconfig.board")
set(COMPONENTS main)
if(EG_ENABLE_PSRAM)
    list(APPEND COMPONENTS esp_psram)
endif()
set(PROJECT_VER "0.0.1")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(espgeneric)
