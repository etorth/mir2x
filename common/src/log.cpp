#include <ctime>
#include <memory>
#include <string>
#include <iostream>
#include <filesystem>
#include <unistd.h> // getpid(), libstdc++ pulls it in indirectly but libc++ doesn't
#include "platform.hpp"

#if MIR2X_PLATFORM_ANDROID
#include <spdlog/sinks/android_sink.h>
#else
#include <spdlog/sinks/basic_file_sink.h>
#endif

#include "log.hpp"

Log::Log(const char *logArg0, [[maybe_unused]] const char *logDir) // no file on Android
{
#if MIR2X_PLATFORM_ANDROID
    m_logger = std::make_shared<spdlog::logger>(logArg0, std::make_shared<spdlog::sinks::android_sink_mt>(logArg0));
    m_logger->set_pattern("[%s->%!:%#] %v"); // logcat has its own timestamp and level
    m_logFileName = std::string("logcat, tag ") + logArg0;
#else
    char timeBuf[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(timeBuf, sizeof(timeBuf), "%Y%m%d-%H%M%S", std::localtime(&now)); // not thread safe, Log is created before other threads start

    auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((std::filesystem::path(logDir) / (std::string(logArg0) + "-" + timeBuf + ".log")).string());
    m_logFileName = sink->filename();

    m_logger = std::make_shared<spdlog::logger>(logArg0, std::move(sink));
    m_logger->set_pattern("%Y/%m/%d %H:%M:%S.%f %-8l [%s->%!:%#] %v");
#endif

    m_logger->set_level(spdlog::level::debug); // LOGTYPE_TRACE logs at debug level
    m_logger->flush_on(spdlog::level::trace);  // write every line through, nothing is lost if the process dies right after

    std::cout << "* This is the initialization of Log functionality, pid " << getpid() << std::endl;
    std::cout << "* For info/debug/warning/fatal messages"                             << std::endl;
    std::cout << "* Log file: [" << m_logFileName << "]"                               << std::endl;
    std::cout << "* Log functionality established"                                     << std::endl;
    std::cout << "* All messges will be redirected to the log after this line"         << std::endl;
}
