#pragma once
#include "platform.hpp"

#if MIR2X_PLATFORM_ANDROID
struct AAssetManager;
int serverMain(int, char *[], AAssetManager *); // the APK's assets, see serverjni.cpp
#else
int serverMain(int, char *[]);
#endif
