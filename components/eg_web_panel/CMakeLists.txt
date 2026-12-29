idf_component_register(SRCS "eg_web_panel.c" INCLUDE_DIRS "include"
    REQUIRES eg_management_https EMBED_TXTFILES "panel.html")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_web_panel_start")
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_console" IN_LIST EG_SELECTED_COMPONENTS)
    target_sources(${COMPONENT_LIB} PRIVATE "eg_panel_console.c")
endif()
