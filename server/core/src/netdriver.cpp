#include <atomic>
#include <cinttypes>
#include <cstring>
#include "fflerror.hpp"
#include "sysconst.hpp"
#include "actorpool.hpp"
#include "channel.hpp"
#include "netdriver.hpp"
#include "server.hpp"
#include "serverapi.hpp"
#include "ipf.hpp"
#include "asiof.hpp"
#include "serverconfig.hpp"
#include "serverargparser.hpp"
#include "serdesmsg.hpp"

extern std::unique_ptr<Server> g_server;
static thread_local bool t_netThreadFlag = false; // use bool since only has 1 net thread

NetDriver::NetDriver()
    : m_lanDiscover([] -> bool
      {
          if(g_server && g_server->argParser && !g_server->argParser->slave){
              return !g_server->argParser->masterConfig().disableLanDiscover;
          }
          else{
              return false;
          }
      }())

    , m_channelSlotList(g_server->configHolder->get().maxPlayerCount + 1)
{
    // allocate channal IDs
    // reserve the first slot with zero channel ID
    for(size_t channID = 1; channID < m_channelSlotList.size(); ++channID){
        m_channelIDList.push_back(channID);
    }
}

NetDriver::~NetDriver()
{
    try{
        stop();
    }
    catch(const std::exception &e){
        g_server->addLog(LOGTYPE_WARNING, "Failed when release net driver: %s", e.what());
    }
    catch(...){
        g_server->addLog(LOGTYPE_WARNING, "Failed when release net driver: unknown error");
    }
}

bool NetDriver::isNetThread()
{
    return t_netThreadFlag;
}

void NetDriver::launch(uint32_t port)
{
    fflassert(port > 1024, port);
    fflassert(g_server->actorPool->checkUIDValid(uidf::getServiceCoreUID()));

    fflassert(!m_context);
    fflassert(!isNetThread());
    fflassert(!m_channelIDList.empty());

    // listen in the calling thread, not the net thread, a failure, e.g. the port in use, throws to the caller
    m_context  = std::make_unique<asio::io_context>(1);
    m_acceptor = asiof::makeAcceptor(*m_context, g_server->argParser->bindAddress, static_cast<asio::ip::port_type>(port));

    asio::co_spawn(*m_context, listener(), [](std::exception_ptr e)
    {
        if(e){
            std::rethrow_exception(e);
        }
    });

    launchDiscovery();

    m_thread = std::thread([this]()
    {
        t_netThreadFlag = true;

        // net driver shouldn't crash the main loop when exception get thrown in completion handlers
        // see: http://www.boost.org/doc/libs/1_65_1/doc/html/boost_asio/reference/io_service.html#boost_asio.reference.io_service.effect_of_exceptions_thrown_from_handlers
        while(true){
            try{
                m_context->run();
                break; // run() exited normally
            }
            catch(const ChannelError &e){
                doClose(e.channID());
                g_server->addLog(LOGTYPE_INFO, "Channel %d has been disconnected", to_d(e.channID()));
            }
            // only catch channError
            // let it crash when caught any other exceptions
        }
    });
}

asio::awaitable<void> NetDriver::listener()
{
    fflassert(isNetThread());

    asio::error_code ec;
    while(true){
        auto sock = co_await m_acceptor->async_accept(asio::redirect_error(asio::use_awaitable, ec));
        if(ec){
            m_acceptor->close();
            throw fflpanic("acceptor error: {}", ec.message());
        }

        // disable nagle, it holds a small message till the previous one is acknowledged
        // actions are small and timed, a held one reaches the client late
        asio::error_code noDelayError;
        sock.set_option(asio::ip::tcp::no_delay(true), noDelayError);

        if(noDelayError){
            g_server->addLog(LOGTYPE_WARNING, "Failed to disable nagle on a client connection: %s", noDelayError.message().c_str());
        }

        if(m_channelIDList.empty()){
            // TODO notify client that server is busy
        }
        else{
            const auto channID = m_channelIDList.front();
            m_channelIDList.pop_front();

            fflassert(to_uz(channID) > 0, channID);
            fflassert(to_uz(channID) < m_channelSlotList.size(), channID, m_channelSlotList.size());


            auto slotPtr = m_channelSlotList.data() + channID;

            slotPtr->sendBuf.clear();
            slotPtr->channPtr = std::make_shared<Channel>(std::move(sock), channID, slotPtr->lock, slotPtr->sendBuf);

            auto channPtr = m_channelSlotList[channID].channPtr.get();
            g_server->addLog(LOGTYPE_INFO, "Channel %d has been established for endpoint (%s:%d)", to_d(channPtr->id()), to_cstr(channPtr->ip()), to_d(channPtr->port()));

            channPtr->launch();
        }
    }
}

