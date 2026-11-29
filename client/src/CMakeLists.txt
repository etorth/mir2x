set(CLIENT_MAIN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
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

if(MIR2X_ENABLE_PINYIN_IME)
    target_compile_definitions(client_objs PRIVATE MIR2X_ENABLE_PINYIN_IME)
    target_link_libraries(client_objs PUBLIC mir2x::libpinyin)
endif()

if(ANDROID)
    # SDLActivity loads libmain.so and calls SDL_main from it
    add_library(client SHARED ${CLIENT_MAIN_SRC})
    set_target_properties(client PROPERTIES OUTPUT_NAME main)
else()
    add_executable(client ${CLIENT_MAIN_SRC})
endif()
target_link_libraries(client PRIVATE client_objs)

if(ANDROID)
    # everything the Gradle project in client/android packs into the APK, it has no install step:
    #
    #     jniLibs/<abi>/libmain.so : the client
    #     assets/res               : the packed client resources
    #     icons/mipmap-*           : the launcher icon, an Android resource dir
    #     java                     : SDL's Java glue
    #     mir2x.properties         : minSdk and abi for build.gradle
    #
    set(MIR2X_ANDROID_DIR ${CMAKE_BINARY_DIR}/android CACHE PATH "Output for the Gradle project in client/android")

    set_target_properties(client PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${MIR2X_ANDROID_DIR}/jniLibs/${ANDROID_ABI})

    # SDL is linked statically into libmain.so, SDLActivity needs its JNI_OnLoad to register SDL's native methods
    target_link_options(client PRIVATE -Wl,--undefined=JNI_OnLoad)

    add_custom_target(client_res ALL
        COMMAND ${MIR2X_PYTHON_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/installres/src/install_res.py
                --install-client
                --ignore-zsdbmaker-error
                --zsdbmaker=$<TARGET_FILE:zsdbmaker>
                --input-dir=${MIR2X_ASSETS_REPO_PATH}
                --output-dir=${MIR2X_ANDROID_DIR}/assets/res
                ${MIR2X_ASSETS_VERSION_ARG}
        USES_TERMINAL
        VERBATIM)
    add_dependencies(client_res zsdbmaker_host mir2x_resources)

    set(MIR2X_SDL3_JAVA_DIR ${MIR2X_ANDROID_DIR}/java)
    include(${CMAKE_SOURCE_DIR}/cmake/download/sdl3java.cmake)

    # same icon as the desktop window, 48x48 is the mdpi launcher size, Android scales it for other densities
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/winicon.png ${MIR2X_ANDROID_DIR}/icons/mipmap-mdpi/ic_launcher.png COPYONLY)

    string(REGEX MATCH "[0-9]+$" MIR2X_ANDROID_MIN_SDK "${ANDROID_PLATFORM}") # android-28 or 28
    if(NOT MIR2X_ANDROID_MIN_SDK)
        message(FATAL_ERROR "Can't get the API level from ANDROID_PLATFORM: ${ANDROID_PLATFORM}")
    endif()

    file(WRITE ${MIR2X_ANDROID_DIR}/mir2x.properties
        "minSdk=${MIR2X_ANDROID_MIN_SDK}\n"
        "abi=${ANDROID_ABI}\n")
    return()
endif()

install(TARGETS client DESTINATION client)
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
