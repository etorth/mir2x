# server: the headless server, links the same core as servergui, see server/core/src
mir2x_list_source_recursive(SERVER_HEADLESS_SRCS)

add_executable(server ${SERVER_HEADLESS_SRCS})
target_link_libraries(server PRIVATE server_objs)
install(TARGETS server DESTINATION server)
