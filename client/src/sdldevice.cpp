#include <cmath>
#include <ranges>
#include <numeric>
#include <cinttypes>
#include <system_error>
#include <unordered_map>
#include <SDL3/SDL.h>
#define SDL_MAIN_NOIMPL // only for SDL_SetMainReady(), needed when SDLDevice runs without SDL's main(), e.g. unit tests; the entry point is in main.cpp
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>

#include "log.hpp"
#include "mathf.hpp"
#include "totype.hpp"
#include "rawbuf.hpp"
#include "colorf.hpp"
#include "sysconst.hpp"
#include "fflerror.hpp"
#include "sdldevice.hpp"
#include "inplacevector.hpp"
#include "clientargparser.hpp"
#include "soundeffecthandle.hpp"

extern Log *g_mir2xLog;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

SDLDeviceHelper::EnableRenderColor::EnableRenderColor(uint32_t color, SDLDevice *devPtr)
    : m_device(devPtr ? devPtr : g_sdlDevice)
{
    if(!SDL_GetRenderDrawColor(m_device->getRenderer(), &m_r, &m_g, &m_b, &m_a)){
        throw fflpanic("get renderer draw color failed: {}", SDL_GetError());
    }

    if(!SDL_SetRenderDrawColor(m_device->getRenderer(), colorf::R(color), colorf::G(color), colorf::B(color), colorf::A(color))){
        throw fflpanic("set renderer draw color failed: {}", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderColor::~EnableRenderColor()
{
    if(!SDL_SetRenderDrawColor(m_device->getRenderer(), m_r, m_g, m_b, m_a)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Set renderer draw color failed: %s", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderBlendMode::EnableRenderBlendMode(SDL_BlendMode blendMode, SDLDevice *devPtr)
    : m_device(devPtr ? devPtr : g_sdlDevice)
{
    if(!SDL_GetRenderDrawBlendMode(m_device->getRenderer(), &m_blendMode)){
        throw fflpanic("get renderer blend mode failed: {}", SDL_GetError());
    }

    if(!SDL_SetRenderDrawBlendMode(m_device->getRenderer(), blendMode)){
        throw fflpanic("set renderer blend mode failed: {}", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderBlendMode::~EnableRenderBlendMode()
{
    if(!SDL_SetRenderDrawBlendMode(m_device->getRenderer(), m_blendMode)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "set renderer blend mode failed: %s", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderCropRectangle::EnableRenderCropRectangle(int x, int y, int w, int h, SDLDevice *devPtr)
    : m_device(devPtr ? devPtr : g_sdlDevice)
    , m_clipped(SDL_RenderClipEnabled(m_device->getRenderer()))
{
    if(m_clipped){
        SDL_GetRenderClipRect(m_device->getRenderer(), &m_rect);
    }

    SDL_Rect newRect;
    newRect.x = x;
    newRect.y = y;
    newRect.w = w;
    newRect.h = h;

    if(!SDL_SetRenderClipRect(m_device->getRenderer(), &newRect)){
        throw fflpanic("set renderer clip rectangle failed: {}", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderCropRectangle::~EnableRenderCropRectangle()
{
    if(!SDL_SetRenderClipRect(m_device->getRenderer(), m_clipped ? &m_rect : nullptr)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "set renderer clip rectangle failed: %s", SDL_GetError());
    }
}

SDLDeviceHelper::RenderNewFrame::RenderNewFrame(SDLDevice *devPtr)
    : m_device(devPtr ? devPtr : g_sdlDevice)
{
    m_device->clearScreen();
}

SDLDeviceHelper::RenderNewFrame::~RenderNewFrame()
{
    m_device->updateFPS();
    m_device->present();
}

SDLDeviceHelper::EnableTextureBlendMode::EnableTextureBlendMode(SDL_Texture *texPtr, SDL_BlendMode mode)
    : m_texPtr(texPtr)
{
    if(!m_texPtr){
        return;
    }

    if(!SDL_GetTextureBlendMode(m_texPtr, &m_blendMode)){
        throw fflpanic("get texture blend mode failed: {}", SDL_GetError());
    }

    if(!SDL_SetTextureBlendMode(m_texPtr, mode)){
        throw fflpanic("set texture blend mode failed: {}", SDL_GetError());
    }
}

SDLDeviceHelper::EnableTextureBlendMode::~EnableTextureBlendMode()
{
    if(!m_texPtr){
        return;
    }

    if(!SDL_SetTextureBlendMode(m_texPtr, m_blendMode)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Setup texture blend mode failed: %s", SDL_GetError());
    }
}

SDLDeviceHelper::EnableTextureModColor::EnableTextureModColor(SDL_Texture *texPtr, uint32_t color)
    : m_texPtr(texPtr)
{
    if(!m_texPtr){
        return;
    }

    if(!SDL_GetTextureColorMod(m_texPtr, &m_r, &m_g, &m_b)){
        throw fflpanic("SDL_GetTextureColorMod({:p}) failed: {}", to_cvptr(m_texPtr), SDL_GetError());
    }

    if(!SDL_GetTextureAlphaMod(m_texPtr, &m_a)){
        throw fflpanic("SDL_GetTextureAlphaMod({:p}) failed: {}", to_cvptr(m_texPtr), SDL_GetError());
    }

    if(!SDL_SetTextureColorMod(m_texPtr, colorf::R(color), colorf::G(color), colorf::B(color))){
        throw fflpanic("SDL_SetTextureColorMod({:p}) failed: {}", to_cvptr(m_texPtr), SDL_GetError());
    }

    if(!SDL_SetTextureAlphaMod(m_texPtr, colorf::A(color))){
        throw fflpanic("SDL_SetTextureAlphaMod({:p}) failed: {}", to_cvptr(m_texPtr), SDL_GetError());
    }
}

SDLDeviceHelper::EnableTextureModColor::~EnableTextureModColor()
{
    if(!m_texPtr){
        return;
    }

    if(!SDL_SetTextureColorMod(m_texPtr, m_r, m_g, m_b)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "set texture mod color failed: %s", SDL_GetError());
    }

    if(!SDL_SetTextureAlphaMod(m_texPtr, m_a)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "set texture mod alpha failed: %s", SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderTarget::EnableRenderTarget(SDL_Texture *argTarget, SDLDevice * argDevice)
    : m_device(argDevice ? argDevice : g_sdlDevice)
    , m_target(SDL_GetRenderTarget(m_device->getRenderer()))
{
    if(argTarget){
        // SDL3 exposes texture properties for access mode (SDL_QueryTexture removed)
        const auto props = SDL_GetTextureProperties(argTarget);
        const auto access = static_cast<SDL_TextureAccess>(SDL_GetNumberProperty(props, SDL_PROP_TEXTURE_ACCESS_NUMBER, -1));
        if(access != SDL_TEXTUREACCESS_TARGET){
            throw fflpanic("Texture can not be used as renderer target: {:p}", to_cvptr(argTarget));
        }
    }

    if(!SDL_SetRenderTarget(m_device->getRenderer(), argTarget)){
        throw fflpanic("SDL_SetRenderTarget({:p}) failed: {}", to_cvptr(argTarget), SDL_GetError());
    }
}

SDLDeviceHelper::EnableRenderTarget::~EnableRenderTarget()
{
    if(!SDL_SetRenderTarget(m_device->getRenderer(), m_target)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "SDL_SetRenderTarget(%p) failed: %s", to_cvptr(m_target), SDL_GetError());
    }
}

int SDLDeviceHelper::getPlatformIME([[maybe_unused]] int ime)
{
#if MIR2X_PLATFORM_MOBILE
    // no physical keyboard on android and iOS, only system IME shows the on-screen keyboard
    // IME_DISABLE and IME_EMBEDED both need SDL_EVENT_KEY_DOWN, which on-screen keyboard doesn't send
    return IME_SYSTEM;
#else
    return ime;
#endif
}

char SDLDeviceHelper::getKeyChar(const SDL_Event &event, bool checkShiftKey)
{
    const static std::unordered_map<SDL_Keycode, const char *> s_lookupTable
    {
        {SDLK_SPACE,        " "   " " },
        {SDLK_APOSTROPHE,   "'"   "\""},
        {SDLK_COMMA,        ","   "<" },
        {SDLK_MINUS,        "-"   "_" },
        {SDLK_PERIOD,       "."   ">" },
        {SDLK_SLASH,        "/"   "?" },
        {SDLK_0,            "0"   ")" },
        {SDLK_1,            "1"   "!" },
        {SDLK_2,            "2"   "@" },
        {SDLK_3,            "3"   "#" },
        {SDLK_4,            "4"   "$" },
        {SDLK_5,            "5"   "%" },
        {SDLK_6,            "6"   "^" },
        {SDLK_7,            "7"   "&" },
        {SDLK_8,            "8"   "*" },
        {SDLK_9,            "9"   "(" },
        {SDLK_SEMICOLON,    ";"   ":" },
        {SDLK_EQUALS,       "="   "+" },
        {SDLK_LEFTBRACKET,  "["   "{" },
        {SDLK_BACKSLASH,    "\\"  "|" },
        {SDLK_RIGHTBRACKET, "]"   "}" },
        {SDLK_GRAVE,        "`"   "~" },
        {SDLK_A,            "a"   "A" },
        {SDLK_B,            "b"   "B" },
        {SDLK_C,            "c"   "C" },
        {SDLK_D,            "d"   "D" },
        {SDLK_E,            "e"   "E" },
        {SDLK_F,            "f"   "F" },
        {SDLK_G,            "g"   "G" },
        {SDLK_H,            "h"   "H" },
        {SDLK_I,            "i"   "I" },
        {SDLK_J,            "j"   "J" },
        {SDLK_K,            "k"   "K" },
        {SDLK_L,            "l"   "L" },
        {SDLK_M,            "m"   "M" },
        {SDLK_N,            "n"   "N" },
        {SDLK_O,            "o"   "O" },
        {SDLK_P,            "p"   "P" },
        {SDLK_Q,            "q"   "Q" },
        {SDLK_R,            "r"   "R" },
        {SDLK_S,            "s"   "S" },
        {SDLK_T,            "t"   "T" },
        {SDLK_U,            "u"   "U" },
        {SDLK_V,            "v"   "V" },
        {SDLK_W,            "w"   "W" },
        {SDLK_X,            "x"   "X" },
        {SDLK_Y,            "y"   "Y" },
        {SDLK_Z,            "z"   "Z" },
    };

    if(const auto p = s_lookupTable.find(event.key.key); p != s_lookupTable.end()){
        return p->second[checkShiftKey && ((event.key.mod & SDL_KMOD_LSHIFT) || (event.key.mod & SDL_KMOD_RSHIFT)) ? 1 : 0];
    }
    return '\0';
}

std::optional<std::tuple<int, int>> SDLDeviceHelper::getEventPLoc(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_MOUSE_MOTION:
            {
                return std::tuple<int, int>
                {
                    to_d(event.motion.x),
                    to_d(event.motion.y),
                };
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                return std::tuple<int, int>
                {
                    to_d(event.button.x),
                    to_d(event.button.y),
                };
            }
        case SDL_EVENT_MOUSE_WHEEL:
            {
                return std::tuple<int, int>
                {
                    to_d(event.wheel.mouse_x),
                    to_d(event.wheel.mouse_y),
                };
            }
        default:
            {
                return {};
            }
    }
}

std::tuple<int, int> SDLDeviceHelper::getTextureSize(const SDL_Texture *texture)
{
    fflassert(texture);
    return {texture->w, texture->h};
}

int SDLDeviceHelper::getTextureWidth(const SDL_Texture *texture, std::optional<int> optW)
{
    if(texture){
        return texture->w;
    }
    else if(optW.has_value() && optW.value() >= 0){
        return optW.value();
    }
    else{
        throw fflpanic("invalid texture pointer and optional width");
    }
}

int SDLDeviceHelper::getTextureHeight(const SDL_Texture *texture, std::optional<int> optH)
{
    if(texture){
        return texture->h;
    }
    else if(optH.has_value() && optH.value() >= 0){
        return optH.value();
    }
    else{
        throw fflpanic("invalid texture pointer and optional height");
    }
}

std::tuple<int, int> SDLDeviceHelper::fromWindowPixelSize(std::tuple<int, int> size, std::optional<float> scale)
{
    fflassert(std::get<0>(size) > 0, size, scale);
    fflassert(std::get<1>(size) > 0, size, scale);

    if(scale.has_value()){
        fflassert(scale.value() > 0);
    }

    return
    {
        to_dround(std::get<0>(size) / scale.value_or(1.0f)),
        to_dround(std::get<1>(size) / scale.value_or(1.0f)),
    };
}

std::tuple<int, int> SDLDeviceHelper::fromWindowLogicalSize(std::tuple<int, int> size, std::optional<float> scale)
{
    fflassert(std::get<0>(size) > 0, size, scale);
    fflassert(std::get<1>(size) > 0, size, scale);

    if(scale.has_value()){
        fflassert(scale.value() > 0);
    }

    return
    {
        to_dround(std::get<0>(size) * scale.value_or(1.0f)),
        to_dround(std::get<1>(size) * scale.value_or(1.0f)),
    };
}

SDLSoundEffectChannel::SDLSoundEffectChannel(SDLDevice *sdlDevice, MIX_Track *track)
    : m_sdlDevice(sdlDevice)
    , m_track(track)
{
    fflassert(m_sdlDevice);
    fflassert(m_track);
}

SDLSoundEffectChannel::~SDLSoundEffectChannel()
{
    if(m_track){
        const std::lock_guard<std::mutex> lockGuard(m_sdlDevice->m_trackLock);
        if(auto p = m_sdlDevice->m_trackStateList.find(m_track); p != m_sdlDevice->m_trackStateList.end()){
            if(const auto hooked = std::exchange(p->second.hooked, false); !hooked){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Sound track gets unhooked unexpectedly: %p", to_cvptr(m_track));
            }
        }
        else{
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Sound track has no associated state: %p", to_cvptr(m_track));
        }
    }
}

void SDLSoundEffectChannel::halt()
{
    if(m_track){
        // MIX_StopTrack outside the lock -- the stopped-callback fires from
        // SDL_mixer's audio thread and re-acquires m_trackLock; holding the
        // lock here would deadlock if the callback is synchronous.
        MIX_StopTrack(m_track, 0);
        {
            const std::lock_guard<std::mutex> lockGuard(m_sdlDevice->m_trackLock);
            m_sdlDevice->m_trackStateList.erase(m_track);
        }
        m_track = nullptr;
    }
}

void SDLSoundEffectChannel::pause()
{
    fflassert(m_track);
    MIX_PauseTrack(m_track);
}

void SDLSoundEffectChannel::resume()
{
    fflassert(m_track);
    MIX_ResumeTrack(m_track);
}

void SDLSoundEffectChannel::setPosition(int distance, int angle)
{
    fflassert(m_track);
    fflassert(distance >= 0, distance);
    SDLDevice::apply3DPosition(m_track, std::min<int>(distance, 255), ((angle % 360) + 360) % 360);
}

SDLDevice::SDLDevice()
{
    if(g_sdlDevice){
        throw fflpanic("multiple initialization for SDLDevice");
    }

    SDL_SetMainReady();

#if MIR2X_PLATFORM_MOBILE
    // without the hint, a resizable window follows the phone orientation, can switch to portrait
    // only allow landscape, the game screen is designed for it
    if(!SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight")){
        throw fflpanic("SDL failed to set orientations: {}", SDL_GetError());
    }

    // by default SDL only converts the first finger to mouse
    // a thumb on the virtual joystick would block all taps, mir2x uses TouchRouter to do the conversion instead

    if(!SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0")){
        throw fflpanic("SDL failed to disable touch mouse events: {}", SDL_GetError());
    }
#endif

    Uint32 sdlFlags = SDL_INIT_VIDEO | SDL_INIT_EVENTS;

    if(!g_clientArgParser->disableAudio){
        sdlFlags |= SDL_INIT_AUDIO;
    }

    if(!SDL_Init(sdlFlags)){
        throw fflpanic("initialization failed for SDL3: {}", SDL_GetError());
    }

    if(!TTF_Init()){
        throw fflpanic("initialization failed for SDL3_ttf: {}", SDL_GetError());
    }

    // SDL3_image dropped IMG_Init/IMG_Quit — no explicit init needed.

    if(!g_clientArgParser->disableAudio){
        if(!MIX_Init()){
            throw fflpanic("initialization failed for SDL3_mixer: {}", SDL_GetError());
        }

        m_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        if(!m_mixer){
            throw fflpanic("MIX_CreateMixerDevice failed: {}", SDL_GetError());
        }

#if defined linux
        if(!SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0")){
            throw fflpanic("SDL failed to disable compositor bypass");
        }
#endif

        m_bgmTrack = MIX_CreateTrack(m_mixer);
        if(!m_bgmTrack){
            throw fflpanic("MIX_CreateTrack(bgm) failed: {}", SDL_GetError());
        }

        m_tracks.reserve(m_trackCount);
        for(size_t i = 0; i < m_trackCount; ++i){
            auto *t = MIX_CreateTrack(m_mixer);
            if(!t){
                throw fflpanic("MIX_CreateTrack failed: {}", SDL_GetError());
            }
            m_tracks.push_back(t);
            m_freeTrackList.insert(t);
            MIX_SetTrackStoppedCallback(t, &SDLDevice::recycleSoundEffectTrack, this);
        }
    }
}

SDLDevice::~SDLDevice()
{
    if(!g_clientArgParser->disableAudio){
        // Unhook stopped-callbacks first.
        // MIX_SetTrackStoppedCallback takes the track's SDL_LockAudioStream, which is the same lock the audio thread holds while inside recycleSoundEffectTrack;
        // so this call blocks briefly if a callback is in flight, and afterwards no future callback can fire for these tracks.
        // Only THEN is it safe to clear m_freeTrackList / m_trackStateList without racing an async insert.
        for(auto *t : m_tracks){
            MIX_SetTrackStoppedCallback(t, nullptr, nullptr);
        }

        m_freeTrackList.clear();
        m_trackStateList.clear();

        for(auto *t : m_tracks){
            MIX_DestroyTrack(t);
        }
        m_tracks.clear();

        if(m_bgmTrack){
            MIX_DestroyTrack(m_bgmTrack);
            m_bgmTrack = nullptr;
        }

        if(m_mixer){
            MIX_DestroyMixer(m_mixer);
            m_mixer = nullptr;
        }
        MIX_Quit();
    }

    for(auto p: m_fontList){
        TTF_CloseFont(p.second);
    }
    m_fontList.clear();

    for(auto p: m_cover){
        SDL_DestroyTexture(p.second);
    }
    m_cover.clear();

    // Reset explicitly before SDL_Quit so the SDL handles release while the
    // SDL subsystems are still alive. (Members otherwise destruct after this
    // function returns, i.e. AFTER SDL_Quit — which would UB.)
    m_renderer.reset();
    m_window.reset();

    SDL_Quit();
}

void SDLDevice::setWindowIcon()
{
    constexpr uint8_t winIconData []
    {
        #embed "winicon.png"
    };

    SDL_IOStream *ioStream = nullptr;
    SDL_Surface  *surfPtr  = nullptr;

    if((ioStream = SDL_IOFromConstMem(std::data(winIconData), std::size(winIconData)))){
        if((surfPtr = IMG_LoadPNG_IO(ioStream))){
            SDL_SetWindowIcon(m_window.get(), surfPtr);
        }
    }

    if(ioStream){
        SDL_CloseIO(ioStream);
    }

    if(surfPtr){
        SDL_DestroySurface(surfPtr);
    }
}

bool SDLDevice::getWindowMaximized()
{
    fflassert(m_window);
    return SDL_GetWindowFlags(m_window.get()) & SDL_WINDOW_MAXIMIZED;
}

bool SDLDevice::getWindowFullscreen()
{
    fflassert(m_window);
    return SDL_GetWindowFlags(m_window.get()) & SDL_WINDOW_FULLSCREEN;
}

void SDLDevice::flipWindowMaximized(std::optional<bool> maximized)
{
    fflassert(m_window);
    if(onlyFullscreen()){
        return;
    }

    if(getWindowMaximized()){
        if(maximized.has_value() && maximized.value()){
            return;
        }

        if(!SDL_RestoreWindow(m_window.get())){
            throw fflpanic("SDL_RestoreWindow({:p}) failed: {}", to_cvptr(m_window), SDL_GetError());
        }
    }
    else{
        if(maximized.has_value() && !maximized.value()){
            return;
        }

        if(!SDL_MaximizeWindow(m_window.get())){
            throw fflpanic("SDL_MaximizeWindow({:p}) failed: {}", to_cvptr(m_window), SDL_GetError());
        }
    }
}

void SDLDevice::flipWindowFullscreen(std::optional<bool> fullscreen)
{
    fflassert(m_window);
    if(onlyFullscreen()){
        fullscreen = true;
    }

    if(getWindowFullscreen()){
        if(fullscreen.has_value() && fullscreen.value()){
            return;
        }

        if(!SDL_SetWindowFullscreen(m_window.get(), false)){
            throw fflpanic("SDL_SetWindowFullscreen({:p}) failed: {}", to_cvptr(m_window), SDL_GetError());
        }
    }
    else{
        if(fullscreen.has_value() && !fullscreen.value()){
            return;
        }

        if(!SDL_SetWindowFullscreen(m_window.get(), true)){
            throw fflpanic("SDL_SetWindowFullscreen({:p}) failed: {}", to_cvptr(m_window), SDL_GetError());
        }
    }
}

SDL_Texture *SDLDevice::loadPNGTexture(const void *data, size_t size)
{
    fflassert(data);
    fflassert(size > 0);

    if(!m_renderer){
        return nullptr;
    }

    if(auto ioStream = SDL_IOFromConstMem(data, size)){
        return IMG_LoadTextureTyped_IO(m_renderer.get(), ioStream, true, "PNG");
    }
    return nullptr;
}

std::vector<std::pair<SDL_Texture *, int>> SDLDevice::loadPNGAnimation(const void *data, size_t size)
{
    fflassert(data);
    fflassert(size > 0);

    if(!m_renderer){
        return {};
    }

    std::vector<std::pair<SDL_Texture *, int>> res;
    if(auto ioStream = SDL_IOFromConstMem(data, size)){
        if(auto anim = IMG_LoadAPNGAnimation_IO(ioStream)){
            res.reserve(anim->count);
            for(int i = 0; i < anim->count; ++i){
                if(auto texPtr = createTextureFromSurface(anim->frames[i])){
                    res.emplace_back(texPtr, anim->delays[i]);
                }
                else{
                    for(auto &[tex, _]: res){
                        SDL_DestroyTexture(tex);
                    }
                    res.clear();
                    break;
                }
            }
            IMG_FreeAnimation(anim);
        }
        SDL_CloseIO(ioStream);
    }
    return res;
}

void SDLDevice::drawTexture(SDL_Texture *texPtr,
        int dstX, int dstY,
        int dstW, int dstH,
        int srcX, int srcY,
        int srcW, int srcH)
{
    if(texPtr){
        const SDL_FRect src {to_f(srcX), to_f(srcY), to_f(srcW), to_f(srcH)};
        const SDL_FRect dst {to_f(dstX), to_f(dstY), to_f(dstW), to_f(dstH)};

        SDL_RenderTexture(m_renderer.get(), texPtr, &src, &dst);
        if(g_clientArgParser->debugDrawTexture){
            drawRectangle(colorf::BLUE + colorf::A_SHF(128), dstX, dstY, dstW, dstH);
        }
    }
}

void SDLDevice::drawTexture(SDL_Texture *texPtr,
        int dstX, int dstY,
        int srcX, int srcY,
        int srcW, int srcH)
{
    drawTexture(texPtr, dstX, dstY, srcW, srcH, srcX, srcY, srcW, srcH);
}

void SDLDevice::drawTexture(SDL_Texture *texPtr, int dstX, int dstY)
{
    if(texPtr){
        const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
        drawTexture(texPtr, dstX, dstY, 0, 0, texW, texH);
    }
}

void SDLDevice::drawTexture(SDL_Texture *texPtr, dir8_t dir, int anchorX, int anchorY)
{
    if(texPtr){
        const auto [dstX, dstY] = [texPtr, dir, anchorX, anchorY]() -> std::tuple<int, int>
        {
            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            switch(dir){
                case DIR_UPLEFT   : return {anchorX           , anchorY           };
                case DIR_UP       : return {anchorX - texW / 2, anchorY           };
                case DIR_UPRIGHT  : return {anchorX - texW - 1, anchorY           };
                case DIR_RIGHT    : return {anchorX - texW - 1, anchorY - texH / 2};
                case DIR_DOWNRIGHT: return {anchorX - texW - 1, anchorY - texH - 1};
                case DIR_DOWN     : return {anchorX - texW / 2, anchorY - texH - 1};
                case DIR_DOWNLEFT : return {anchorX           , anchorY - texH - 1};
                case DIR_LEFT     : return {anchorX           , anchorY - texH / 2};
                default           : return {anchorX - texW / 2, anchorY - texH / 2};
            }
        }();
        drawTexture(texPtr, dstX, dstY);
    }
}

TTF_Font *SDLDevice::createTTF(const void *data, size_t size, uint8_t fontPtSize)
{
    fflassert(data);
    fflassert(size > 0);
    fflassert(fontPtSize > 0);

    if(auto ioStream = SDL_IOFromConstMem(data, size)){
        // closeio=true: TTF will close the stream when the font is closed
        return TTF_OpenFontIO(ioStream, true, to_f(fontPtSize));
    }
    return nullptr;
}

// the window setters are best effort: log and continue on failure
// SDL returns SDL_Unsupported() when the video driver has no hook for a setter, as of SDL 3.4.18:
//
//     windows, cocoa, x11, wayland: all supported
//     android                     : only resizable and fullscreen
//     uikit                       : only bordered, size and fullscreen
//     offscreen                   : only size
//
// phones always show the window fullscreen, so the unsupported ones don't matter there
static void checkWindowOp(bool ok, const char *op)
{
    if(!ok){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "%s failed: %s", op, SDL_GetError());
    }
}

void SDLDevice::createWindow()
{
    // the only window for the whole run
    // setupInitViewWindow() and setupMainWindow() reshape it, the renderer and its textures stay valid
    fflassert(!m_window);

    // hidden until setupInitViewWindow() shapes it
    // SDL_WINDOW_HIGH_PIXEL_DENSITY can't be changed after creation
    m_window.reset(SDL_CreateWindow("MIR2X-V0.1", WINDOW_INIT_W, WINDOW_INIT_H, SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if(!m_window){
        throw fflpanic("failed to create SDL window handler: {}", SDL_GetError());
    }

    m_renderer.reset(SDL_CreateRenderer(m_window.get(), nullptr));
    if(!m_renderer){
        m_window.reset();
        throw fflpanic("failed to create SDL renderer: {}", SDL_GetError());
    }

    setWindowIcon();

    if(!SDL_SetRenderDrawBlendMode(m_renderer.get(), SDL_BLENDMODE_BLEND)){
        throw fflpanic("set renderer blend mode failed: {}", SDL_GetError());
    }
}

void SDLDevice::setupInitViewWindow(int boardW, int boardH)
{
    // loading screen, InitView draws its board in the center of the window
    // PC     : small borderless window in the board size
    // android: fullscreen window, the board keeps its pixel size with margins around
    fflassert(boardW > 0, boardW, boardH);
    fflassert(boardH > 0, boardW, boardH);

    fflassert(m_window);
    fflassert(m_renderer);

    if(onlyFullscreen()){
        // window is still hidden, applied when it gets shown
        checkWindowOp(SDL_SetWindowFullscreen(m_window.get(), true), "SDL_SetWindowFullscreen");
    }
    else{
        int windowW = boardW;
        int windowH = boardH;

        if(const auto *desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())){
            windowW = std::min<int>(windowW, desktop->w);
            windowH = std::min<int>(windowH, desktop->h);
        }

        checkWindowOp(SDL_SetWindowBordered(m_window.get(), false), "SDL_SetWindowBordered");
        checkWindowOp(SDL_SetWindowResizable(m_window.get(), false), "SDL_SetWindowResizable");
        checkWindowOp(SDL_SetWindowSize(m_window.get(), windowW, windowH), "SDL_SetWindowSize");
        checkWindowOp(SDL_SetWindowPosition(m_window.get(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED), "SDL_SetWindowPosition");
    }

    checkWindowOp(SDL_ShowWindow(m_window.get()), "SDL_ShowWindow");
    checkWindowOp(SDL_RaiseWindow(m_window.get()), "SDL_RaiseWindow");

    // window operations are async on x11, wayland and macOS
    checkWindowOp(SDL_SyncWindow(m_window.get()), "SDL_SyncWindow");
    setWindowTitle("MIR2X-V0.1-LOADING");

    if(onlyFullscreen()){
        // draw in screen pixels, InitView centers the board in it
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) failed: {}", to_cvptr(m_renderer), SDL_GetError());
        }
    }
    else{
        // the window can be in a different pixel size: high pixel density, or clamped by the desktop
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), boardW, boardH, SDL_LOGICAL_PRESENTATION_LETTERBOX)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, {}, {}, SDL_LOGICAL_PRESENTATION_LETTERBOX) failed: {}", to_cvptr(m_renderer), boardW, boardH, SDL_GetError());
        }
    }

    if(!SDL_SetRenderDrawColor(m_renderer.get(), 0, 0, 0, 255)){
        throw fflpanic("set renderer draw color failed: {}", SDL_GetError());
    }
}

void SDLDevice::setupMainWindow()
{
    // reshape the loading board into the main window
    fflassert(m_window);
    fflassert(m_renderer);

    if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)){
        throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) failed: {}", to_cvptr(m_renderer), SDL_GetError());
    }

    // android: no resizable, it makes SDLActivity re-request the screen orientation
    if(!onlyFullscreen()){
        checkWindowOp(SDL_SetWindowBordered(m_window.get(), true), "SDL_SetWindowBordered");
        checkWindowOp(SDL_SetWindowResizable(m_window.get(), true), "SDL_SetWindowResizable");
        checkWindowOp(SDL_SetWindowSize(m_window.get(), WINDOW_INIT_W, WINDOW_INIT_H), "SDL_SetWindowSize");
        checkWindowOp(SDL_SetWindowMinimumSize(m_window.get(), WINDOW_MIN_LOGICAL_W, WINDOW_MIN_LOGICAL_H), "SDL_SetWindowMinimumSize");
        checkWindowOp(SDL_SetWindowPosition(m_window.get(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED), "SDL_SetWindowPosition");
    }

    if(onlyFullscreen() || (g_clientArgParser->screenMode != 0)){
        checkWindowOp(SDL_SetWindowFullscreen(m_window.get(), true), "SDL_SetWindowFullscreen");
    }

    // window operations are async on x11, wayland and macOS
    // wait for them, otherwise the first frames still see the loading board size
    checkWindowOp(SDL_SyncWindow(m_window.get()), "SDL_SyncWindow");
    setWindowTitle("MIR2X-V0.1");

    if(!SDL_SetRenderDrawColor(m_renderer.get(), 0, 0, 0, 0)){
        throw fflpanic("set renderer draw color failed: {}", SDL_GetError());
    }

    // present once in the new size, otherwise the window keeps the last loading board frame until the first process draws
    // direct3d shows that frame unscaled in the top-left corner

    clearScreen();
    present();
}

void SDLDevice::enableSystemIME(uint64_t id)
{
    fflassert(m_window);
    m_imeEnableList.insert(id);

    if(!SDL_StartTextInput(m_window.get())){
        throw fflpanic("SDL_StartTextInput failed: {}", SDL_GetError());
    }
}

void SDLDevice::disableSystemIME(uint64_t id)
{
    fflassert(m_window);
    m_imeEnableList.erase(id);

    if(m_imeEnableList.empty()){
        if(!SDL_StopTextInput(m_window.get())){
            throw fflpanic("SDL_StopTextInput failed: {}", SDL_GetError());
        }
    }
}

void SDLDevice::drawTextureEx(
        SDL_Texture *texPtr,

        int srcX, int srcY,
        int srcW, int srcH,

        int dstX, int dstY,
        int dstW, int dstH,

        int centerDstOffX,
        int centerDstOffY,

        int rotateDegree,
        SDL_FlipMode flip)
{
    if(texPtr){
        const SDL_FRect src {to_f(srcX), to_f(srcY), to_f(srcW), to_f(srcH)};
        const SDL_FRect dst {to_f(dstX), to_f(dstY), to_f(dstW), to_f(dstH)};
        const SDL_FPoint center {to_f(centerDstOffX), to_f(centerDstOffY)};
        const double angle = 1.00 * (rotateDegree % 360);
        if(!SDL_RenderTextureRotated(m_renderer.get(), texPtr, &src, &dst, angle, &center, flip)){
            throw fflpanic("SDL_RenderTextureRotated({:p}) failed: {}", to_cvptr(m_renderer), SDL_GetError());
        }

        if(g_clientArgParser->debugDrawTexture){
            const double radian = -1.0 * angle / 180.0 * mathf::pi;

            const auto fnRotatePoint = [x0 = dstX + centerDstOffX, y0 = dstY + centerDstOffY, radian](double x, double y) -> std::pair<double, double>
            {
                const double dx =  x - x0;
                const double dy = -y + y0;

                return
                {
                    x0 + (std::cos(radian) * dx - std::sin(radian) * dy),
                    y0 - (std::sin(radian) * dx + std::cos(radian) * dy),
                };
            };

            const auto rp0 = fnRotatePoint(dstX            + 0.5, dstY            + 0.5);
            const auto rp1 = fnRotatePoint(dstX + dstW - 1 + 0.5, dstY            + 0.5);
            const auto rp2 = fnRotatePoint(dstX + dstW - 1 + 0.5, dstY + dstH - 1 + 0.5);
            const auto rp3 = fnRotatePoint(dstX            + 0.5, dstY + dstH - 1 + 0.5);

            drawLinef(colorf::BLUE + colorf::A_SHF(128), rp0.first, rp0.second, rp1.first, rp1.second);
            drawLinef(colorf::BLUE + colorf::A_SHF(128), rp1.first, rp1.second, rp2.first, rp2.second);
            drawLinef(colorf::BLUE + colorf::A_SHF(128), rp2.first, rp2.second, rp3.first, rp3.second);
            drawLinef(colorf::BLUE + colorf::A_SHF(128), rp3.first, rp3.second, rp0.first, rp0.second);
        }
    }
}

SDL_Texture *SDLDevice::createRGBATexture(const uint32_t *data, size_t w, size_t h)
{
    fflassert(data);
    fflassert(w > 0);
    fflassert(h > 0);

    if(auto texPtr = SDL_CreateTexture(m_renderer.get(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h)){
        if(SDL_UpdateTexture(texPtr, nullptr, data, w * 4) && SDL_SetTextureBlendMode(texPtr, SDL_BLENDMODE_BLEND)){
            return texPtr;
        }
        SDL_DestroyTexture(texPtr);
    }
    return nullptr;
}

TTF_Font *SDLDevice::defaultTTF(uint8_t fontSize)
{
    if(auto p = m_fontList.find(fontSize); p != m_fontList.end()){
        return p->second;
    }

    // TTF_OpenFontIO with closeio=true holds onto the IO stream and re-reads font data on demand (glyph cache misses, etc.)
    // so the buffer must outlive the TTF_Font

    // A plain `constexpr` local has automatic storage duration despite the name
    // The font would point into reused stack memory and rendering would intermittently fail

    constexpr static uint8_t ttfData []
    {
        #embed "monaco.ttf"
    };

    if(auto ttfPtr = createTTF(std::data(ttfData), std::size(ttfData), fontSize); ttfPtr){
        return m_fontList[fontSize] = ttfPtr;
    }
    throw fflpanic("can't build default ttf with point: {}", fontSize);
}

SDL_Texture *SDLDevice::getCover(int r, int angle)
{
    fflassert(r > 0);
    fflassert(angle >= 0 && angle <= 360);

    const int key = r * 361 + angle; // angle takes 361 values, [0, 360]
    if(auto p = m_cover.find(key); p != m_cover.end()){
        if(p->second){
            return p->second;
        }
        throw fflpanic("invalid registered cover: r = {}, angle = {}", r, angle);
    }

    const int w = r * 2 - 1;
    const int h = r * 2 - 1;

    std::vector<uint32_t> buf(w * h);
    for(int y = 0; y < h; ++y){
        for(int x = 0; x < w; ++x){
            const int dx =  1 * (x - r + 1);
            const int dy = -1 * (y - r + 1);
            const int curr_r2 = dx * dx + dy * dy;
            const uint8_t alpha = [curr_r2, r]() -> uint8_t
            {
                if(g_clientArgParser->debugAlphaCover){
                    return 255;
                }
                return 255 - std::min<uint8_t>(255, to_dround(255.0 * curr_r2 / (r * r)));
            }();

            const auto curr_angle = [dx, dy]() -> int
            {
                if(dx == 0){
                    return (dy >= 0) ? 0 : 180;
                }
                return ((dx > 0) ? 0 : 180) + to_d(std::lround((1.0 - 2.0 * std::atan(to_df(dy) / dx) / 3.14159265358979323846) * 90.0));
            }();

            if(curr_r2 < r * r && std::clamp<int>(curr_angle, 0, 360) <= angle){
                buf[x + y * w] = colorf::RGBA(0XFF, 0XFF, 0XFF, alpha);
            }
            else{
                buf[x + y * w] = colorf::RGBA(0, 0, 0, 0);
            }
        }
    }

    if(auto texPtr = createRGBATexture(buf.data(), w, h)){
        return m_cover[key] = texPtr;
    }
    throw fflpanic("failed to create texture: r = {}, angle = {}", r, angle);
}

void SDLDevice::fillRectangle(int argX, int argY, int argW, int argH, int argRad)
{
    if(!(argW > 0 && argH > 0)){
        return;
    }

    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 b = 0;
    Uint8 a = 0;

    if(!SDL_GetRenderDrawColor(getRenderer(), &r, &g, &b, &a)){
        throw fflpanic("get renderer draw color failed: {}", SDL_GetError());
    }

    if(a == 0){
        return;
    }

    if(!roundedBoxRGBA(getRenderer(), argX, argY, argX + argW - 1, argY + argH - 1, argRad, r, g, b, a)){
        throw fflpanic("roundedRectangleRGBA() failed");
    }
}

void SDLDevice::fillRectangle(uint32_t nRGBA, int argX, int argY, int argW, int argH, int argRad)
{
    if(!(argW > 0 && argH > 0)){
        return;
    }

    if(colorf::A(nRGBA)){
        SDLDeviceHelper::EnableRenderColor enableColor(nRGBA, this);
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        fillRectangle(argX, argY, argW, argH, argRad);
    }
}

void SDLDevice::drawCircle(uint32_t color, int argX, int argY, int argRad)
{
    fflassert(argRad >= 0, argRad);
    if(colorf::A(color)){
        aacircleRGBA(m_renderer.get(), argX, argY, argRad, colorf::R(color), colorf::G(color), colorf::B(color), colorf::A(color));
    }
}

void SDLDevice::fillCircle(uint32_t color, int argX, int argY, int argRad)
{
    fflassert(argRad >= 0, argRad);
    if(colorf::A(color)){
        filledCircleRGBA(m_renderer.get(), argX, argY, argRad, colorf::R(color), colorf::G(color), colorf::B(color), colorf::A(color));
    }
}

void SDLDevice::drawTriangle(int argX1, int argY1, int argX2, int argY2, int argX3, int argY3)
{
    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 b = 0;
    Uint8 a = 0;

    if(!SDL_GetRenderDrawColor(getRenderer(), &r, &g, &b, &a)){
        throw fflpanic("get renderer draw color failed: {}", SDL_GetError());
    }

    if(a == 0){
        return;
    }

    if(!aatrigonRGBA(getRenderer(), argX1, argY1, argX2, argY2, argX3, argY3, r, g, b, a)){
        throw fflpanic("aatrigonRGBA() failed");
    }
}

void SDLDevice::drawTriangle(uint32_t argColor, int argX1, int argY1, int argX2, int argY2, int argX3, int argY3)
{
    if(colorf::A(argColor)){
        SDLDeviceHelper::EnableRenderColor enableColor(argColor, this);
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        drawTriangle(argX1, argY1, argX2, argY2, argX3, argY3);
    }
}

void SDLDevice::fillTriangle(int argX1, int argY1, int argX2, int argY2, int argX3, int argY3)
{
    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 b = 0;
    Uint8 a = 0;

    if(!SDL_GetRenderDrawColor(getRenderer(), &r, &g, &b, &a)){
        throw fflpanic("get renderer draw color failed: {}", SDL_GetError());
    }

    if(a == 0){
        return;
    }

    if(!filledTrigonRGBA(getRenderer(), argX1, argY1, argX2, argY2, argX3, argY3, r, g, b, a)){
        throw fflpanic("filledTrigonRGBA() failed");
    }
}

void SDLDevice::fillTriangle(uint32_t argColor, int argX1, int argY1, int argX2, int argY2, int argX3, int argY3)
{
    if(colorf::A(argColor)){
        SDLDeviceHelper::EnableRenderColor enableColor(argColor, this);
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        fillTriangle(argX1, argY1, argX2, argY2, argX3, argY3);
    }
}

void SDLDevice::drawRectangle(int argX, int argY, int argW, int argH, int argRad)
{
    if(argRad <= 1){
        argW++;
        argH++;
    }

    if(!(argW > 0 && argH > 0)){
        return;
    }

    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 b = 0;
    Uint8 a = 0;

    if(!SDL_GetRenderDrawColor(getRenderer(), &r, &g, &b, &a)){
        throw fflpanic("get renderer draw color failed: {}", SDL_GetError());
    }

    if(a == 0){
        return;
    }

    if(!roundedRectangleRGBA(getRenderer(), argX, argY, argX + argW - 1, argY + argH - 1, argRad, r, g, b, a)){
        throw fflpanic("roundedRectangleRGBA() failed");
    }
}

void SDLDevice::drawRectangle(uint32_t color, int argX, int argY, int argW, int argH, int argRad)
{
    if(!(argW > 0 && argH > 0)){
        return;
    }

    if(colorf::A(color)){
        SDLDeviceHelper::EnableRenderColor enableColor(color, this);
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        drawRectangle(argX, argY, argW, argH, argRad);
    }
}

void SDLDevice::drawWidthRectangle(size_t frameLineWidth, int argX, int argY, int argW, int argH)
{
    if(!frameLineWidth){
        return;
    }

    if(frameLineWidth == 1){
        drawRectangle(argX, argY, argW, argH);
        return;
    }

    // Four bands making up the frame around (argX, argY, argW, argH):
    //   top:    full width, top edge
    //   bottom: full width, bottom edge (Y = argY + argH - T)
    //   left:   thickness T, between the top and bottom bands
    //   right:  thickness T, between the top and bottom bands (X = argX + argW - T)
    fillRectangle(argX, argY,                         argW, frameLineWidth);
    fillRectangle(argX, argY + argH - frameLineWidth, argW, frameLineWidth);

    fillRectangle(argX,                         argY + frameLineWidth, frameLineWidth, argH - 2 * frameLineWidth);
    fillRectangle(argX + argW - frameLineWidth, argY + frameLineWidth, frameLineWidth, argH - 2 * frameLineWidth);
}

void SDLDevice::drawWidthRectangle(uint32_t color, size_t frameLineWidth, int argX, int argY, int argW, int argH)
{
    SDLDeviceHelper::EnableRenderColor enableColor(color, this);
    SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
    drawWidthRectangle(frameLineWidth, argX, argY, argW, argH);
}

void SDLDevice::drawHLineFading(uint32_t startColor, uint32_t endColor, int x, int y, int length)
{
    if(length){
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        for(int i = 0; i < std::abs(length); ++i){
            SDLDeviceHelper::EnableRenderColor enableColor(colorf::fadeRGBA(startColor, endColor, i * 1.0f / std::abs(length)), this);
            SDL_RenderPoint(getRenderer(), to_f(x + i * (length > 0 ? 1 : -1)), to_f(y));
        }
    }
}

void SDLDevice::drawVLineFading(uint32_t startColor, uint32_t endColor, int x, int y, int length)
{
    if(length){
        SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
        for(int i = 0; i < std::abs(length); ++i){
            SDLDeviceHelper::EnableRenderColor enableColor(colorf::fadeRGBA(startColor, endColor, i * 1.0f / std::abs(length)), this);
            SDL_RenderPoint(getRenderer(), to_f(x), to_f(y + i * (length > 0 ? 1 : -1)));
        }
    }
}

void SDLDevice::drawBoxFading(uint32_t startColor, uint32_t endColor, int x, int y, int w, int h, int start, int length)
{
    if((w == 0) || (h == 0) || (length == 0)){
        return;
    }

    SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND, this);
    if(w < 0){
        w  = -w;
        x -=  w;
    }

    if(h < 0){
        h  = -h;
        y -=  h;
    }

    const auto edgeGridCount = [w, h]() -> int
    {
        if(w == 1 && h == 1){
            return 1;
        }

        if(w == 1 || h == 1){
            return std::max<int>(w, h);
        }

        return (w + h) * 2 - 4;
    }();

    const auto fnMod = [edgeGridCount](int offset)
    {
        return ((offset % edgeGridCount) + edgeGridCount) % edgeGridCount;
    };

    if(length < 0){
        start = fnMod(start + length);
    }
    else{
        start = fnMod(start);
    }

    start = fnMod(start - length + 1);
    length = std::min<int>(std::abs(length), edgeGridCount);

    const auto endX = x + w - 1;
    const auto endY = y + h - 1;

    auto [currX, currY, currDir] = [x, y, w, h, start, endX, endY]() -> std::tuple<int, int, int>
    {
        if((w == 1) && (h == 1)){
            return {x, y, 3};
        }
        else if(w == 1){
            if(start < h){
                return {x, y + start, 3};
            }
            else{
                return {x, endY - (start - h), 1};
            }
        }
        else if(h == 1){
            if(start < w){
                return {x + start, y, 0};
            }
            else{
                return {endX - (start - w), y, 2};
            }
        }
        else if(start < h){
            return {x, y + start, 3};
        }
        else if(start < w + h - 1){
            return {x + (start - (h - 1)), endY, 0};
        }
        else if(start < w + h * 2 - 2){
            return {endX, endY - (start - (w - 1) - (h - 1)), 1};
        }
        else if(start < w * 2 + h * 2 - 3){
            return {endX - (start - (h - 1) - (w - 1) - (h - 1)), y, 2};
        }
        else{
            throw fflvalue(x, y, w, h, start);
        }
    }();

    const auto fnNextPoint = [x, y, w, h, endX, endY](int currX, int currY, int dir) -> std::tuple<int, int, int>
    {
        switch(dir){
            case 0:
                {
                    if(currX == endX){
                        if(h == 1){
                            return {currX - 1, currY, 2};
                        }
                        else{
                            return {currX, currY - 1, 1};
                        }
                    }
                    else{
                        return {currX + 1, currY, 0};
                    }
                }
            case 1:
                {
                    if(currY == y){
                        if(w == 1){
                            return {currX, currY + 1, 3};
                        }
                        else{
                            return {currX - 1, currY, 2};
                        }
                    }
                    else{
                        return {currX, currY - 1, 1};
                    }
                }
            case 2:
                {
                    if(currX == x){
                        if(h == 1){
                            return {currX + 1, currY, 0};
                        }
                        else{
                            return {currX, currY + 1, 3};
                        }
                    }
                    else{
                        return {currX - 1, currY, 2};
                    }
                }
            case 3:
                {
                    if(currY == endY){
                        if(w == 1){
                            return {currX, currY - 1, 1};
                        }
                        else{
                            return {currX + 1, currY, 0};
                        }
                    }
                    else{
                        return {currX, currY + 1, 3};
                    }
                }
            default:
                {
                    throw fflvalue(dir, currX, currY);
                }
        }
    };

    for(int i = 0; i < length; ++i){
        SDLDeviceHelper::EnableRenderColor enableColor(colorf::fadeRGBA(startColor, endColor,  1.0 - (1.0 * i / length)), this);
        SDL_RenderPoint(getRenderer(), to_f(currX), to_f(currY));
        std::tie(currX, currY, currDir) = fnNextPoint(currX, currY, currDir);
    }
}

void SDLDevice::drawString(uint32_t color, int x, int y, const char *s)
{
    if(!stringRGBA(m_renderer.get(), x, y, s, colorf::R(color), colorf::G(color), colorf::B(color), colorf::A(color))){
        throw fflpanic("failed to draw 8x8 string: {}", s);
    }
}

std::tuple<int, int> SDLDevice::getWindowSize()
{
    int w = -1;
    int h = -1;

    if(!SDL_GetWindowSizeInPixels(m_window.get(), &w, &h)){
        throw fflpanic("SDL_GetWindowSize({:p}) failed: {}", to_cvptr(m_window), SDL_GetError());
    }
    return {w, h};
}

int SDLDevice::getWindowWidth()
{
    return std::get<0>(getWindowSize());
}

int SDLDevice::getWindowHeight()
{
    return std::get<1>(getWindowSize());
}

std::tuple<int, int> SDLDevice::getWindowLogicalSize()
{
    int logicalW = 0;
    int logicalH = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;

    if(!SDL_GetRenderLogicalPresentation(m_renderer.get(), &logicalW, &logicalH, &mode)){
        throw fflpanic("SDL_GetRenderLogicalPresentation({:p}) failed: {}", to_cvptr(m_renderer), SDL_GetError());
    }

    if(mode != SDL_LOGICAL_PRESENTATION_DISABLED){
        return {logicalW, logicalH};
    }

    int winLogicalW = -1;
    int winLogicalH = -1;
    if(!SDL_GetRenderOutputSize(m_renderer.get(), &winLogicalW, &winLogicalH)){
        throw fflpanic("SDL_GetRendererOutputSize({:p}) failed: {}", to_cvptr(m_renderer), SDL_GetError());
    }

    return {winLogicalW, winLogicalH};
}

float SDLDevice::dpToLogical(float dp)
{
    // display scale is pixels per dp, i.e. the density on android, the point scale on iOS
    const auto displayScale = SDL_GetWindowDisplayScale(m_window.get());

    const auto [pixelW, pixelH] = getWindowSize();
    const auto [logicalW, logicalH] = getWindowLogicalSize();

    // logical presentation is letterboxed, same scale for both directions
    const auto pixelPerLogical = std::min<float>(to_f(pixelW) / logicalW, to_f(pixelH) / logicalH);

    if(displayScale <= 0.0f || pixelPerLogical <= 0.0f){
        return dp;
    }
    return dp * displayScale / pixelPerLogical;
}

int SDLDevice::getWindowLogicalWidth()
{
    return std::get<0>(getWindowLogicalSize());
}

int SDLDevice::getWindowLogicalHeight()
{
    return std::get<1>(getWindowLogicalSize());
}

std::optional<float> SDLDevice::clampedScale(std::optional<float> scale)
{
    if(scale.has_value()){
        fflassert(scale.value() > 0);
        if(getWindowFullscreen() || getWindowMaximized()){
            const auto [pixelW, pixelH] = getWindowSize();
            return std::min<float>(
            {
                scale.value(),
                static_cast<float>(pixelW) / SDLDevice::WINDOW_MIN_LOGICAL_W,
                static_cast<float>(pixelH) / SDLDevice::WINDOW_MIN_LOGICAL_H,
            });
        }
    }
    return scale;
}

void SDLDevice::setWindowSize(std::tuple<int, int> pixelSize)
{
    fflassert(std::get<0>(pixelSize) > 0, pixelSize);
    fflassert(std::get<1>(pixelSize) > 0, pixelSize);

    if(!SDL_SetWindowSize(m_window.get(), std::get<0>(pixelSize), std::get<1>(pixelSize))){
        throw fflpanic("SDL_SetWindowSize({:p}, {}, {}) failed: {}", to_cvptr(m_window), std::get<0>(pixelSize), std::get<1>(pixelSize), SDL_GetError());
    }
}

void SDLDevice::setWindowResizable(bool resizable)
{
    // android: resizable makes SDLActivity re-request the screen orientation, keep the window as created
    if(onlyFullscreen()){
        return;
    }

    if(!SDL_SetWindowResizable(m_window.get(), resizable)){
        throw fflpanic("SDL_SetWindowResizable({:p}, {}) failed: {}", to_cvptr(m_window), resizable, SDL_GetError());
    }
}

void SDLDevice::scaleFullscreen(std::optional<float> scale)
{
    if(!getWindowFullscreen()){
        return;
    }

    if(scale.has_value()){
        fflassert(scale.value() > 0.0f, scale);
    }

    if(scale.has_value()){
        const auto [logicalW, logicalH] = SDLDeviceHelper::fromWindowPixelSize(getWindowSize(), scale.value());
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), logicalW, logicalH, SDL_LOGICAL_PRESENTATION_LETTERBOX)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, {}, {}, SDL_LOGICAL_PRESENTATION_LETTERBOX) failed: {}", to_cvptr(m_renderer), logicalW, logicalH, SDL_GetError());
        }
    }
    else{
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) failed: {}", to_cvptr(m_renderer), SDL_GetError());
        }
    }
}

