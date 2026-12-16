#include <cstdint>
#include "strf.hpp"
#include "totype.hpp"
#include "fflerror.hpp"
#include "zsdbassetreader.hpp"

ZSDBAssetReader::ZSDBAssetReader(AAssetManager *assetManager, const char *path)
    : m_asset([assetManager, path]
      {
          fflassert(assetManager);
          fflassert(str_haschar(path));
          return AAssetManager_open(assetManager, path, AASSET_MODE_RANDOM);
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
