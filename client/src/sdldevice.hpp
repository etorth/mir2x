#pragma once
#include <array>
#include <memory>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_gfxPrimitives.h>
#include "totype.hpp"
#include "platform.hpp"
#include "protocoldef.hpp"
#include "fflerror.hpp"
#include "fpsmonitor.hpp"
#include "soundeffecthandle.hpp"

#if (MIR2X_PLATFORM_ANDROID !=  defined(SDL_PLATFORM_ANDROID)) \
 || (MIR2X_PLATFORM_IOS     !=  defined(SDL_PLATFORM_IOS    )) \
 || (MIR2X_PLATFORM_MACOS   !=  defined(SDL_PLATFORM_MACOS  )) \
 || (MIR2X_PLATFORM_WINDOWS !=  defined(SDL_PLATFORM_WINDOWS)) \
 || (MIR2X_PLATFORM_LINUX   != (defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)))
#error "platform.hpp disagrees with sdl platform detection"
#endif

class SDLDevice;
namespace SDLDeviceHelper
{
    class EnableRenderColor final
    {
        private:
            SDLDevice *m_device;

        private:
            Uint8 m_r;
            Uint8 m_g;
            Uint8 m_b;
            Uint8 m_a;

        public:
            /* ctor */  EnableRenderColor(uint32_t, SDLDevice * = nullptr);
            /* dtor */ ~EnableRenderColor();
    };

    struct EnableRenderBlendMode
    {
        private:
            SDLDevice *m_device;

        private:
            SDL_BlendMode m_blendMode;

        public:
            /* ctor */  EnableRenderBlendMode(SDL_BlendMode, SDLDevice * = nullptr);
            /* dtor */ ~EnableRenderBlendMode();
    };

    struct EnableRenderCropRectangle
    {
        private:
            SDLDevice *m_device;

        private:
            const bool m_clipped;

        private:
            SDL_Rect m_rect;

        public:
            /* ctor */  EnableRenderCropRectangle(int, int, int, int, SDLDevice * = nullptr);
            /* dtor */ ~EnableRenderCropRectangle();
    };

    class RenderNewFrame final
    {
        private:
            SDLDevice *m_device;

        public:
            /* ctor */  RenderNewFrame(SDLDevice * = nullptr);
            /* dtor */ ~RenderNewFrame();
    };

    class EnableTextureBlendMode final
    {
        private:
            SDL_BlendMode m_blendMode;

        private:
            SDL_Texture *m_texPtr;

        public:
            /* ctor */  EnableTextureBlendMode(SDL_Texture *, SDL_BlendMode);
            /* dtor */ ~EnableTextureBlendMode();
    };

    class EnableTextureModColor final
    {
        private:
            Uint8 m_r;
            Uint8 m_g;
            Uint8 m_b;
            Uint8 m_a;

        private:
            SDL_Texture *m_texPtr;

        public:
            /* ctor */  EnableTextureModColor(SDL_Texture *, uint32_t);
            /* dtor */ ~EnableTextureModColor();
    };

    class EnableRenderTarget final
    {
        private:
            SDLDevice *m_device;

        private:
            SDL_Texture *m_target;

        public:
            /* ctor */  EnableRenderTarget(SDL_Texture *, SDLDevice * = nullptr);
            /* dtor */ ~EnableRenderTarget();
    };

    int getPlatformIME(int);
    char getKeyChar(const SDL_Event &, bool);
    std::optional<std::tuple<int, int>> getEventPLoc(const SDL_Event &);

    std::tuple<int, int> getTextureSize  (const SDL_Texture *);
    int                  getTextureWidth (const SDL_Texture *, std::optional<int> = std::nullopt);
    int                  getTextureHeight(const SDL_Texture *, std::optional<int> = std::nullopt);

    std::tuple<int, int> fromWindowPixelSize  (std::tuple<int, int>, std::optional<float>);
    std::tuple<int, int> fromWindowLogicalSize(std::tuple<int, int>, std::optional<float>);
}

