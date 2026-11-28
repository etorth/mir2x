# SDL's Java glue (org.libsdl.app.SDLActivity and friends) for the Gradle project in client/android
# SDLActivity refuses to start if its version differs from the native SDL, take it from the release vcpkg built
# copies the sources to MIR2X_SDL3_JAVA_DIR

if(NOT SDL3_VERSION)
    message(FATAL_ERROR "SDL3_VERSION is not set, find_package(SDL3) first")
endif()

set(MIR2X_SDL3_JAVA_URL "https://github.com/libsdl-org/SDL/releases/download/release-${SDL3_VERSION}/SDL3-${SDL3_VERSION}.tar.gz")
set(MIR2X_SDL3_JAVA_DOWNLOAD_DIR "${MIR2X_3RD_PARTY_DIR}/download/sdl3java")
set(MIR2X_SDL3_JAVA_ARCHIVE "${MIR2X_SDL3_JAVA_DOWNLOAD_DIR}/SDL3-${SDL3_VERSION}.tar.gz")
set(MIR2X_SDL3_JAVA_SOURCE_DIR "${MIR2X_SDL3_JAVA_DOWNLOAD_DIR}/SDL3-${SDL3_VERSION}/android-project/app/src/main/java")

if(NOT EXISTS "${MIR2X_SDL3_JAVA_ARCHIVE}")
    file(MAKE_DIRECTORY "${MIR2X_SDL3_JAVA_DOWNLOAD_DIR}")
    message(STATUS "Downloading SDL ${SDL3_VERSION} source for its Java glue from ${MIR2X_SDL3_JAVA_URL}")
    file(DOWNLOAD
        "${MIR2X_SDL3_JAVA_URL}"
        "${MIR2X_SDL3_JAVA_ARCHIVE}.tmp"
        STATUS MIR2X_SDL3_JAVA_DOWNLOAD_STATUS
        TLS_VERIFY ON)
    list(GET MIR2X_SDL3_JAVA_DOWNLOAD_STATUS 0 MIR2X_SDL3_JAVA_DOWNLOAD_CODE)
    list(GET MIR2X_SDL3_JAVA_DOWNLOAD_STATUS 1 MIR2X_SDL3_JAVA_DOWNLOAD_MESSAGE)
    if(NOT MIR2X_SDL3_JAVA_DOWNLOAD_CODE EQUAL 0)
        file(REMOVE "${MIR2X_SDL3_JAVA_ARCHIVE}.tmp")
        message(FATAL_ERROR "Failed to download ${MIR2X_SDL3_JAVA_URL}: ${MIR2X_SDL3_JAVA_DOWNLOAD_MESSAGE}")
    endif()
    file(RENAME "${MIR2X_SDL3_JAVA_ARCHIVE}.tmp" "${MIR2X_SDL3_JAVA_ARCHIVE}") # no half-downloaded archive left on failure
endif()

if(NOT IS_DIRECTORY "${MIR2X_SDL3_JAVA_SOURCE_DIR}")
    file(ARCHIVE_EXTRACT
        INPUT "${MIR2X_SDL3_JAVA_ARCHIVE}"
        DESTINATION "${MIR2X_SDL3_JAVA_DOWNLOAD_DIR}"
        PATTERNS "SDL3-${SDL3_VERSION}/android-project/app/src/main/java")

    if(NOT IS_DIRECTORY "${MIR2X_SDL3_JAVA_SOURCE_DIR}")
        message(FATAL_ERROR "No android-project/app/src/main/java in ${MIR2X_SDL3_JAVA_ARCHIVE}")
    endif()
endif()

file(REMOVE_RECURSE "${MIR2X_SDL3_JAVA_DIR}") # drop the sources of an older SDL version
file(COPY "${MIR2X_SDL3_JAVA_SOURCE_DIR}/" DESTINATION "${MIR2X_SDL3_JAVA_DIR}")
message(STATUS "Using SDL ${SDL3_VERSION} Java glue: ${MIR2X_SDL3_JAVA_DIR}")