void SDLDevice::scaleMaximized(std::optional<float> scale)
{
    if(!getWindowMaximized()){
        return;
    }

    if(scale.has_value()){
        fflassert(scale.value() > 0.0f, scale);
    }

    if(scale.has_value()){
        const auto [logicalW, logicalH] = SDLDeviceHelper::fromWindowPixelSize(getWindowSize(), scale.value());
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), logicalW, logicalH, SDL_LOGICAL_PRESENTATION_LETTERBOX)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, {}, {}, SDL_LOGICAL_PRESENTATION_LETTERBOX) failed: {}", to_cvptr(m_renderer), logicalW, logicalH, SDL_GetError());
        }
    }
    else{
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) failed: {}", to_cvptr(m_renderer), SDL_GetError());
        }
    }
}

void SDLDevice::scaleWindow(std::tuple<int, int> logicalSize, std::optional<float> scale)
{
    if(getWindowMaximized() || getWindowFullscreen()){
        return;
    }

    const auto pixelSize = SDLDeviceHelper::fromWindowLogicalSize(logicalSize, scale);

    if(!SDL_SetWindowSize(m_window.get(), std::get<0>(pixelSize), std::get<1>(pixelSize))){
        throw fflpanic("SDL_SetWindowSize({:p}, {}, {}) failed: {}", to_cvptr(m_window), std::get<0>(pixelSize), std::get<1>(pixelSize), SDL_GetError());
    }

    if(scale.has_value()){
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), std::get<0>(logicalSize), std::get<1>(logicalSize), SDL_LOGICAL_PRESENTATION_LETTERBOX)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, {}, {}, SDL_LOGICAL_PRESENTATION_LETTERBOX) failed: {}", to_cvptr(m_renderer), std::get<0>(logicalSize), std::get<1>(logicalSize), SDL_GetError());
        }
    }
    else{
        if(!SDL_SetRenderLogicalPresentation(m_renderer.get(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)){
            throw fflpanic("SDL_SetRenderLogicalPresentation({:p}, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) failed: {}", to_cvptr(m_renderer), SDL_GetError());
        }
    }
}