class SDLDevice;
class SDLSoundEffectChannel // controller of sound effect and the track playing it
{
    private:
        friend class SDLDevice;

    private:
        SDLDevice *m_sdlDevice;

    private:
        MIX_Track *m_track;       // nullptr after halt(); owned by m_sdlDevice's track pool

    private:
        SDLSoundEffectChannel(SDLDevice *, MIX_Track *);

    private:
        SDLSoundEffectChannel              (      SDLSoundEffectChannel &&) = delete;
        SDLSoundEffectChannel              (const SDLSoundEffectChannel  &) = delete;
        SDLSoundEffectChannel & operator = (      SDLSoundEffectChannel &&) = delete;
        SDLSoundEffectChannel & operator = (const SDLSoundEffectChannel  &) = delete;

    public:
        virtual ~SDLSoundEffectChannel();

    public:
        // returns true if this->halt() get called
        // track may have stopped before this->halt() because of finished playing or errors
        bool halted() const
        {
            return m_track == nullptr;
        }

    public:
        void halt();
        void pause();
        void resume();
        void setPosition(int, int);
};

class SDLDevice final
{
    public:
        constexpr static int WINDOW_INIT_W = 800;
        constexpr static int WINDOW_INIT_H = 600;

        constexpr static int WINDOW_MIN_LOGICAL_W = 600; // .75 ratio
        constexpr static int WINDOW_MIN_LOGICAL_H = 450; //

    private:
        friend class SDLSoundEffectChannel;

    private:
        struct SoundChannelHookState
        {
            bool hooked = false;
            std::shared_ptr<SoundEffectHandle> handle {};
        };

    private:
        const size_t m_trackCount = 128;

    private:
        // Declaration order matters: SDL requires the renderer be destroyed before its owning window
        // So m_renderer must be declared AFTER m_window
        std::unique_ptr<SDL_Window,   void(*)(SDL_Window   *)> m_window   {nullptr, SDL_DestroyWindow  };
        std::unique_ptr<SDL_Renderer, void(*)(SDL_Renderer *)> m_renderer {nullptr, SDL_DestroyRenderer};

    private:
       FPSMonitor m_fpsMonitor;

    private:
       std::unordered_map<int, SDL_Texture *> m_cover;

    private:
       std::unordered_map<uint8_t, TTF_Font *> m_fontList;

    private:
       std::unordered_set<uint64_t> m_imeEnableList;

    private:
       MIX_Mixer *m_mixer = nullptr;
       MIX_Track *m_bgmTrack = nullptr;
       std::vector<MIX_Track *> m_tracks;          // all sound-effect tracks, owned here

    private:
       // single lock guarding BOTH m_freeTrackList and m_trackStateList
       // recycleSoundEffectTrack (audio thread) inserts into m_freeTrackList
       // ~SDLSoundEffectChannel / halt() / playSoundEffect mutate both maps from the caller thread
       // currently only main thread today, but shared_ptr semantics mean the dtor could run from any thread if refs escape
       std::mutex m_trackLock;
       std::unordered_set<MIX_Track *> m_freeTrackList;
       std::unordered_map<MIX_Track *, SoundChannelHookState> m_trackStateList;

    public:
       /* ctor */  SDLDevice();
       /* dtor */ ~SDLDevice();

    public:
       SDL_Texture *loadPNGTexture(const void *, size_t);

    public:
       std::vector<std::pair<SDL_Texture *, int>> loadPNGAnimation(const void *, size_t);

    public:
       void setWindowIcon();

    public:
       bool getWindowMaximized();
       bool getWindowFullscreen();
       void flipWindowMaximized(std::optional<bool> = std::nullopt);
       void flipWindowFullscreen(std::optional<bool> = std::nullopt);

    public:
       void drawTexture(SDL_Texture *, dir8_t, int, int);

    public:
       void drawTexture(SDL_Texture *, int, int);
       void drawTexture(SDL_Texture *, int, int, int, int, int, int);
       void drawTexture(SDL_Texture *, int, int, int, int, int, int, int, int);