void NetDriver::launchDiscovery()
{
    m_discoveryHostName.clear();

    if(g_server && g_server->lanDiscover){
        m_discoveryHostName = g_server->lanDiscover->getDeviceName();
    }

    if(m_discoveryHostName.empty()){
        try{
            m_discoveryHostName = asio::ip::host_name();
        }
        catch(...){
            m_discoveryHostName.clear();
        }
    }

    if(m_discoveryHostName.empty()){
        m_discoveryHostName = "mir2x";
    }

    for(const int port: SYS_UDPPORTS){
        try{
            auto socketPtr = std::make_unique<asio::ip::udp::socket>(*m_context);
            socketPtr->open(asio::ip::udp::v4());
            socketPtr->bind(asio::ip::udp::endpoint(asio::ip::udp::v4(), static_cast<asio::ip::port_type>(port)));
            m_discoverySocket = std::move(socketPtr);
            break;
        }
        catch(const std::system_error &){
            // used by another service or server, try the next port
        }
    }

    if(!m_discoverySocket){
        {
            const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
            m_lanDiscoverReady = false;
            m_lanDiscover = false;
            syncLanDiscoverLocked();
        }
        g_server->addLog(LOGTYPE_WARNING, "No UDP LAN discovery port available, LAN discovery disabled");
        return;
    }

    {
        const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
        m_lanDiscoverReady = true;
        syncLanDiscoverLocked();
    }

    g_server->addLog(LOGTYPE_INFO, "LAN discovery listens on UDP port %d", to_d(m_discoverySocket->local_endpoint().port()));
    asio::co_spawn(*m_context, discoveryListener(), [](std::exception_ptr e)
    {
        if(e){
            std::rethrow_exception(e);
        }
    });
}

asio::awaitable<void> NetDriver::discoveryListener()
{
    fflassert(isNetThread());
    constexpr size_t extraBytes = 64;
    std::array<uint8_t, SYS_LANDISCOVERYBUFSIZE + extraBytes> recvBuf;

    while(true){
        asio::error_code ec;
        asio::ip::udp::endpoint sender;

        const auto recvSize = co_await m_discoverySocket->async_receive_from(asio::buffer(recvBuf), sender, asio::redirect_error(asio::use_awaitable, ec));
        if(ec){
            if(ec == asio::error::connection_refused || ec == asio::error::connection_reset){
                // windows only
                // an earlier reply reached a client that already closed its socket, reported by the next receive
                continue;
            }

            if(ec != asio::error::operation_aborted && ec != asio::error::bad_descriptor){
                g_server->addLog(LOGTYPE_WARNING, "LAN discovery receive error, LAN discovery disabled: %s", ec.message().c_str());
                {
                    const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
                    m_lanDiscoverReady = false;
                    syncLanDiscoverLocked();
                }
            }
            co_return;
        }

        if(recvSize != sizeof(SYS_LANDISCOVERYMAGIC)){
            continue;
        }

        if(std::memcmp(recvBuf.data(), SYS_LANDISCOVERYMAGIC, sizeof(SYS_LANDISCOVERYMAGIC))){
            continue;
        }

        bool discover = false;
        {
            const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
            discover = m_lanDiscover;
        }

        if(!discover){
            continue;
        }

        const auto replyIP = [this, &sender]() -> std::string
        {
            if(const auto &bindAddress = g_server->argParser->bindAddress; !bindAddress.empty() && (bindAddress != "::") && (bindAddress != "0.0.0.0")){
                return bindAddress;
            }

            // advertise the local address that reaches this requester, not an arbitrary interface
            // e.g. a Windows host has a VMware host-only adapter that the LAN client cannot reach
            try{
                asio::ip::udp::socket probe(*m_context);
                probe.open(asio::ip::udp::v4());
                probe.connect(sender);

                if(const auto address = probe.local_endpoint().address(); address.is_v4() && address.to_string() != "0.0.0.0"){
                    return address.to_string();
                }
            }
            catch(const std::system_error &){
                // ignore error
                // use the default address
            }

            return ipf::getLocalIP();
        }();

        const auto config = g_server->configHolder->get();
        const auto replyData = cerealf::serialize(SDLanDiscoveryReply
        {
            .hostName = m_discoveryHostName,
            .ip = replyIP,

            .port = static_cast<uint16_t>(config.clientPort),
            .playerCount = static_cast<uint32_t>(g_server->actorPool ? g_server->actorPool->countActors(UID_PLY, true) : 0),
            .maxPlayerCount = static_cast<uint32_t>(config.maxPlayerCount),
        });

        if(replyData.size() > SYS_LANDISCOVERYBUFSIZE){
            g_server->addLog(LOGTYPE_WARNING, "LAN discovery reply too large: %d > %d, ignore request", to_d(replyData.size()), to_d(SYS_LANDISCOVERYBUFSIZE));
            continue;
        }

        std::string replyPacket;
        replyPacket.reserve(sizeof(SYS_LANDISCOVERYMAGIC) + 1 + replyData.size());

        replyPacket.append(SYS_LANDISCOVERYMAGIC, sizeof(SYS_LANDISCOVERYMAGIC));
        replyPacket.push_back(static_cast<char>(replyData.size()));
        replyPacket.append(replyData);

        co_await m_discoverySocket->async_send_to(asio::buffer(replyPacket), sender, asio::redirect_error(asio::use_awaitable, ec));
        if(ec){
            g_server->addLog(LOGTYPE_WARNING, "LAN discovery reply to %s:%d failed: %s", sender.address().to_string().c_str(), to_d(sender.port()), ec.message().c_str());
        }
    }
}

