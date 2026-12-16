# AI-generated unit tests for individual client/src classes/submodules. each test is its
# own standalone executable (see mir2x_add_unit_test() in cmake/Mir2xTest.cmake), reusing
# client_objs (the client build minus main.cpp) so it exercises the exact same compiled
# code as the real client without recompiling it.
#
# these targets are EXCLUDE_FROM_ALL: they do not slow down normal "build everything" runs.
# build+run all registered tests project-wide via `cmake --build <builddir> --target check`
# (from the top of the build tree), or build/run a single one explicitly, e.g.:
#
#   cmake --build <builddir> --target test_xmltypeset
#   ctest --test-dir <builddir> -R '^xmltypeset/' --output-on-failure
#
# unit tests that need the packed client resources (fontex.zsdb / emoji.zsdb) require
# `cmake --install <builddir>` to have been run at least once; they default to reading
# from ${CMAKE_INSTALL_PREFIX}/client/res; override with MIR2X_TEST_RES_DIR.

mir2x_add_unit_test(
    NAME xmltypeset
    SOURCES test_xmltypeset.cpp
    LIBS client_objs
    DEPENDS zsdbmaker mir2x_resources
)
target_compile_definitions(test_xmltypeset PRIVATE
    MIR2X_TEST_DEFAULT_RES_DIR="${CMAKE_INSTALL_PREFIX}/client/res")

mir2x_add_unit_test(
    NAME netio
    SOURCES test_netio.cpp ../../src/netio.cpp
    LIBS common
)
target_include_directories(test_netio PRIVATE ../../src)

mir2x_add_unit_test(
    NAME widget
    SOURCES test_widget.cpp ../../src/widget.cpp
    LIBS common mir2x::sdl3_ext
)
target_include_directories(test_widget PRIVATE ../../src)

mir2x_add_unit_test(
    NAME coroscheduler
    SOURCES test_coroscheduler.cpp
    LIBS common
)
target_include_directories(test_coroscheduler PRIVATE ../../src)

mir2x_add_unit_test(
    NAME zsdbreader
    SOURCES test_zsdbreader.cpp ../../src/zsdbsdlreader.cpp
    LIBS common mir2x::sdl3
)
target_include_directories(test_zsdbreader PRIVATE ../../src)