SDL_Event &SDLDevice::scaleEvent(SDL_Event &event)
{
    if(!SDL_ConvertEventToRenderCoordinates(m_renderer.get(), &event)){
        throw fflpanic("SDL_ConvertEventToRenderCoordinates({:p}) failed: {}", to_cvptr(m_renderer), SDL_GetError());
    }
    return event;
}

std::tuple<int, int> SDLDevice::getMousePLoc()
{
    if(touchInput()){
        return
        {
            to_d(m_touchMouseX),
            to_d(m_touchMouseY),
        };
    }

    float mousePX = -1.0f;
    float mousePY = -1.0f;
    SDL_GetMouseState(&mousePX, &mousePY);

    if(!SDL_RenderCoordinatesFromWindow(m_renderer.get(), mousePX, mousePY, &mousePX, &mousePY)){
        throw fflpanic("SDL_RenderCoordinatesFromWindow({:p}, {}, {}) failed: {}", to_cvptr(m_renderer), mousePX, mousePY, SDL_GetError());
    }

    return
    {
        to_d(mousePX),
        to_d(mousePY),
    };
}

std::tuple<int, int, Uint32> SDLDevice::getMouseState()
{
    if(touchInput()){
        return
        {
            to_d(m_touchMouseX),
            to_d(m_touchMouseY),
            static_cast<Uint32>(m_touchMouseState),
        };
    }

    float mousePX = -1.0f;
    float mousePY = -1.0f;
    SDL_MouseButtonFlags mouseState = SDL_GetMouseState(&mousePX, &mousePY);

    if(!SDL_RenderCoordinatesFromWindow(m_renderer.get(), mousePX, mousePY, &mousePX, &mousePY)){
        throw fflpanic("SDL_RenderCoordinatesFromWindow({:p}, {}, {}) failed: {}", to_cvptr(m_renderer), mousePX, mousePY, SDL_GetError());
    }

    return
    {
        to_d(mousePX),
        to_d(mousePY),
        static_cast<Uint32>(mouseState),
    };
}

