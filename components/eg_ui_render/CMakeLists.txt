idf_component_register(SRCS "eg_ui_render.c" INCLUDE_DIRS "include" REQUIRES eg_ui eg_render PRIV_REQUIRES eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ui_render_init" "-u eg_ui_render_invalidate" "-u eg_ui_render_step")
