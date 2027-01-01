idf_component_register(SRCS "eg_ui_input.c" INCLUDE_DIRS "include" REQUIRES eg_ui eg_input PRIV_REQUIRES eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ui_input_init" "-u eg_ui_input_start" "-u eg_ui_input_stop" "-u eg_ui_input_shutdown" "-u eg_ui_input_pump" "-u eg_ui_input_focus")

# All dependents must see the same router ABI. No modal field or code is
# compiled into ordinary UI/input compositions.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_keyboard" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_UI_INPUT_MODAL=1)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ui_input_modal_ready" "-u eg_ui_input_modal_attach" "-u eg_ui_input_modal_close" "-u eg_ui_input_modal_refresh" "-u eg_ui_input_modal_focus")
endif()
