#pragma once

// MIR2X_PLATFORM_XXX are always defined as 0 or 1, check them by #if, not #ifdef
// same rules as SDL's SDL_PLATFORM_XXX, sdldevice.hpp verifies they agree
// no dependency, can be included anywhere

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__ANDROID__)
#define MIR2X_PLATFORM_ANDROID 1
#else
#define MIR2X_PLATFORM_ANDROID 0
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
#define MIR2X_PLATFORM_IOS 1
#else
#define MIR2X_PLATFORM_IOS 0
#endif

#if defined(__APPLE__) && !TARGET_OS_IPHONE
#define MIR2X_PLATFORM_MACOS 1
#else
#define MIR2X_PLATFORM_MACOS 0
#endif

#if defined(_WIN32)
#define MIR2X_PLATFORM_WINDOWS 1
#else
#define MIR2X_PLATFORM_WINDOWS 0
#endif

// android also defines __linux__
#if defined(__linux__) && !defined(__ANDROID__)
#define MIR2X_PLATFORM_LINUX 1
#else
#define MIR2X_PLATFORM_LINUX 0
#endif

#define MIR2X_PLATFORM_MOBILE (MIR2X_PLATFORM_ANDROID || MIR2X_PLATFORM_IOS)

// runtime value, the server gets the client's platform by CM_CLIENTPLATFORM
enum PlatformType: int
{
    PLATFORM_NONE    = 0,
    PLATFORM_BEGIN   = 1,
    PLATFORM_LINUX   = 1,
    PLATFORM_WINDOWS,
    PLATFORM_MACOS,
    PLATFORM_ANDROID,
    PLATFORM_IOS,
    PLATFORM_END,
};

constexpr int MIR2X_PLATFORM =
#if   MIR2X_PLATFORM_LINUX
    PLATFORM_LINUX;
#elif MIR2X_PLATFORM_WINDOWS
    PLATFORM_WINDOWS;
#elif MIR2X_PLATFORM_MACOS
    PLATFORM_MACOS;
#elif MIR2X_PLATFORM_ANDROID
    PLATFORM_ANDROID;
#elif MIR2X_PLATFORM_IOS
    PLATFORM_IOS;
#else
    PLATFORM_NONE;
#endif
