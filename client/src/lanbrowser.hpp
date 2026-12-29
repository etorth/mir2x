// broadcasts LAN server discovery requests and collects replies
// polled from the client main loop

#pragma once
#include <array>
#include <string>
#include <vector>
#include <cstdint>
#include <asio.hpp>
#include "sysconst.hpp"
#include "serdesmsg.hpp"

class LanBrowser final
{
    public:
        struct Server
        {
            SDLanDiscoveryReply reply;
            uint64_t lastSeen = 0;
        };

    private:
        constexpr static size_t RECV_BUFSIZE = sizeof(SYS_LANDISCOVERYMAGIC) + sizeof(uint8_t) + SYS_LANDISCOVERYBUFSIZE;

    private:
        asio::io_context m_io;
        asio::ip::udp::socket m_socket;
        asio::ip::udp::endpoint m_sender;
        std::array<uint8_t, RECV_BUFSIZE> m_recvBuf {};

    private:
        std::vector<Server> m_serverList;
        uint64_t m_nextBroadcast = 0;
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
        void onReply(SDLanDiscoveryReply, const asio::ip::udp::endpoint &);
};