    public:
       void drawTextureEx(SDL_Texture *,
               int, int,
               int, int, // src region

               int, int,
               int, int, // dst region

               int, // center x on dst
               int, // center y on dst

               int, // rotate in 360-degree on dst
               SDL_FlipMode = SDL_FLIP_NONE);

    public:
       void present()
       {
           SDL_RenderPresent(m_renderer.get());
       }

       void setWindowTitle(const char *szUTF8Title)
       {
           SDL_SetWindowTitle(m_window.get(), (szUTF8Title) ? szUTF8Title : "");
       }

       void hideWindow()
       {
           SDL_HideWindow(m_window.get());
           SDL_SyncWindow(m_window.get()); // hidden now, not at the next event pump
       }

       void clearScreen()
       {
           setColor(0, 0, 0, 0);
           SDL_RenderClear(m_renderer.get());
       }

       void drawLine(int argX0, int argY0, int argX1, int argY1)
       {
           SDL_RenderLine(m_renderer.get(), to_f(argX0), to_f(argY0), to_f(argX1), to_f(argY1));
       }

       void drawLine(uint32_t color, int argX0, int argY0, int argX1, int argY1)
       {
           SDLDeviceHelper::EnableRenderColor enableColor(color, this);
           drawLine(argX0, argY0, argX1, argY1);
       }

       void drawCross(uint32_t color, int x, int y, size_t r)
       {
           SDLDeviceHelper::EnableRenderColor enableColor(color, this);
           drawLine(x - to_d(r), y, x + to_d(r), y);
           drawLine(x, y - to_d(r), x, y + to_d(r));
       }

       void drawLinef(float argX0, float argY0, float argX1, float argY1)
       {
           SDL_RenderLine(m_renderer.get(), argX0, argY0, argX1, argY1);
       }

       void drawLinef(uint32_t color, float argX0, float argY0, float argX1, float argY1)
       {
           SDLDeviceHelper::EnableRenderColor enableColor(color, this);
           SDL_RenderLine(m_renderer.get(), argX0, argY0, argX1, argY1);
       }

       void drawCrossf(uint32_t color, float x, float y, float r)
       {
           SDLDeviceHelper::EnableRenderColor enableColor(color, this);
           SDL_RenderLine(m_renderer.get(), x - r, y, x + r, y);
           SDL_RenderLine(m_renderer.get(), x, y - r, x, y + r);
       }

       void setColor(uint8_t nR, uint8_t nG, uint8_t nB, uint8_t nA)
       {
           SDL_SetRenderDrawColor(m_renderer.get(), nR, nG, nB, nA);
       }

       void drawPixel(int argX, int argY)
       {
           SDL_RenderPoint(m_renderer.get(), to_f(argX), to_f(argY));
       }

    public:
       void drawTriangle(          int, int, int, int, int, int);
       void drawTriangle(uint32_t, int, int, int, int, int, int);

       void fillTriangle(          int, int, int, int, int, int);
       void fillTriangle(uint32_t, int, int, int, int, int, int);

    public:
       void drawRectangle(          int, int, int, int, int = 0);
       void drawRectangle(uint32_t, int, int, int, int, int = 0);

       void fillRectangle(          int, int, int, int, int = 0);
       void fillRectangle(uint32_t, int, int, int, int, int = 0);

    public:
       void drawCircle(uint32_t, int, int, int);
       void fillCircle(uint32_t, int, int, int);

    public:
       void drawWidthRectangle(          size_t, int, int, int, int);
       void drawWidthRectangle(uint32_t, size_t, int, int, int, int);

    public:
       void drawHLineFading(uint32_t, uint32_t, int, int, int);
       void drawVLineFading(uint32_t, uint32_t, int, int, int);

    public:
       void drawBoxFading(uint32_t, uint32_t, int, int, int, int, int, int);

    public:
       SDL_Renderer *getRenderer()
       {
           return m_renderer.get();
       }

    public:
       MIX_Mixer *getMixer()
       {
           return m_mixer;
       }

