#include "platform.hpp"
#include "scriptfs.hpp"

#if MIR2X_PLATFORM_ANDROID

#include <regex>
#include <memory>
#include <cstdint>
#include <android/asset_manager.h>
#include "strf.hpp"
#include "totype.hpp"
#include "fflerror.hpp"

extern AAssetManager *g_assetManager;

bool scriptfs::hasFile(const char *path)
{
    fflassert(g_assetManager);
    if(auto asset = AAssetManager_open(g_assetManager, path, AASSET_MODE_UNKNOWN)){
        AAsset_close(asset);
        return true;
    }
    return false;
}

std::string scriptfs::readFile(const char *path)
{
    fflassert(g_assetManager);
    const std::unique_ptr<AAsset, decltype(&AAsset_close)> asset(AAssetManager_open(g_assetManager, path, AASSET_MODE_BUFFER), &AAsset_close);

    if(!asset){
        throw fflpanic("failed to open asset: {}", path);
    }

    std::string result(check_cast<size_t>(AAsset_getLength64(asset.get())), '\0');
    for(size_t done = 0; done < result.size();){
        const auto count = AAsset_read(asset.get(), result.data() + done, result.size() - done);
        if(count <= 0){
            throw fflpanic("failed to read asset {}: {} of {} bytes read", path, done, result.size());
        }
        done += static_cast<size_t>(count);
    }
    return result;
}

std::vector<std::string> scriptfs::getFileList(const char *dir, const char *reg)
{
    fflassert(g_assetManager);
    fflassert(str_haschar(dir));

    const std::unique_ptr<AAssetDir, decltype(&AAssetDir_close)> assetDir(AAssetManager_openDir(g_assetManager, dir), &AAssetDir_close);
    if(!assetDir){
        return {};
    }

    // AAssetDir lists the files of dir only, its subdirectories are skipped as the desktop listing does
    const std::regex matchRegex(str_haschar(reg) ? reg : ".*");
    std::vector<std::string> result;

    while(const char *fileName = AAssetDir_getNextFileName(assetDir.get())){
        if(std::regex_match(fileName, matchRegex)){
            result.emplace_back(fileName);
        }
    }
    return result;
}

#else

#include "filesys.hpp"

bool scriptfs::hasFile(const char *path)
{
    return filesys::hasFile(path);
}

std::string scriptfs::readFile(const char *path)
{
    return filesys::readFile(path);
}

std::vector<std::string> scriptfs::getFileList(const char *dir, const char *reg)
{
    return filesys::getFileList(dir, false, reg);
}

#endif