std::array<std::tuple<const uint8_t *, size_t>, 2> NetDriver::encodePostBuf(uint8_t headCode, const void *buf, size_t bufSize, uint64_t respID, std::vector<uint8_t> &encodeBuf)
{
    const ServerMsg smsg(headCode);
    fflassert(smsg.checkData(buf, bufSize));

    encodeBuf.clear();

    if(respID){
        uint8_t respBuf[32];
        const size_t respEncSize = msgf::encodeLength(respBuf, 32, respID);

        encodeBuf.push_back(headCode | 0x80);
        encodeBuf.insert(encodeBuf.end(), respBuf, respBuf + respEncSize);
    }
    else{
        encodeBuf.push_back(headCode);
    }

    switch(smsg.type()){
        case 0:
            {
                return
                {
                    std::make_tuple(encodeBuf.data(), encodeBuf.size()),
                    std::make_tuple(nullptr, 0),
                };
            }
        case 1:
            {
                const size_t sizeStartOff = encodeBuf.size();
                encodeBuf.resize(sizeStartOff + smsg.maskLen() + smsg.dataLen() + 64);

                /* */ auto sizeBuf = encodeBuf.data() + sizeStartOff;
                /* */ auto compBuf = encodeBuf.data() + sizeStartOff + 32;
                const auto compCnt = smsg.useXor64 () ? zcompf::xorEncode64(compBuf, (const uint8_t *)(buf), bufSize)
                                                      : zcompf::xorEncode  (compBuf, (const uint8_t *)(buf), bufSize);

                const size_t sizeEncLength = msgf::encodeLength(sizeBuf, 32, compCnt);
                return
                {
                    std::make_tuple(encodeBuf.data(), sizeStartOff + sizeEncLength),
                    std::make_tuple(compBuf, smsg.maskLen() + compCnt),
                };
            }
        case 2:
            {
                return
                {
                    std::make_tuple(encodeBuf.data(), encodeBuf.size()),
                    std::make_tuple((const uint8_t *)(buf), bufSize),
                };
            }
        case 3:
            {
                const auto sizeStartOff = encodeBuf.size();
                encodeBuf.resize(encodeBuf.size() + 32);

                const auto encodedLenBytes = msgf::encodeLength(encodeBuf.data() + sizeStartOff, 32, bufSize);
                encodeBuf.resize(sizeStartOff + encodedLenBytes);

                return
                {
                    std::make_tuple(encodeBuf.data(), encodeBuf.size()),
                    std::make_tuple((const uint8_t *)(buf), bufSize),
                };
            }
        default:
            {
                throw fflvalue(smsg.name());
            }
    }
}

void NetDriver::post(uint32_t channID, uint8_t headCode, const void *buf, size_t bufSize, uint64_t respID)
{
    logProfiler();
    fflassert(to_uz(channID) > 0);
    fflassert(to_uz(channID) < m_channelSlotList.size());
    fflassert(ServerMsg(headCode).checkData(buf, bufSize));

    if(headCode >= 0x80){
        throw fflpanic("invalid head code {:02d}", headCode);
    }

    // post current message to sendBuf, which links to Channel::m_nextSendQ
    // this function is called by server thread only
    //
    // current implementation is based on double-queue method
    // one queue (Q1) is used for store new packages in parallel
    // the other (Q2) queue is used to post all packages in ASIO main loop
    //
    // then Q1 needs to be protected from data race
    // but for Q2 since it's only used in ASIO main loop, we don't need to protect it
    //
    // idea from: https://stackoverflow.com/questions/4029448/thread-safety-for-stl-queue
    auto slotPtr = m_channelSlotList.data() + channID;
    if(auto channPtr = slotPtr->channPtr){
        const auto encodedBufList = encodePostBuf(headCode, buf, bufSize, respID, slotPtr->encodeBuf);
        {
            const std::lock_guard<std::mutex> lockGuard(slotPtr->lock);
            for(const auto &[encodedBuf, encodedBufSize]: encodedBufList){
                if(encodedBuf){
                    slotPtr->sendBuf.insert(slotPtr->sendBuf.end(), encodedBuf, encodedBuf + encodedBufSize);
                }
            }
        }
        channPtr->notify();
    }
}

