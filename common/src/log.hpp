#pragma once
#include <tuple>
#include <memory>
#include <string>
#include <exception>
#include <spdlog/logger.h>

#include "strf.hpp"
#include "logprof.hpp"
#include "fflerror.hpp"
#include "platform.hpp"

#if MIR2X_PLATFORM_WINDOWS
#define LOG_PATH "./"
#else
#define LOG_PATH "/tmp/"
#endif

#define MIR2X_VERSION_STRING "mir2x-v0.1"

#ifdef MIR2X_VERSION_STRING
#define LOG_ARGV0 MIR2X_VERSION_STRING
#else
#define LOG_ARGV0 "mir2x"
#endif

class Log final
{
    public:
        enum LogType: int
        {
            LOGTYPEV_INFO    = 0,
            LOGTYPEV_WARNING = 1,
            LOGTYPEV_FATAL   = 2,
            LOGTYPEV_TRACE   = 3,
        };

    public:
        using LogTypeLoc = std::tuple<LogType, const char *, int, const char *>;

    private:
        std::shared_ptr<spdlog::logger> m_logger;

    private:
        std::string m_logFileName;

    public:
        // writes to <logDir>/<logArg0>-<start time>.log, spdlog creates logDir if missing
        // writes to logcat with tag logArg0 on Android, logDir not used
        Log(const char *logArg0 = LOG_ARGV0, const char *logDir = LOG_PATH);

    public:
        ~Log() = default;

    public:
        const char *logFileName() const
        {
            return m_logFileName.c_str();
        }

    private:
        static spdlog::level::level_enum getLevel(int type)
        {
            switch(type){
                case LOGTYPEV_INFO   : return spdlog::level::info;
                case LOGTYPEV_WARNING: return spdlog::level::warn;
                case LOGTYPEV_FATAL  : return spdlog::level::critical;
                case LOGTYPEV_TRACE  : return spdlog::level::debug; // message only goes to log file, not to console or gui
                default              : throw fflpanic("invalid log type: {}", type);
            }
        }

    public:
        void addLog(const LogTypeLoc &typeLoc, const char *format, ...) STR_PRINTF_CHECK_FORMAT(3)
        {
            std::string logLine;
            str_format(format, logLine);
            m_logger->log(spdlog::source_loc(std::get<1>(typeLoc), std::get<2>(typeLoc), std::get<3>(typeLoc)), getLevel(std::get<0>(typeLoc)), logLine);
        }

        [[noreturn]] void addFatal(const char *format, ...) STR_PRINTF_CHECK_FORMAT(2)
        {
            std::string logLine;
            str_format(format, logLine);
            m_logger->log(spdlog::source_loc(__FILE__, __LINE__, __PRETTY_FUNCTION__), spdlog::level::critical, logLine); // TODO
            std::terminate();
        }
};

#define LOGTYPE_INFO    {Log::LOGTYPEV_INFO   , __FILE__, __LINE__, __PRETTY_FUNCTION__}
#define LOGTYPE_WARNING {Log::LOGTYPEV_WARNING, __FILE__, __LINE__, __PRETTY_FUNCTION__}
#define LOGTYPE_FATAL   {Log::LOGTYPEV_FATAL  , __FILE__, __LINE__, __PRETTY_FUNCTION__}
#define LOGTYPE_TRACE   {Log::LOGTYPEV_TRACE  , __FILE__, __LINE__, __PRETTY_FUNCTION__}
