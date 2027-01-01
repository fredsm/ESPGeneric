idf_component_register(SRCS "eg_scanout.c" INCLUDE_DIRS "include"
    REQUIRES eg_display eg_board eg_resources PRIV_REQUIRES heap esp_mm eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_scanout_plan" "-u eg_scanout_admit" "-u eg_scanout_claim" "-u eg_scanout_write")
