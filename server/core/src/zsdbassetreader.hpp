#pragma once
#include <memory>
#include <cstddef>
#include <android/asset_manager.h>
#include "zsdb.hpp"

// reads a zsdb inside the APK through Server::assetManager, see ServerHandle::setAssetManager(), Android only
// the server doesn't use SDL, the client's ZSDBSDLReader isn't for it
// Gradle stores .zsdb uncompressed, seeking is cheap

class ZSDBAssetReader final: public ZSDBReader
{
    private:
        struct AssetDeleter
        {
            void operator()(AAsset *asset) const
            {
                AAsset_close(asset);
            }
        };

    private:
        std::unique_ptr<AAsset, AssetDeleter> m_asset;

    public:
        explicit ZSDBAssetReader(const char *); // path inside the APK's assets, e.g. res/map/mapbin.zsdb

    public:
        void read(size_t, void *, size_t) override;
};
