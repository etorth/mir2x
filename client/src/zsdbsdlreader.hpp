#pragma once
#include <memory>
#include <cstddef>
#include <SDL3/SDL_iostream.h>
#include "zsdb.hpp"

// reads a zsdb through SDL_IOStream
// on Android the client resources are assets inside the APK, not files: SDL_IOFromFile() opens a relative path
// from the app's internal storage first, then from the APK assets through the AAssetManager
class ZSDBSDLReader final: public ZSDBReader
{
    private:
        struct IOStreamDeleter
        {
            void operator()(SDL_IOStream *io) const
            {
                SDL_CloseIO(io);
            }
        };

    private:
        std::unique_ptr<SDL_IOStream, IOStreamDeleter> m_io;

    public:
        explicit ZSDBSDLReader(const char *);

    public:
        void read(size_t, void *, size_t) override;
};
