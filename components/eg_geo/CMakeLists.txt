idf_component_register(SRCS "geo.cpp" "callisto/pmtiles_reader.cpp" "callisto/map_vector_tile.cpp"
    INCLUDE_DIRS "include" PRIV_REQUIRES heap)
set_source_files_properties(callisto/pmtiles_reader.cpp callisto/map_vector_tile.cpp PROPERTIES COMPILE_OPTIONS "-Wno-misleading-indentation")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_geo_load")
