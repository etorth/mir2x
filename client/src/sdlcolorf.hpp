#pragma once
#include <cstdint>
#include <SDL3/SDL_pixels.h>
#include "colorf.hpp"

// colorf's SDL_Color conversions, the client's only, common and the server don't use SDL

namespace colorf
{
    inline SDL_Color RGBA2SDLColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        SDL_Color color;
        color.r = r;
        color.g = g;
        color.b = b;
        color.a = a;
        return color;
    }

    inline SDL_Color RGBA2SDLColor(uint32_t color)
    {
        return RGBA2SDLColor(colorf::R(color), colorf::G(color), colorf::B(color), colorf::A(color));
    }

    inline uint32_t SDLColor2RGBA(const SDL_Color &color)
    {
        return RGBA(color.r, color.g, color.b, color.a);
    }
}
