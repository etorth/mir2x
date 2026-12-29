// broadcasts LAN server discovery requests and collects replies, polled from the client main loop

#pragma once
#include <array>
#include <chrono>
#include <string>
#include <vector>
#include <cstdint>
#include <asio.hpp>

class LanBrowser final
{
    public:
        struct Server
        {
            std::string hostName;
            std::string host;
            int tcpPort = 0;
            uint32_t playerCount = 0;
            uint32_t maxPlayerCount = 0;
            std::chrono::steady_clock::time_point lastSeen {};
        };

    private:
        asio::io_context m_io;
        asio::ip::udp::socket m_socket;
        asio::ip::udp::endpoint m_sender;
        std::array<uint8_t, 512> m_recvBuf {};

    private:
        std::vector<Server> m_serverList;
        std::chrono::steady_clock::time_point m_nextBroadcast {};
        bool m_active = false;

    public:
        LanBrowser();
        ~LanBrowser();

    public:
        void poll();
        const std::vector<Server> &servers() const
        {
            return m_serverList;
        }

    private:
        void sendRequests();
        void doReceive();
        void onReply(const std::string &, const std::string &, int, uint32_t, uint32_t, const asio::ip::udp::endpoint &);
};
