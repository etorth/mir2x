#include <cstdint>
#include "strf.hpp"
#include "totype.hpp"
#include "server.hpp"
#include "fflerror.hpp"
#include "zsdbassetreader.hpp"

extern std::unique_ptr<Server> g_server;

ZSDBAssetReader::ZSDBAssetReader(const char *path)
    : m_asset([path]
      {
          fflassert(g_server->assetManager);
          fflassert(str_haschar(path));
          return AAssetManager_open(g_server->assetManager, path, AASSET_MODE_RANDOM);
      }())
{
    if(!m_asset){
        throw fflpanic("failed to open asset: {}", path);
    }
}

void ZSDBAssetReader::read(size_t offset, void *data, size_t size)
{
    if(AAsset_seek64(m_asset.get(), check_cast<off64_t>(offset), SEEK_SET) < 0){
        throw fflpanic("failed to seek asset to offset {}", offset);
    }

    for(size_t done = 0; done < size;){
        const auto count = AAsset_read(m_asset.get(), static_cast<uint8_t *>(data) + done, size - done);
        if(count <= 0){
            throw fflpanic("failed to read asset at offset {}: {} of {} bytes read", offset, done, size);
        }
        done += static_cast<size_t>(count);
    }
}
