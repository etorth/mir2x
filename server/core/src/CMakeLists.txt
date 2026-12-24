# the core, server_objs, is compiled once, the programs and the client link it, each runs the server on its own thread, see ServerHandle in serverapi.hpp
# server: the headless server, server/headless/src
# servergui: the server with its FLTK GUI, server/gui/src, the core never includes FLTK

# Android only: the reader of the map inside the APK
set(SERVER_ANDROID_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/zsdbassetreader.cpp)

mir2x_list_source_recursive_filtered(SERVER_OBJ_SRCS
    EXCLUDE ${SERVER_ANDROID_SRCS})

if(ANDROID)
    list(APPEND SERVER_OBJ_SRCS ${SERVER_ANDROID_SRCS})
endif()

add_library(server_objs OBJECT ${SERVER_OBJ_SRCS})
target_include_directories(server_objs PUBLIC ${MIR2X_COMMON_SOURCE_DIR})
target_include_directories(server_objs PUBLIC ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(server_objs PUBLIC
    common
    mir2x::sqlitecpp)

if(MIR2X_DESKTOP_BUILD)
    add_dependencies(server_objs zsdbmaker mir2x_resources)
endif()

if(ANDROID)
    # the AAssetManager, the server reads the map and the scripts from the APK, see ZSDBAssetReader and scriptfs
    target_link_libraries(server_objs PUBLIC android)
endif()

if(NOT MIR2X_BUILD_SERVER)
    return()
endif()

# the map, the scripts and the database, for both programs
install(DIRECTORY ${CMAKE_SOURCE_DIR}/server/script DESTINATION server)
install(CODE "execute_process(
    COMMAND ${MIR2X_PYTHON_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/installres/src/install_res.py
            --install-server
            --ignore-zsdbmaker-error
            --zsdbmaker=$<TARGET_FILE:zsdbmaker>
            --input-dir=${MIR2X_ASSETS_REPO_PATH}
            --output-dir=${CMAKE_INSTALL_PREFIX}/server
            ${MIR2X_ASSETS_VERSION_ARG}
    COMMAND_ERROR_IS_FATAL ANY
)")
