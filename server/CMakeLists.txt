# the core is always built, the client links it, MIR2X_BUILD_SERVER picks the server programs
add_subdirectory(core)

if(MIR2X_BUILD_SERVER AND NOT ANDROID)
    add_subdirectory(headless)
endif()

if(MIR2X_BUILD_SERVER AND MIR2X_BUILD_SERVER_GUI)
    add_subdirectory(gui)
endif()

if(MIR2X_BUILD_TESTS)
    add_subdirectory(test)
endif()
