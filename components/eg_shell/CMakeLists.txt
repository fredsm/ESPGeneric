idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_managers" IN_LIST EG_SELECTED_COMPONENTS)
    set(managers eg_managers)
endif()
idf_component_register(SRCS "eg_shell.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "../../main"
    REQUIRES eg_keyboard eg_reference_tools ${managers} PRIV_REQUIRES eg_events)
if(managers)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_MANAGERS=1)
endif()
