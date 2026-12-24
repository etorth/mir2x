# the core, server_objs, is compiled once, the programs and the desktop client link it, each runs the server on its own thread, see ServerHandle in servermain.hpp
# server: the headless server, server/headless/src
# servergui: the server with its FLTK GUI, server/gui/src, the core never includes FLTK

# Android only: the JNI entry LocalServerService calls, and the reader of the map inside the APK
set(SERVER_JNI_SRC ${CMAKE_CURRENT_SOURCE_DIR}/serverjni.cpp)
set(SERVER_ANDROID_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/zsdbassetreader.cpp)

mir2x_list_source_recursive_filtered(SERVER_OBJ_SRCS
    EXCLUDE ${SERVER_JNI_SRC} ${SERVER_ANDROID_SRCS})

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
    # LocalServerService loads libserver.so in its own process and runs the server by JNI, see serverjni.cpp
    # it reads the map and the scripts from the APK, the client's resources already pack res/map/mapbin.zsdb
    add_library(server SHARED ${SERVER_JNI_SRC})
    set_target_properties(server PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${MIR2X_ANDROID_DIR}/jniLibs/${ANDROID_ABI})
    target_link_libraries(server PRIVATE
        server_objs
        android
        log)

    # copied fresh, a script deleted from server/script doesn't stay in the APK
    add_custom_target(server_script ALL
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${MIR2X_ANDROID_DIR}/assets/server/script
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/server/script ${MIR2X_ANDROID_DIR}/assets/server/script
        VERBATIM)
    return()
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
