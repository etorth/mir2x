# servergui: the server with its FLTK GUI, links the same core as the headless server, see server/core/src
set(FLTK_HPP_SRC "")
set(FLTK_CPP_SRC "")
fltk_parse_fl_file(FLTK_HPP_SRC FLTK_CPP_SRC)

mir2x_list_source_recursive(SERVER_GUI_SRCS)

add_executable(servergui ${SERVER_GUI_SRCS} ${FLTK_CPP_SRC})
target_include_directories(servergui PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_include_directories(servergui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}) # the headers fluid generates
target_link_libraries(servergui PRIVATE
    server_objs
    flwrapper)

install(TARGETS servergui DESTINATION server)
