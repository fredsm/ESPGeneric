idf_component_register(SRCS "eg_network.c" INCLUDE_DIRS "include"
    REQUIRES eg_connectivity esp_netif freertos
    PRIV_REQUIRES esp_event lwip eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_net_init"
    "-u eg_net_start"
    "-u eg_net_priority"
    "-u eg_net_attach"
    "-u eg_net_quiesce"
    "-u eg_net_detach"
    "-u eg_net_signal"
    "-u eg_net_pump"
    "-u eg_net_status"
    "-u eg_net_route"
    "-u eg_net_shutdown")
