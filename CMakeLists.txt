cmake_minimum_required(VERSION 3.16)

# Start from the smallest explicit component dependency closure.
set(COMPONENTS main)
# Never share generated SDK state between output directories by default.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig" CACHE FILEPATH "Generated SDK configuration")
set(PROJECT_VER "0.0.1")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(espgeneric)

if(NOT IDF_TARGET STREQUAL "esp32s3" AND NOT IDF_TARGET STREQUAL "esp32p4")
    message(FATAL_ERROR "ESPGeneric Stage 0 supports esp32s3 and esp32p4; specify -DIDF_TARGET explicitly.")
endif()
