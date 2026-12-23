#pragma once
#include <mutex>
#include <string>
#include <utility>
#include "server.hpp"

extern std::unique_ptr<Server> g_server;

// the master's config, filled from the command line, see ServerArgParser::MasterOnlyConfig
// the GUI's configure window can change it while the server runs
struct ServerConfig
{
    std::string mapPath;
    std::string scriptPath;
    std::string password; // key of the NPC dialog encryption, see NPChar::AESHelper

    int maxPlayerCount = 0;
    int clientPort = 0;
    int slavePort = 0;

    double experienceRate = 0.0;
    double dropRate = 0.0;
    double goldRate = 0.0;
};

// g_server->configHolder, read from many threads, the configure window writes it
class ServerConfigHolder final
{
    private:
        mutable std::mutex m_lock;
        ServerConfig m_config;

    public:
        explicit ServerConfigHolder(ServerConfig config)
            : m_config(std::move(config))
        {}

    public:
        ServerConfig get() const
        {
            const std::lock_guard<std::mutex> lockGuard(m_lock);
            return m_config;
        }

        void set(ServerConfig config)
        {
            const std::lock_guard<std::mutex> lockGuard(m_lock);
            m_config = std::move(config);
        }
};
