idf_component_register(SRCS "eg_automation_dispatch.c" INCLUDE_DIRS "include" REQUIRES eg_automation)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_automation_dispatch_step" "-u eg_automation_dispatch_due" "-u eg_automation_dispatch_sleep_ready")
