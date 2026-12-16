#pragma once
#include <string>
#include <vector>

// the server's scripts: files on desktop, assets inside the APK on Android
// a path is relative to the working directory on desktop, to the APK's assets on Android, e.g. --script-path=server/script
// see g_assetManager in serverjni.cpp

namespace scriptfs
{
    bool hasFile(const char *);
    std::string readFile(const char *);

    // file names in dir matching regex, no subdirectories, no dir prefix
    std::vector<std::string> getFileList(const char *, const char *);
}
