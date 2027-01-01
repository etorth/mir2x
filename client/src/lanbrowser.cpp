#include <algorithm>
#include <cstring>
#include <string>
#include <memory>
#include <utility>
#include "log.hpp"
#include "ipf.hpp"
#include "cerealf.hpp"
#include "sysconst.hpp"
#include "raiitimer.hpp"
#include "serdesmsg.hpp"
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
    catch(...){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "LAN discovery unavailable: unknown error");
        return;
    }

    doReceive();
    sendRequests();
    m_nextBroadcast = hres_tstamp().to_sec() + 1;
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

    const auto now = hres_tstamp().to_sec();
    if(now >= m_nextBroadcast){
        sendRequests();
        m_nextBroadcast = now + 1;
    }

    std::erase_if(m_serverList, [now](const ServerReply &server)
    {
        return now > server.lastSeen && now - server.lastSeen > 5;
    });
}

void LanBrowser::sendRequests()
{
    std::vector<asio::ip::address_v4> destinationList
    {
        asio::ip::address_v4::broadcast(),
        asio::ip::address_v4::loopback(),
    };

    // limited broadcast 255.255.255.255 may leave through only one adapter on a multi-homed host
    // also probe each interface's subnet broadcast, e.g. 192.168.31.255

    for(const auto &broadcastIP: ipf::getBroadcastIPs()){
        asio::error_code ec;
        const auto address = asio::ip::make_address_v4(broadcastIP, ec);
        if(ec){
            continue;
        }

        if(std::find(destinationList.begin(), destinationList.end(), address) == destinationList.end()){
            destinationList.push_back(address);
        }
    }

    for(const int port: SYS_UDPPORTS){
        for(const auto &address: destinationList){
            asio::ip::udp::endpoint endpoint(address, static_cast<asio::ip::port_type>(port));
            m_socket.async_send_to(asio::buffer(SYS_LANDISCOVERYMAGIC, sizeof(SYS_LANDISCOVERYMAGIC)), endpoint, [](std::error_code, size_t)
            {
                // ignore send error
                // don't care if the broadcast fails, just try again next time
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

            // windows only
            // a request reached a port no server listens on, happens in every round
            if(ec != asio::error::connection_refused && ec != asio::error::connection_reset){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "LAN discovery receive error: %s", ec.message().c_str());
            }

            doReceive();
            return;
        }

        if(auto replyOpt = decodeRecvBuf(m_recvBuf.data(), recvSize); replyOpt.has_value()){
            onReply(std::move(replyOpt.value()), m_sender);
        }

        doReceive();
    });
}

void LanBrowser::onReply(SDLanDiscoveryReply reply, const asio::ip::udp::endpoint &sender)
{
    if(reply.port == 0){
        return;
    }

    if(reply.ip.empty() || reply.ip == "0.0.0.0" || reply.ip == "::"){
        reply.ip = sender.address().to_string();
    }

    const auto now = hres_tstamp().to_sec();
    for(auto &server: m_serverList){
        if(server.reply.ip == reply.ip && server.reply.port == reply.port){
            server.reply = std::move(reply);
            server.lastSeen = now;
            return;
        }
    }

    m_serverList.push_back(ServerReply
    {
        .reply = std::move(reply),
        .lastSeen = now,
    });

    std::sort(m_serverList.begin(), m_serverList.end(), [](const ServerReply &lhs, const ServerReply &rhs)
    {
        if(lhs.reply.hostName != rhs.reply.hostName){
            return lhs.reply.hostName < rhs.reply.hostName;
        }
        if(lhs.reply.ip != rhs.reply.ip){
            return lhs.reply.ip < rhs.reply.ip;
        }
        return lhs.reply.port < rhs.reply.port;
    });
}

std::optional<SDLanDiscoveryReply> LanBrowser::decodeRecvBuf(const uint8_t *recvBuf, size_t recvSize)
{
    fflassert(recvBuf);

    if(recvSize < sizeof(SYS_LANDISCOVERYMAGIC) + 1){
        return std::nullopt;
    }

    if(std::memcmp(recvBuf, SYS_LANDISCOVERYMAGIC, sizeof(SYS_LANDISCOVERYMAGIC))){
        return std::nullopt;
    }

    uint8_t replySize = 0;
    std::memcpy(&replySize, recvBuf + sizeof(SYS_LANDISCOVERYMAGIC), sizeof(replySize));

    fflassert(replySize >= 1); // cerealf::serialize never return empty buffer
    fflassert(replySize <= SYS_LANDISCOVERYBUFSIZE);
    fflassert(replySize == recvSize - sizeof(SYS_LANDISCOVERYMAGIC) - 1);

    return cerealf::deserialize<SDLanDiscoveryReply>(recvBuf + sizeof(SYS_LANDISCOVERYMAGIC) + 1, replySize);
}