    public:
       SDL_Texture *createTextureFromSurface(SDL_Surface * surfPtr)
       {
           return surfPtr ? SDL_CreateTextureFromSurface(m_renderer.get(), surfPtr) : nullptr;
       }

    public:
       TTF_Font *createTTF(const void *, size_t, uint8_t);

    public:
       static bool onlyFullscreen()
       {
           // android and iOS don't support SDL_SetWindowSize() and SDL_MaximizeWindow()
           // keep the window always fullscreen there, then resolution and scale only change the render logical presentation
           return MIR2X_PLATFORM_MOBILE;
       }

       static bool touchInput()
       {
           // android and iOS have no mouse, fingers go through TouchRouter
           // it converts one finger to mouse events and leaves the others to the virtual joystick
           return MIR2X_PLATFORM_MOBILE;
       }

    private:
       // mouse events made by TouchRouter don't change SDL_GetMouseState()
       // keep their state here, in render coordinates

       float m_touchMouseX = -1.0f;
       float m_touchMouseY = -1.0f;
       SDL_MouseButtonFlags m_touchMouseState = 0;

    public:
       void setTouchMouseState(float x, float y, SDL_MouseButtonFlags state)
       {
           m_touchMouseX = x;
           m_touchMouseY = y;
           m_touchMouseState = state;
       }

    public:
       void createWindow();
       void setupInitViewWindow(int, int);
       void setupMainWindow();

    public:
       void  enableSystemIME(uint64_t);
       void disableSystemIME(uint64_t);

    public:
       SDL_Texture *createTargetTexture(size_t, size_t);
       SDL_Texture *createRGBATexture(const uint32_t *, size_t, size_t);

    public:
       void destroyTexture(SDL_Texture *);

    public:
       TTF_Font *defaultTTF(uint8_t);

    public:
       void updateFPS()
       {
           m_fpsMonitor.update();
       }

       size_t getFPS() const
       {
           return m_fpsMonitor.fps();
       }

    public:
       std::optional<float> clampedScale(std::optional<float>);

       void setWindowSize(std::tuple<int, int>);
       void setWindowResizable(bool);

       std::tuple<int, int> getWindowSize();
       std::tuple<int, int> getWindowLogicalSize();

       float dpToLogical(float); // dp is the physical size android uses for touch, about 1/160 inch

       int getWindowWidth();
       int getWindowHeight();
       int getWindowLogicalWidth();
       int getWindowLogicalHeight();

       void scaleWindow(std::tuple<int, int>, std::optional<float>);
       void scaleMaximized(std::optional<float>);
       void scaleFullscreen(std::optional<float>);
       SDL_Event &scaleEvent(SDL_Event &);

    public:
       SDL_Texture *getCover(int, int); // diameter = 2 * r - 1, r >= 1

    public:
       void drawString(uint32_t, int, int, const char *);

    public:
       std::tuple<int, int> getMousePLoc();
       std::tuple<int, int, Uint32> getMouseState();

    public:
       void stopBGM();
       void setBGMVolume(float); // by initial max volume
       void playBGM(MIX_Audio *, size_t repeats = 0); // by default repeats forever

    public:
       size_t channelCount() const
       {
           return m_trackCount;
       }

       // repeats : 0 : plays forever
       //           N : repeat N times
       //
       // distance:    0 : overlaps with listener
       //            255 : far enough but may not be competely silent
       //          > 255 : culled, will not play
       //
       // angle:   0 : north
       //         90 : east
       //        180 : south
       //        270 : west
       //
       // return   empty : no track allocated for playing
       //      non-empty : playing track, track can not get reused before halt() or dtor() called
       std::shared_ptr<SDLSoundEffectChannel> playSoundEffect(std::shared_ptr<SoundEffectHandle>, int distance = 0, int angle = 0, size_t repeats = 1);
       void stopSoundEffect();
       void setSoundEffectVolume(float);

    private:
       static void recycleSoundEffectTrack(void *userdata, MIX_Track *track);
       static void apply3DPosition(MIX_Track *track, int distance, int angle);
};