bool NetDriver::bindPlayer(uint32_t channID, uint64_t uid)
{
    logProfiler();
    fflassert(to_uz(channID) > 0);
    fflassert(to_uz(channID) < m_channelSlotList.size());
    fflassert(uidf::isPlayer(uid));

    bool bound = false;
    std::atomic_flag waitDone;

    asio::post(*m_context, [uid, channID, &bound, &waitDone, this]()
    {
        // use post rather than directly assignement since asio thread accesses m_playerUID
        // potential bug is it's done by post so actor uid is not updated immediately after this call

        if(auto channPtr = m_channelSlotList[channID].channPtr.get()){
            channPtr->bindPlayer(uid);
            bound = true;
        }

        waitDone.test_and_set();
        waitDone.notify_all();
    });

    waitDone.wait(false);
    return bound;
}

void NetDriver::unbindPlayer(uint32_t channID, uint64_t uid)
{
    logProfiler();
    fflassert(to_uz(channID) > 0);
    fflassert(to_uz(channID) < m_channelSlotList.size());
    fflassert(uidf::isPlayer(uid));

    std::atomic_flag waitDone;
    asio::post(*m_context, [uid, channID, &waitDone, this]()
    {
        // channel may have been closed already, then AM_BADCHANNEL has been posted to the player

        if(auto channPtr = m_channelSlotList[channID].channPtr.get()){
            channPtr->unbindPlayer(uid);
        }

        waitDone.test_and_set();
        waitDone.notify_all();
    });
    waitDone.wait(false);
}

void NetDriver::close(uint32_t channID)
{
    logProfiler();
    fflassert(to_uz(channID) > 0);
    fflassert(to_uz(channID) < m_channelSlotList.size());
    fflassert(g_server->actorPool->isActorThread());

    // if actor thread would initialize a shutdown to a channel
    // it should call this function to schedule a shutdown event via m_context->post()

    // after this function call, the channel slot can still be not empty
    // player actor should keep a flag(m_channID.has_value() && m_channID.value() == 1) to indicate it shall not post any new message

    std::atomic_flag closeDone;
    asio::post(*m_context, [channID, &closeDone, this]()
    {
        // TODO shall I add any validation to confirm that only the bind player UID can close the channel?
        //      otherwise a careless call to NetDriver::close() with random channID can crash other player's connection
        doClose(channID);
        closeDone.test_and_set();
        closeDone.notify_all();
    });

    closeDone.wait(false);
    auto slotPtr = m_channelSlotList.data() + channID;
    {
        const std::lock_guard<std::mutex> lockGuard(slotPtr->lock);
        std::vector<uint8_t>().swap(slotPtr->sendBuf);
    }
}

void NetDriver::stop()
{
    if(m_context){
        m_context->stop();
    }

    if(m_thread.joinable()){
        m_thread.join();
    }

    if(m_discoverySocket){
        asio::error_code ec;
        m_discoverySocket->close(ec);
        m_discoverySocket.reset();
    }

    {
        const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
        m_lanDiscoverReady = false;
        syncLanDiscoverLocked();
    }
}

bool NetDriver::setLanDiscover(bool discover)
{
    bool changed = false;
    {
        const std::lock_guard<std::mutex> lockGuard(m_lanDiscoverLock);
        if(discover && !m_lanDiscoverReady){
            return false;
        }

        if(m_lanDiscover != discover){
            m_lanDiscover = discover;
            changed = true;
            syncLanDiscoverLocked();
        }
    }

    if(changed && g_server){
        g_server->addLog(LOGTYPE_INFO, "LAN discovery %s", discover ? "enabled" : "disabled");
    }
    return true;
}

void NetDriver::syncLanDiscoverLocked()
{
    const bool active = m_lanDiscoverReady && m_lanDiscover;
    if(g_server && g_server->lanDiscover){
        g_server->lanDiscover->setLanDiscover(active);
    }
}

void NetDriver::doClose(uint32_t channID)
{
    fflassert(to_uz(channID) > 0);
    fflassert(to_uz(channID) < m_channelSlotList.size());
    fflassert(isNetThread());

    if(m_channelSlotList[channID].channPtr){
        m_channelSlotList[channID].channPtr->close();
        m_channelSlotList[channID].channPtr->notify();
        m_channelSlotList[channID].channPtr.reset();
        m_channelIDList.push_back(channID);
    }
}
