aux_source_directory(. FLWRAPPER_SRC)

# FLTK helpers for the server GUI and the FLTK tools, the client and a server without the GUI don't link it
add_library(flwrapper ${FLWRAPPER_SRC})

target_include_directories(flwrapper PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(flwrapper
    PRIVATE mir2x::project_options
    PUBLIC  mir2x::fltk)
