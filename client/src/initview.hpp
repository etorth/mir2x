// a seperate procedure to load all resource at beginning
// it shows a small board to view what's loading, the resources get loaded on a thread pool
//
// the constructor shapes the window as the board, starts the loaders and returns
// Client::startup() then calls draw() once per tick until done(), events come through processEvent()
// after loading the same window is reshaped into the main window by SDLDevice::setupMainWindow()
//
// the board and button are drawn from embedded textures, no widget can be used here: the resource databases are not loaded yet

#pragma once
#include <atomic>
#include <array>
#include <mutex>
#include <memory>
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include <SDL3/SDL.h>
#include <functional>
#include "bevent.hpp"
#include "sdldevice.hpp"
#include "threadpool.hpp"

class InitView final
{
    private:
        enum LogIVType: int
        {
            LOGIV_INFO    = 0,
            LOGIV_WARNING = 1,
            LOGIV_FATAL   = 2,
        };

        struct LogEntry
        {
            int type = 0;
            std::string log;
            SDL_Texture *texture = nullptr;
        };

    private:
        static constexpr int m_buttonX = 345;
        static constexpr int m_buttonY = 117;
        static constexpr int m_buttonW =  32;
        static constexpr int m_buttonH =  30;

    private:
        std::atomic<size_t> m_doneWeight{0};

    private:
        int m_buttonState = BEVENT_OFF;

    private:
        const uint8_t m_fontSize;

    private:
        std::vector<std::tuple<size_t, std::function<void(size_t)>>> m_taskList;

    private:
        std::mutex m_lock;
        std::vector<LogEntry> m_logSink;

    private:
        SDL_Texture *m_boardTexture  = nullptr;
        SDL_Texture *m_buttonTexture = nullptr;

    private:
        // last: the loaders use the members above, so the pool is destroyed (joined) first
        threadPool::abortedTag m_hasError;
        std::unique_ptr<threadPool> m_taskPool;

    public:
        InitView(uint8_t);

    public:
        ~InitView();

    public:
        void draw();
        void processEvent(const SDL_Event &);

    public:
        bool done() const
        {
            return donePercent() >= 100;
        }

        void checkError() const
        {
            m_hasError.checkError();
        }

        void finish()
        {
            m_taskPool->finish();
            m_hasError.checkError();
        }

    private:
        void addIVLog(int, const char *, ...);

    private:
        int donePercent() const
        {
            size_t taskWeightSum = 0;
            for(const auto &[weight, task]: m_taskList){
                fflassert(weight);
                taskWeightSum += weight;
            }
            return to_d(std::lround(to_f(m_doneWeight.load()) * 100.0 / taskWeightSum));
        }

    private:
        template<typename T> void loadDB(size_t taskWeight, T *dbPtr, const std::string &resPath, const std::string &dbPath)
        {
            fflassert(taskWeight);
            fflassert(dbPtr);

            fflassert(str_haschar(resPath));
            fflassert(str_haschar(dbPath));

            const auto fullPath = std::filesystem::path(resPath) / dbPath;
            const auto fileName = fullPath.filename().string();

            addIVLog(LOGIV_INFO, "[%03d%%]Loading %s", donePercent(), to_cstr(fileName));
            try{
                dbPtr->load(fullPath.string().c_str());
            }
            catch(const std::exception &e){
                addIVLog(LOGIV_WARNING, "[%03d%%]Loading %s failed: %s", donePercent(), to_cstr(fileName), str_haschar(e.what()) ? e.what() : "unknown error");
                throw;
            }
            catch(...){
                addIVLog(LOGIV_WARNING, "[%03d%%]Loading %s failed: unknown error", donePercent(), to_cstr(fileName));
                throw;
            }

            m_doneWeight += taskWeight;
            addIVLog(LOGIV_INFO, "[%03d%%]Loading %s done", donePercent(), to_cstr(fileName));
        }
};
