idf_component_register(SRCS "eg_render.c" INCLUDE_DIRS "include" REQUIRES eg_display)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_render_rows" "-u eg_render_fill" "-u eg_render_outline" "-u eg_render_text")

# Exact ASCII/control glyphs are needed only for the optional keyboard.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_keyboard" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_RENDER_KEYBOARD=1)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_render_keyboard_packet")
endif()
