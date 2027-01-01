idf_component_register(SRCS "eg_shell.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "../../main"
    REQUIRES eg_keyboard eg_reference_tools PRIV_REQUIRES eg_events)
