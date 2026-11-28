find_package(Threads REQUIRED)

find_package(ZLIB REQUIRED)
find_package(PNG REQUIRED)
find_package(Lua REQUIRED)
find_package(lz4 CONFIG REQUIRED)
find_package(zstd CONFIG REQUIRED)
find_package(tinyxml2 CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(SDL3_ttf CONFIG REQUIRED)
find_package(SDL3_mixer CONFIG REQUIRED)
find_package(SDL3_gfx CONFIG REQUIRED)
find_package(asio CONFIG REQUIRED)
find_package(cereal CONFIG REQUIRED)
find_package(sol2 CONFIG REQUIRED)
find_package(utf8cpp CONFIG REQUIRED)
find_package(unofficial-tiny-aes-c CONFIG REQUIRED)
find_package(argh CONFIG REQUIRED)

find_path(LIBPOPCNT_INCLUDE_DIR REQUIRED NAMES libpopcnt.h)
find_path(PHMAP_INCLUDE_DIR REQUIRED NAMES parallel_hashmap/phmap.h)

if(MIR2X_NEED_FLTK)
    find_package(OpenGL REQUIRED)
    find_package(FLTK CONFIG REQUIRED)

    # FLTKConfig.cmake sets FLTK_FLUID_EXECUTABLE to the target name "fluid", it only works if FLTK exports that target
    # on macOS fluid is an app bundle that isn't exported, vcpkg puts it at tools/fltk/fluid.app, so look for the program
    if(NOT (TARGET "${FLTK_FLUID_EXECUTABLE}" OR EXISTS "${FLTK_FLUID_EXECUTABLE}"))
        set(MIR2X_SAVED_FIND_APPBUNDLE "${CMAKE_FIND_APPBUNDLE}")
        set(CMAKE_FIND_APPBUNDLE NEVER) # want the program inside fluid.app, not the bundle directory

        find_program(MIR2X_FLUID_EXECUTABLE
            NAMES fluid
            PATHS
                "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/fltk"
                "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/fltk/fluid.app/Contents/MacOS"
            NO_DEFAULT_PATH)

        set(CMAKE_FIND_APPBUNDLE "${MIR2X_SAVED_FIND_APPBUNDLE}")
        if(NOT MIR2X_FLUID_EXECUTABLE)
            message(FATAL_ERROR "Failed to find FLTK fluid executable")
        endif()
        set(FLTK_FLUID_EXECUTABLE "${MIR2X_FLUID_EXECUTABLE}")
    endif()
    message(STATUS "Using FLTK fluid: ${FLTK_FLUID_EXECUTABLE}")
endif()

if(MIR2X_BUILD_SERVER)
    find_package(unofficial-sqlite3 CONFIG REQUIRED)
    find_package(SQLiteCpp CONFIG REQUIRED)
endif()

if(MIR2X_ENABLE_PINYIN_IME)
    find_package(PkgConfig REQUIRED)
    set(PKG_CONFIG_USE_CMAKE_PREFIX_PATH ON)
    pkg_check_modules(LIBPINYIN REQUIRED IMPORTED_TARGET libpinyin)
    pkg_get_variable(MIR2X_LIBPINYIN_DATA_DIR libpinyin pkgdatadir)
    find_library(LIBDB_LIBRARY REQUIRED
        NAMES db db-5.3
        HINTS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib"
        NO_DEFAULT_PATH)
endif()

add_library(mir2x_project_options INTERFACE)
add_library(mir2x::project_options ALIAS mir2x_project_options)
target_compile_definitions(mir2x_project_options INTERFACE
    ASIO_STANDALONE
    SOL_ALL_SAFETIES_ON=1
    SOL_SAFE_NUMERICS=1
    ZSTD_MULTITHREAD
    $<$<CONFIG:Debug>:MIR2X_DEBUG_MODE>)

if(WIN32)
    target_compile_definitions(mir2x_project_options INTERFACE
        WINVER=0x0601
        _WIN32_WINNT=0x0601
        WIN32_LEAN_AND_MEAN
        NOMINMAX)
endif()

if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
    # GCC 16's C++26 constexpr exception declarations conflict with static libstdc++ on MinGW Debug builds.
    target_compile_definitions(mir2x_project_options INTERFACE $<$<CONFIG:Debug>:__cpp_lib_constexpr_exceptions=0>)
endif()

if(MSVC)
    target_compile_options(mir2x_project_options INTERFACE /W4)
    target_compile_definitions(mir2x_project_options INTERFACE _HAS_STD_BYTE=0)
else()
    target_compile_options(mir2x_project_options INTERFACE
        -fno-strict-aliasing
        -Wall
        -Wfatal-errors
        -Wextra
        -Wunused
        -Werror
        -Wno-missing-field-initializers
        $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wno-c23-extensions>) # clang takes the C++26 #embed as an extension
endif()

if(MINGW)
    target_link_options(mir2x_project_options INTERFACE -static -static-libgcc -static-libstdc++)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(mir2x_project_options INTERFACE -static-libgcc -static-libstdc++)
endif()

add_library(mir2x_sdl3 INTERFACE)
add_library(mir2x::sdl3 ALIAS mir2x_sdl3)
target_link_libraries(mir2x_sdl3 INTERFACE
    $<IF:$<TARGET_EXISTS:SDL3::SDL3-static>,SDL3::SDL3-static,SDL3::SDL3-shared>)

add_library(mir2x_sdl3_ext INTERFACE)
add_library(mir2x::sdl3_ext ALIAS mir2x_sdl3_ext)
target_link_libraries(mir2x_sdl3_ext INTERFACE
    mir2x::sdl3
    $<IF:$<TARGET_EXISTS:SDL3_image::SDL3_image-static>,SDL3_image::SDL3_image-static,SDL3_image::SDL3_image-shared>
    $<IF:$<TARGET_EXISTS:SDL3_ttf::SDL3_ttf-static>,SDL3_ttf::SDL3_ttf-static,SDL3_ttf::SDL3_ttf-shared>
    $<IF:$<TARGET_EXISTS:SDL3_mixer::SDL3_mixer-static>,SDL3_mixer::SDL3_mixer-static,SDL3_mixer::SDL3_mixer-shared>
    $<IF:$<TARGET_EXISTS:SDL3_gfx::SDL3_gfx-static>,SDL3_gfx::SDL3_gfx-static,SDL3_gfx::SDL3_gfx-shared>)

add_library(mir2x_lua INTERFACE)
add_library(mir2x::lua ALIAS mir2x_lua)
if(TARGET Lua::Lua)
    target_link_libraries(mir2x_lua INTERFACE Lua::Lua)
else()
    target_include_directories(mir2x_lua SYSTEM INTERFACE ${LUA_INCLUDE_DIR})
    target_link_libraries(mir2x_lua INTERFACE ${LUA_LIBRARIES})
endif()

if(MIR2X_NEED_FLTK)
    add_library(mir2x_fltk INTERFACE)
    add_library(mir2x::fltk ALIAS mir2x_fltk)
    target_include_directories(mir2x_fltk SYSTEM INTERFACE ${FLTK_INCLUDE_DIRS})
    foreach(MIR2X_FLTK_TARGET IN ITEMS fltk_images fltk_gl fltk)
        if(TARGET ${MIR2X_FLTK_TARGET})
            target_link_libraries(mir2x_fltk INTERFACE ${MIR2X_FLTK_TARGET})
        endif()
    endforeach()
    target_link_libraries(mir2x_fltk INTERFACE OpenGL::GL)
endif()

add_library(mir2x_header_deps INTERFACE)
add_library(mir2x::header_deps ALIAS mir2x_header_deps)
target_include_directories(mir2x_header_deps SYSTEM INTERFACE
    ${LIBPOPCNT_INCLUDE_DIR}
    ${PHMAP_INCLUDE_DIR})
target_link_libraries(mir2x_header_deps INTERFACE
    argh
    asio::asio
    cereal::cereal
    sol2::sol2
    utf8::cpp)
if(WIN32)
    target_link_libraries(mir2x_header_deps INTERFACE
        ws2_32
        mswsock)
endif()

add_library(mir2x_common_deps INTERFACE)
add_library(mir2x::common_deps ALIAS mir2x_common_deps)
target_link_libraries(mir2x_common_deps INTERFACE
    mir2x::project_options
    mir2x::sdl3
    mir2x::lua
    mir2x::header_deps
    Threads::Threads
    ZLIB::ZLIB
    PNG::PNG
    lz4::lz4
    zstd::libzstd
    tinyxml2::tinyxml2
    spdlog::spdlog
    unofficial::tiny-aes-c::tiny-aes-c
    ${CMAKE_DL_LIBS})

# Log writes to logcat on Android, spdlog's android_sink needs liblog
if(ANDROID)
    target_link_libraries(mir2x_common_deps INTERFACE log)
endif()

# common keeps FLTK for the server and tools, flwrapper.cpp is in common
if(MIR2X_NEED_FLTK)
    target_link_libraries(mir2x_common_deps INTERFACE mir2x::fltk)
endif()

if(MIR2X_ENABLE_PINYIN_IME)
    add_library(mir2x_libpinyin INTERFACE)
    add_library(mir2x::libpinyin ALIAS mir2x_libpinyin)
    target_link_libraries(mir2x_libpinyin INTERFACE
        PkgConfig::LIBPINYIN
        ${LIBDB_LIBRARY})
endif()

if(MIR2X_BUILD_SERVER)
    add_library(mir2x_sqlitecpp INTERFACE)
    add_library(mir2x::sqlitecpp ALIAS mir2x_sqlitecpp)
    target_link_libraries(mir2x_sqlitecpp INTERFACE
        SQLiteCpp
        unofficial::sqlite3::sqlite3)
endif()
