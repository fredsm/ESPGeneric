# No download or automatic selection. Build only software-renderer dependencies.
set(src "${LVGL_SOURCE}/src")
file(GLOB units "${src}/*.c" "${src}/draw/*.c" "${src}/draw/sw/*.c"
    "${src}/draw/sw/blend/*.c" "${src}/stdlib/*.c" "${src}/stdlib/builtin/*.c"
    "${src}/osal/lv_os.c" "${src}/osal/lv_os_none.c" "${src}/font/*.c" "${src}/font/fmt_txt/*.c" "${src}/draw/convert/*.c" "${src}/libs/bin_decoder/*.c" "${src}/themes/*.c")
foreach(dir core display indev layouts misc tick widgets)
    file(GLOB_RECURSE group "${src}/${dir}/*.c")
    list(APPEND units ${group})
endforeach()
list(FILTER units EXCLUDE REGEX "montserrat_([1-9]|10|12|16|18|22|24|26|3[0-9]|42|44|46|48)\\.c$")
add_library(candidate STATIC ${units})
target_compile_definitions(candidate PUBLIC LV_CONF_INCLUDE_SIMPLE=1)
target_include_directories(candidate PUBLIC "${CMAKE_CURRENT_LIST_DIR}" "${LVGL_SOURCE}")
if(NOT MSVC)
    target_compile_options(candidate PRIVATE -Os -ffunction-sections -fdata-sections)
endif()
