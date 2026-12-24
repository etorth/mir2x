set(CLIENT_MAIN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)

# Android and iOS have no install step, pack the client resources into RES_DIR at build time
function(mir2x_add_client_res RES_DIR)
    add_custom_target(client_res ALL
        COMMAND ${MIR2X_PYTHON_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/installres/src/install_res.py
                --install-client
                --ignore-zsdbmaker-error
                --zsdbmaker=$<TARGET_FILE:zsdbmaker>
                --input-dir=${MIR2X_ASSETS_REPO_PATH}
                --output-dir=${RES_DIR}
                ${MIR2X_ASSETS_VERSION_ARG}
        USES_TERMINAL
        VERBATIM)
    add_dependencies(client_res zsdbmaker_host mir2x_resources)
endfunction()

# Android and iOS have no install step, copy the local server's scripts and the downloaded 3rdparty Lua modules into SCRIPT_DIR at build time
# copied fresh, a script deleted from server/script doesn't stay in the app
function(mir2x_add_server_script SCRIPT_DIR)
    add_custom_target(server_script ALL
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${SCRIPT_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/server/script ${SCRIPT_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${SCRIPT_DIR}/3rdparty
        COMMAND ${CMAKE_COMMAND} -E copy ${MIR2X_DEBUGGER_LUA} ${MIR2X_INSPECT_LUA} ${SCRIPT_DIR}/3rdparty
        VERBATIM)
endfunction()

mir2x_list_source_recursive_filtered(CLIENT_OBJ_SRCS
    EXCLUDE ${CLIENT_MAIN_SRC})

# client_objs contains the client implementation without main.cpp so unit tests can reuse it.
add_library(client_objs OBJECT ${CLIENT_OBJ_SRCS})
target_include_directories(client_objs PUBLIC ${MIR2X_COMMON_SOURCE_DIR})
target_include_directories(client_objs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(client_objs PUBLIC
    common
    mir2x::sdl3_ext)

if(MIR2X_DESKTOP_BUILD)
    add_dependencies(client_objs zsdbmaker mir2x_resources)
endif()

# the local server runs in the client process, see localserver.hpp
# an object library's objects don't pass through another object library, its consumers link them directly
target_link_libraries(client_objs PUBLIC server_objs INTERFACE $<TARGET_OBJECTS:server_objs>)

if(MIR2X_ENABLE_PINYIN_IME)
    target_compile_definitions(client_objs PRIVATE MIR2X_ENABLE_PINYIN_IME)
    target_link_libraries(client_objs PUBLIC mir2x::libpinyin)
endif()

if(ANDROID)
    # SDLActivity loads libclient.so and calls SDL_main from it, see MainActivity.getLibraries()
    add_library(client SHARED ${CLIENT_MAIN_SRC})
elseif(IOS)
    add_executable(client MACOSX_BUNDLE ${CLIENT_MAIN_SRC})
else()
    add_executable(client ${CLIENT_MAIN_SRC})
endif()
target_link_libraries(client PRIVATE client_objs)

if(ANDROID)
    # everything the Gradle project in client/android packs into the APK, it has no install step:
    #
    #     jniLibs/<abi>/libclient.so : the client, the local server runs in it, see localserver.hpp
    #     assets/res                 : the packed client resources, the local server reads res/map/mapbin.zsdb too
    #     assets/server/script       : the local server's scripts, with the downloaded 3rdparty Lua modules
    #     icons/mipmap-*             : the launcher icon, an Android resource dir
    #     java                       : SDL's Java glue
    #     mir2x.properties           : minSdk and abi for build.gradle
    #
    set_target_properties(client PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${MIR2X_ANDROID_DIR}/jniLibs/${ANDROID_ABI})

    # SDL is linked statically into libclient.so, SDLActivity needs its JNI_OnLoad to register SDL's native methods
    target_link_options(client PRIVATE -Wl,--undefined=JNI_OnLoad)

    mir2x_add_client_res(${MIR2X_ANDROID_DIR}/assets/res)

    mir2x_add_server_script(${MIR2X_ANDROID_DIR}/assets/server/script)

    set(MIR2X_SDL3_JAVA_DIR ${MIR2X_ANDROID_DIR}/java)
    include(${CMAKE_SOURCE_DIR}/cmake/download/sdl3java.cmake)

    # same icon as the desktop window, it's 1024x1024, put it in the highest density so Android only scales it down
    # an mdpi icon is upscaled by 4x on an xxxhdpi device
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/winicon.png ${MIR2X_ANDROID_DIR}/icons/mipmap-xxxhdpi/ic_launcher.png COPYONLY)

    string(REGEX MATCH "[0-9]+$" MIR2X_ANDROID_MIN_SDK "${ANDROID_PLATFORM}") # android-28 or 28
    if(NOT MIR2X_ANDROID_MIN_SDK)
        message(FATAL_ERROR "Can't get the API level from ANDROID_PLATFORM: ${ANDROID_PLATFORM}")
    endif()

    file(WRITE ${MIR2X_ANDROID_DIR}/mir2x.properties
        "minSdk=${MIR2X_ANDROID_MIN_SDK}\n"
        "abi=${ANDROID_ABI}\n")
    return()
endif()

if(IOS)
    # the unsigned app, users sign it with their own Apple ID when sideloading:
    #
    #     ios/Payload/mir2x.app          : the app bundle, flat on iOS
    #         mir2x                      : the client, the local server runs in it, see localserver.hpp
    #         Info.plist                 : from client/ios/Info.plist.in
    #         AppIcon60x60@{2x,3x}.png   : the home screen icon, scaled from the window icon
    #         res                        : the packed client resources, SDL starts the app in the bundle, the local server reads res/map/mapbin.zsdb too
    #         server/script              : the local server's scripts, with the downloaded 3rdparty Lua modules
    #     ios/mir2x.ipa                  : the zipped Payload directory
    #
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        message(FATAL_ERROR "iOS build needs -DCMAKE_OSX_DEPLOYMENT_TARGET=<minimum iOS version>, Info.plist uses it as MinimumOSVersion")
    endif()

    set(MIR2X_IOS_DIR ${CMAKE_BINARY_DIR}/ios)
    set(MIR2X_IOS_APP_DIR ${MIR2X_IOS_DIR}/Payload/mir2x.app)

    set_target_properties(client PROPERTIES
        OUTPUT_NAME                        mir2x
        RUNTIME_OUTPUT_DIRECTORY           ${MIR2X_IOS_DIR}/Payload
        MACOSX_BUNDLE_INFO_PLIST           ${CMAKE_SOURCE_DIR}/client/ios/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER       com.github.etorth.mir2x
        MACOSX_BUNDLE_BUNDLE_NAME          mir2x
        MACOSX_BUNDLE_BUNDLE_VERSION       1
        MACOSX_BUNDLE_SHORT_VERSION_STRING 0.1)

    # the window icon is 1024x1024, iOS wants 120x120 and 180x180 for the iPhone home screen
    find_program(MIR2X_SIPS sips REQUIRED)
    add_custom_command(TARGET client POST_BUILD
        COMMAND ${MIR2X_SIPS} -z 120 120 ${CMAKE_CURRENT_SOURCE_DIR}/winicon.png --out ${MIR2X_IOS_APP_DIR}/AppIcon60x60@2x.png
        COMMAND ${MIR2X_SIPS} -z 180 180 ${CMAKE_CURRENT_SOURCE_DIR}/winicon.png --out ${MIR2X_IOS_APP_DIR}/AppIcon60x60@3x.png
        VERBATIM)

    mir2x_add_client_res(${MIR2X_IOS_APP_DIR}/res)
    mir2x_add_server_script(${MIR2X_IOS_APP_DIR}/server/script)

    # zip only adds to an existing archive, create it from scratch
    find_program(MIR2X_ZIP zip REQUIRED)
    add_custom_target(client_ipa ALL
        COMMAND ${CMAKE_COMMAND} -E rm -f mir2x.ipa
        COMMAND ${MIR2X_ZIP} -q -r mir2x.ipa Payload
        WORKING_DIRECTORY ${MIR2X_IOS_DIR}
        USES_TERMINAL
        VERBATIM)
    add_dependencies(client_ipa client client_res server_script)
    return()
endif()

install(TARGETS client DESTINATION client)

# the local server's scripts, it reads the map from the client's res/map/mapbin.zsdb
install(DIRECTORY ${CMAKE_SOURCE_DIR}/server/script DESTINATION client/server)
if(MIR2X_ENABLE_PINYIN_IME AND MIR2X_LIBPINYIN_DATA_DIR)
    install(DIRECTORY ${MIR2X_LIBPINYIN_DATA_DIR} DESTINATION client)
endif()
install(CODE "execute_process(
    COMMAND ${MIR2X_PYTHON_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/installres/src/install_res.py
            --install-client
            --ignore-zsdbmaker-error
            --zsdbmaker=$<TARGET_FILE:zsdbmaker>
            --input-dir=${MIR2X_ASSETS_REPO_PATH}
            --output-dir=${CMAKE_INSTALL_PREFIX}/client/res
            ${MIR2X_ASSETS_VERSION_ARG}
    COMMAND_ERROR_IS_FATAL ANY
)")
