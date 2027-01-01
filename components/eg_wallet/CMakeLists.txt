idf_component_register(SRCS "eg_wallet.cpp" "catima.c" "callisto/idwallet_barcode.cpp" "callisto/idwallet_matrix.cpp"
    "callisto/idwallet_pdf417.cpp" "callisto/qrcodegen.c" "callisto/code128.c" INCLUDE_DIRS "include" REQUIRES eg_lock)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-misleading-indentation)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_wallet_encode")
