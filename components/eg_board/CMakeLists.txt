idf_component_register(SRCS "eg_board.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/generated/board"
    PRIV_REQUIRES eg_platform)