void SDLDevice::stopBGM()
{
    if(g_clientArgParser->disableAudio){
        return;
    }
    if(m_bgmTrack){
        MIX_StopTrack(m_bgmTrack, 0);
    }
}

void SDLDevice::setBGMVolume(float volume)
{
    if(g_clientArgParser->disableAudio){
        return;
    }
    if(m_bgmTrack){
        MIX_SetTrackGain(m_bgmTrack, mathf::bound<float>(volume, 0.0f, 1.0f));
    }
}

void SDLDevice::playBGM(MIX_Audio *music, size_t repeats)
{
    if(g_clientArgParser->disableAudio){
        return;
    }

    if(!music || !m_bgmTrack){
        return;
    }

    if(!MIX_SetTrackAudio(m_bgmTrack, music)){
        throw fflpanic("MIX_SetTrackAudio failed: {}", SDL_GetError());
    }

    // repeats == 0 in old API meant "loop forever" → -1
    // repeats == N meant "play N times" → loops = N - 1
    const int loops = (repeats == 0) ? -1 : (to_d(repeats) - 1);

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    const bool ok = MIX_PlayTrack(m_bgmTrack, props);
    SDL_DestroyProperties(props);

    if(!ok){
        throw fflpanic("failed to play music: {}", SDL_GetError());
    }
}

