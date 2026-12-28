idf_component_register(SRCS "eg_render.c" INCLUDE_DIRS "include" REQUIRES eg_display)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_render_rows" "-u eg_render_fill" "-u eg_render_outline" "-u eg_render_text")
