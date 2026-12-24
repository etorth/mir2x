add_subdirectory(core)

if(NOT ANDROID)
    add_subdirectory(headless)
endif()

if(MIR2X_BUILD_SERVER_GUI)
    add_subdirectory(gui)
endif()

if(MIR2X_BUILD_TESTS)
    add_subdirectory(test)
endif()