std::shared_ptr<SDLSoundEffectChannel> SDLDevice::playSoundEffect(std::shared_ptr<SoundEffectHandle> handle, int distance, int angle, size_t repeats)
{
    if(g_clientArgParser->disableAudio){
        return {};
    }

    if(!handle || !handle->audio){
        return {};
    }

    if(distance < 0){
        return {};
    }

    MIX_Track *pickedTrack = nullptr;
    stdf::inplace_vector<MIX_Track *, 128> idleTrackList;
    {
        // clean pending track entries
        //
        // a free track that still has a hooked SoundChannelHookState is one whose SDLSoundEffectChannel shared_ptr hasn't been destroyed yet
        // it must not be reused before that owner releases.
        //
        // Lock scope covers ALL m_trackStateList mutations too
        // So ~SDLSoundEffectChannel / halt() running concurrently can't invalidate this loop or race with the erase/try_emplace below
        // SDL_mixer calls (MIX_StopTrack etc.) stay outside the lock so the audio-thread stopped-callback can't deadlock

        const std::lock_guard<std::mutex> lockGuard(m_trackLock);
        for(auto *t : m_freeTrackList){
            if(auto p = m_trackStateList.find(t); (p != m_trackStateList.end()) && p->second.hooked){
                continue;
            }
            else if(idleTrackList.size() < idleTrackList.capacity()){
                idleTrackList.push_back(t);
            }
        }

        if(idleTrackList.empty()){
            return {};
        }

        pickedTrack = idleTrackList.back();
        m_freeTrackList.erase(pickedTrack);

        for(auto *idleTrack : idleTrackList){
            m_trackStateList.erase(idleTrack);
        }

        m_trackStateList.try_emplace(pickedTrack, SoundChannelHookState{.hooked = true, .handle = handle});
    }

    fflassert(pickedTrack);
    MIX_StopTrack(pickedTrack, 0);
    apply3DPosition(pickedTrack, std::min<int>(distance, 255), ((angle % 360) + 360) % 360);

    if(!MIX_SetTrackAudio(pickedTrack, handle->audio)){
        throw fflpanic("MIX_SetTrackAudio failed: {}", SDL_GetError());
    }

    const int loops = (repeats == 0) ? -1 : (to_d(repeats) - 1);

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    const bool ok = MIX_PlayTrack(pickedTrack, props);
    SDL_DestroyProperties(props);

    if(!ok){
        throw fflpanic("MIX_PlayTrack failed: {}", SDL_GetError());
    }

    return std::shared_ptr<SDLSoundEffectChannel>(new SDLSoundEffectChannel
    {
        this,
        pickedTrack,
    });
}

