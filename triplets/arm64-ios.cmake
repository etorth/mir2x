# vcpkg's community arm64-ios triplet, with the deployment target pinned
# without it the ports target the iOS SDK version of the build machine, newer than the client's minimum
# keep it the same as MIR2X_IOS_DEPLOYMENT_TARGET in build.py
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME iOS)
set(VCPKG_OSX_DEPLOYMENT_TARGET 18.0)
