idf_component_register(SRCS "eg_automation.c" INCLUDE_DIRS "include" REQUIRES eg_tools PRIV_REQUIRES eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_automation_init" "-u eg_automation_shutdown" "-u eg_automation_count"
    "-u eg_automation_read" "-u eg_automation_at" "-u eg_automation_status" "-u eg_automation_put" "-u eg_automation_remove"
    "-u eg_automation_set_enabled" "-u eg_automation_set_rule_enabled" "-u eg_automation_arm"
    "-u eg_automation_start" "-u eg_automation_pump_time" "-u eg_automation_pump" "-u eg_automation_next_due" "-u eg_automation_claim"
    "-u eg_automation_finish" "-u eg_automation_service" "-u eg_automation_cancel_run" "-u eg_automation_quiescent")
