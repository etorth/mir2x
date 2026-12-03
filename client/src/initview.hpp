#pragma once
#include <atomic>
#include <array>
#include <mutex>
#include <memory>
#include <vector>
#include <tuple>
#include <string>
#include <cstdint>
#include <cstddef>
#include <SDL3/SDL.h>
#include <functional>
#include "zsdb.hpp"
#include "bevent.hpp"
#include "platform.hpp"
#include "sdldevice.hpp"
#include "threadpool.hpp"

#if MIR2X_PLATFORM_ANDROID
#include "zsdbsdlreader.hpp"
#endif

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
        static constexpr int m_boardW = 388;
        static constexpr int m_boardH = 160;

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
        std::tuple<int, int> boardOffset() const;
        bool inButton(float, float) const;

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
#if MIR2X_PLATFORM_ANDROID
                dbPtr->load(std::make_unique<ZSDBSDLReader>(fullPath.string().c_str()));
#else
                dbPtr->load(std::make_unique<ZSDBFileReader>(fullPath.string().c_str()));
#endif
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
