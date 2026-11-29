#include <mutex>
#include <cstdint>
#include "strf.hpp"
#include "totype.hpp"
#include "fflerror.hpp"
#include "zsdbsdlreader.hpp"

ZSDBSDLReader::ZSDBSDLReader(const char *path)
{
    fflassert(str_haschar(path));
    {
        // on Android SDL creates its AAssetManager and finds the internal storage path on first use, without a lock
        // InitView opens the databases in parallel

        static std::mutex s_openLock;
        const std::lock_guard<std::mutex> lockGuard(s_openLock);
        m_io.reset(SDL_IOFromFile(path, "rb"));
    }

    if(!m_io){
        throw fflpanic("SDL_IOFromFile({}, \"rb\") failed: {}", str_quoted(path), SDL_GetError());
    }
}

void ZSDBSDLReader::read(size_t offset, void *data, size_t size)
{
    if(SDL_SeekIO(m_io.get(), check_cast<int64_t>(offset), SDL_IO_SEEK_SET) < 0){
        throw fflpanic("SDL_SeekIO({}) failed: {}", offset, SDL_GetError());
    }

    for(size_t done = 0; done < size;){
        if(const auto reads = SDL_ReadIO(m_io.get(), static_cast<uint8_t *>(data) + done, size - done); reads > 0){
            done += reads;
        }
        else{
            throw fflpanic("SDL_ReadIO() read {} of {} bytes at offset {}: {}", done, size, offset, (SDL_GetIOStatus(m_io.get()) == SDL_IO_STATUS_EOF) ? "end of file" : SDL_GetError());
        }
    }
}