void SDLDevice::stopSoundEffect()
{
    if(g_clientArgParser->disableAudio){
        return;
    }
    // SDL2 Mix_HaltChannel(-1) only halted sound-effect channels (music was separate).
    // MIX_StopAllTracks would also halt m_bgmTrack — iterate the effect tracks instead.
    for(auto *t : m_tracks){
        MIX_StopTrack(t, 0);
    }
}

void SDLDevice::setSoundEffectVolume(float volume)
{
    if(g_clientArgParser->disableAudio){
        return;
    }

    // SDL3_mixer has no per-bus gain control (MIX_Group exists but only for
    // routing/post-mix callbacks, not volume). Per-track gain compounds with
    // master gain and is the proper way to scale a subset of tracks: applying
    // it to every SFX track in the pool leaves m_bgmTrack untouched, so BGM
    // and SFX volumes are independent.
    const float gain = mathf::bound<float>(volume, 0.0f, 1.0f);
    for(auto *t : m_tracks){
        MIX_SetTrackGain(t, gain);
    }
}

void SDLDevice::recycleSoundEffectTrack(void *userdata, MIX_Track *track)
{
    auto *self = static_cast<SDLDevice *>(userdata);
    if(g_clientArgParser->disableAudio){
        return;
    }

    // only put the track back to the free list
    // don't reset the handle here — release happens when track is next allocated

    const std::lock_guard<std::mutex> lockGuard(self->m_trackLock);
    self->m_freeTrackList.insert(track);
}

void SDLDevice::apply3DPosition(MIX_Track *track, int distance, int angle)
{
    // angle in [0, 360), 0=north (-z), 90=east (+x), 180=south (+z), 270=west (-x)
    // distance in [0, 255], 0 = at listener
    const double rad = angle * mathf::pi / 180.0;
    const float scaled = to_f(distance) / 255.0f;
    MIX_Point3D pos {
        to_f(std::sin(rad) * scaled),
        0.0f,
        to_f(-std::cos(rad) * scaled),
    };
    MIX_SetTrack3DPosition(track, &pos);
}
