#include <algorithm>
#include <memory>
#include <utility>
#include "log.hpp"
#include "sysconst.hpp"
#include "landiscovery.hpp"
#include "lanbrowser.hpp"

extern Log *g_mir2xLog;

LanBrowser::LanBrowser()
    : m_io()
    , m_socket(m_io)
{
    try{
        m_socket.open(asio::ip::udp::v4());
        m_socket.set_option(asio::socket_base::broadcast(true));
        m_socket.bind(asio::ip::udp::endpoint(asio::ip::udp::v4(), 0));
        m_active = true;
    }
    catch(const std::exception &e){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "LAN discovery unavailable: %s", e.what());
        return;
    }

    doReceive();
    sendRequests();
    m_nextBroadcast = std::chrono::steady_clock::now() + std::chrono::seconds(1);
}

LanBrowser::~LanBrowser()
{
    m_io.stop();
    asio::error_code ec;
    m_socket.close(ec);
}

void LanBrowser::poll()
{
    if(!m_active){
        return;
    }

    m_io.poll();

    const auto now = std::chrono::steady_clock::now();
    if(now >= m_nextBroadcast){
        sendRequests();
        m_nextBroadcast = now + std::chrono::seconds(1);
    }

    std::erase_if(m_serverList, [now](const Server &server)
    {
        return now - server.lastSeen > std::chrono::seconds(5);
    });
}

void LanBrowser::sendRequests()
{
    const auto request = landiscovery::encodeRequest();
    const asio::ip::address_v4 destinationList[]
    {
        asio::ip::address_v4::broadcast(),
        asio::ip::address_v4::loopback(),
    };

    for(const int port: SYS_UDPPORTS){
        for(const auto &address: destinationList){
            auto bufPtr = std::make_shared<std::vector<uint8_t>>(request);
            asio::ip::udp::endpoint endpoint(address, static_cast<asio::ip::port_type>(port));
            m_socket.async_send_to(asio::buffer(*bufPtr), endpoint, [bufPtr](std::error_code, size_t)
            {
            });
        }
    }
}

void LanBrowser::doReceive()
{
    m_socket.async_receive_from(asio::buffer(m_recvBuf), m_sender, [this](std::error_code ec, size_t recvSize)
    {
        if(ec){
            if(ec == asio::error::operation_aborted || ec == asio::error::bad_descriptor){
                return;
            }

            g_mir2xLog->addLog(LOGTYPE_WARNING, "LAN discovery receive error: %s", ec.message().c_str());
            doReceive();
            return;
        }

        if(const auto reply = landiscovery::decodeReply(m_recvBuf.data(), recvSize)){
            std::string host = reply->ip;
            if(host.empty() || host == "0.0.0.0" || host == "::"){
                host = m_sender.address().to_string();
            }
            onReply(reply->hostName, host, reply->tcpPort, reply->playerCount, reply->maxPlayerCount, m_sender);
        }

        doReceive();
    });
}

void LanBrowser::onReply(const std::string &hostName, const std::string &host, int tcpPort, uint32_t playerCount, uint32_t maxPlayerCount, const asio::ip::udp::endpoint &sender)
{
    if(tcpPort <= 0 || tcpPort > 65535){
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto displayName = hostName.empty() ? (host.empty() ? sender.address().to_string() : host) : hostName;

    for(auto &server: m_serverList){
        if(server.host == host && server.tcpPort == tcpPort){
            server.hostName = displayName;
            server.playerCount = playerCount;
            server.maxPlayerCount = maxPlayerCount;
            server.lastSeen = now;
            return;
        }
    }

    m_serverList.push_back(Server
    {
        .hostName = displayName,
        .host = host,
        .tcpPort = tcpPort,
        .playerCount = playerCount,
        .maxPlayerCount = maxPlayerCount,
        .lastSeen = now,
    });

    std::sort(m_serverList.begin(), m_serverList.end(), [](const Server &lhs, const Server &rhs)
    {
        if(lhs.hostName != rhs.hostName){
            return lhs.hostName < rhs.hostName;
        }
        if(lhs.host != rhs.host){
            return lhs.host < rhs.host;
        }
        return lhs.tcpPort < rhs.tcpPort;
    });
}
