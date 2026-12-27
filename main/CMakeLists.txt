idf_component_register(SRCS "app_main.c"
    PRIV_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/generated/composition"
    PRIV_REQUIRES esp_system log eg_platform eg_board)
