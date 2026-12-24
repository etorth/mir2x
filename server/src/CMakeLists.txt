# the core, server_objs, is compiled once, the programs below link it, each with its own frontend, see serverMain()
# server: the headless server
# servergui: the server with its FLTK GUI, built with MIR2X_BUILD_SERVER_GUI only, the core never includes FLTK
set(SERVER_MAIN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
set(SERVER_GUI_MAIN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/guimain.cpp)

set(SERVER_GUI_SRCS
    ${CMAKE_CURRENT_SOURCE_DIR}/servergui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/commandinput.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/commandluamodule.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fltableimpl.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/podmonitortable.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/actormonitortable.cpp)

# Android only: the JNI entry LocalServerService calls, and the reader of the map inside the APK
set(SERVER_JNI_SRC ${CMAKE_CURRENT_SOURCE_DIR}/serverjni.cpp)
set(SERVER_ANDROID_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/zsdbassetreader.cpp)

mir2x_list_source_recursive_filtered(SERVER_OBJ_SRCS
    EXCLUDE ${SERVER_MAIN_SRC} ${SERVER_GUI_MAIN_SRC} ${SERVER_GUI_SRCS} ${SERVER_JNI_SRC} ${SERVER_ANDROID_SRCS})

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

add_executable(server ${SERVER_MAIN_SRC})
target_link_libraries(server PRIVATE server_objs)
install(TARGETS server DESTINATION server)

if(MIR2X_BUILD_SERVER_GUI)
    set(FLTK_HPP_SRC "")
    set(FLTK_CPP_SRC "")
    fltk_parse_fl_file(FLTK_HPP_SRC FLTK_CPP_SRC)

    add_executable(servergui ${SERVER_GUI_MAIN_SRC} ${SERVER_GUI_SRCS} ${FLTK_CPP_SRC})
    target_include_directories(servergui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}) # the headers fluid generates
    target_link_libraries(servergui PRIVATE
        server_objs
        flwrapper)
    install(TARGETS servergui DESTINATION server)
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
