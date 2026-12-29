idf_component_register(SRCS "eg_ota_activation.c" INCLUDE_DIRS "include"
    REQUIRES eg_ota PRIV_REQUIRES app_update esp_partition)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_activate" "-u eg_ota_trial_accept"
    "-u eg_ota_trial_reject" "-u eg_ota_trial_status" "-u eg_ota_power_bind" "-u eg_ota_sleep_quiescent")
