idf_component_register(SRCS "eg_time_sntp.c" "eg_sntp_socket.c" INCLUDE_DIRS "include" REQUIRES eg_time eg_network PRIV_REQUIRES lwip esp_hw_support)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_sntp_start"
    "-u eg_sntp_poll"
    "-u eg_sntp_cancel"
    "-u eg_sntp_request"
    "-u eg_sntp_decode"
)
