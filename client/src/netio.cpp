#include "log.hpp"
#include "netio.hpp"
#include "totype.hpp"
#include "zcompf.hpp"
#include "message.hpp"
#include "fflerror.hpp"

extern Log *g_mir2xLog;

std::string NetIO::localIP() const
{
    asio::error_code ec;
    asio::io_context io;
    asio::ip::udp::socket socket(io);

    socket.open(asio::ip::udp::v4(), ec);
    if(ec){
        return {};
    }

    // UDP connect picks the outbound interface without sending any packet
    socket.connect(asio::ip::udp::endpoint(asio::ip::make_address_v4("8.8.8.8"), 53), ec);
    if(ec){
        return {};
    }

    const auto addr = socket.local_endpoint(ec).address();
    if(ec || !addr.is_v4() || addr.is_loopback()){
        return {};
    }

    return addr.to_string();
}

void NetIO::afterReadPacketHeadCode()
{
    switch(m_serverMsg->type()){
        case 0:
            {
                m_msgHandler(m_serverMsg->headCode(), nullptr, 0, m_respIDOpt.value_or(0));
                doReadPacketHeadCode();
                return;
            }
        case 1:
        case 3:
            {
                doReadPacketBodySize();
                return;
            }
        case 2:
            {
                doReadPacketBody(0, m_serverMsg->dataLen());
                return;
            }
        default:
            {
                throw fflvalue(m_serverMsg->name());
            }
    }
}

void NetIO::doReadPacketHeadCode()
{
    asio::async_read(m_socket, asio::buffer(m_readSBuf, 1), [this](std::error_code ec, size_t)
    {
        if(ec){
            onConnectionError(ec);
            return;
        }

        m_respIDOpt.reset();
        prepareServerMsg(m_readSBuf[0]);

        if(m_serverMsg->hasResp()){
            doReadPacketResp();
        }
        else{
            afterReadPacketHeadCode();
        }
    });
}

void NetIO::doReadPacketResp()
{
    doReadVLInteger<uint64_t>(0, [this](uint64_t respID)
    {
        if(!respID){
            throw fflpanic("packet has response encoded but no response id provided");
        }

        m_respIDOpt = respID;
        afterReadPacketHeadCode();
    });
}

void NetIO::doReadPacketBodySize()
{
    switch(m_serverMsg->type()){
        case 1:
        case 3:
            {
                doReadVLInteger<size_t>(0, [this](size_t bufSize)
                {
                    doReadPacketBody(m_serverMsg->maskLen(), bufSize);
                });
                return;
            }
        case 0:
        case 2:
        default:
            {
                throw fflvalue(m_serverMsg->name());
            }
    }
}

void NetIO::doReadPacketBody(size_t maskSize, size_t bodySize)
{
    fflassert(m_serverMsg->checkDataSize(maskSize, bodySize));
    switch(m_serverMsg->type()){
        case 1:
            {
                m_readDBuf.resize(maskSize + bodySize + 64 + m_serverMsg->dataLen());
                break;
            }
        case 2:
            {
                m_readDBuf.resize(m_serverMsg->dataLen());
                break;
            }
        case 3:
            {
                m_readDBuf.resize(bodySize);
                break;
            }
        case 0:
        default:
            {
                throw fflvalue(m_serverMsg->name());
            }
    }

    if(const auto totalSize = maskSize + bodySize){
        asio::async_read(m_socket, asio::buffer(m_readDBuf.data(), totalSize), [maskSize, bodySize, this](std::error_code ec, size_t)
        {
            if(ec){
                onConnectionError(ec);
                return;
            }

            if(maskSize){
                const bool useWide = m_serverMsg->useXor64();
                const size_t dataCount = zcompf::xorCountMask(m_readDBuf.data(), maskSize);

                fflassert(dataCount == (useWide ? (bodySize + 7) / 8 : bodySize));
                fflassert(bodySize <= m_serverMsg->dataLen());

                const auto maskDataPtr = m_readDBuf.data();
                const auto compDataPtr = m_readDBuf.data() + maskSize;
                /* */ auto origDataPtr = m_readDBuf.data() + ((maskSize + bodySize + 7) / 8) * 8;

                const auto decodedBytes = useWide ? zcompf::xorDecode64(origDataPtr, m_serverMsg->dataLen(), maskDataPtr, compDataPtr)
                                                  : zcompf::xorDecode  (origDataPtr, m_serverMsg->dataLen(), maskDataPtr, compDataPtr);

                fflassert(decodedBytes == bodySize);
            }

            m_msgHandler(m_serverMsg->headCode(), m_readDBuf.data() + (maskSize ? ((maskSize + bodySize + 7) / 8 * 8) : 0), maskSize ? m_serverMsg->dataLen() : bodySize, m_respIDOpt.value_or(0));
            doReadPacketHeadCode();
        });
    }
    else{
        m_msgHandler(m_serverMsg->headCode(), nullptr, 0, m_respIDOpt.value_or(0));
        doReadPacketHeadCode();
    }
}

void NetIO::doSendBuf()
{
    if(m_currSendBuf.empty()){
        return;
    }

    asio::async_write(m_socket, asio::buffer(m_currSendBuf.data(), m_currSendBuf.size()), [this](std::error_code ec, size_t)
    {
        if(ec){
            onConnectionError(ec);
            return;
        }

        m_currSendBuf.clear();
        if(m_nextSendBuf.empty()){
            return;
        }

        std::swap(m_currSendBuf, m_nextSendBuf);
        doSendBuf();
    });
}

void NetIO::send(uint8_t headCode, const uint8_t *buf, size_t bufSize, uint64_t respID)
{
    if(headCode & 0x80){
        throw fflpanic("invalid head code 0x{:02d}", headCode);
    }

    const ClientMsg cmsg(headCode);
    fflassert(cmsg.checkData(buf, bufSize));

    // simulated network delay encodes the message alone, it waits till its send time
    auto &sendBuf = m_netDelay.hasDelay() ? m_delayEncodeBuf : m_nextSendBuf;

    if(respID){
        uint8_t respBuf[32];
        const size_t respEncSize = msgf::encodeLength(respBuf, 32, respID);

        sendBuf.push_back(headCode | 0x80);
        sendBuf.insert(sendBuf.end(), respBuf, respBuf + respEncSize);
    }
    else{
        sendBuf.push_back(headCode);
    }

    switch(cmsg.type()){
        case 0:
            {
                break;
            }
        case 1:
            {
                const bool useWide = cmsg.useXor64();
                const size_t dataCount = useWide ? zcompf::xorCountData64(buf, bufSize) : zcompf::xorCountData(buf, bufSize);

                uint8_t encodeBuf[32];
                const size_t sizeEncLength = msgf::encodeLength(encodeBuf, 32, dataCount);
                sendBuf.insert(sendBuf.end(), encodeBuf, encodeBuf + sizeEncLength);

                const size_t dataStartOff = sendBuf.size();
                sendBuf.resize(sendBuf.size() + cmsg.maskLen() + cmsg.dataLen());

                const size_t encodedBytes = useWide ? zcompf::xorEncode64(sendBuf.data() + dataStartOff, buf, bufSize)
                                                    : zcompf::xorEncode  (sendBuf.data() + dataStartOff, buf, bufSize);

                fflassert(encodedBytes == dataCount);
                sendBuf.resize(dataStartOff + cmsg.maskLen() + encodedBytes);
                break;
            }
        case 2:
            {
                sendBuf.insert(sendBuf.end(), buf, buf + bufSize);
                break;
            }
        case 3:
            {
                const size_t sizeStartOff = sendBuf.size();
                sendBuf.resize(sendBuf.size() + 32 + bufSize);

                const size_t dataStartOff = sizeStartOff + msgf::encodeLength(sendBuf.data() + sizeStartOff, 32, bufSize);
                std::memcpy(sendBuf.data() + dataStartOff, buf, bufSize);

                sendBuf.resize(dataStartOff + bufSize);
                break;
            }
        default:
            {
                throw fflvalue(cmsg.name());
            }
    }

    if(m_netDelay.hasDelay()){
        m_delaySendQ.emplace_back(m_netDelay.sendTime(), std::move(m_delayEncodeBuf));
        m_delayEncodeBuf.clear();

        // the timer waits for the first message held, later ones are due no earlier
        if(m_delaySendQ.size() == 1){
            doSendDelayed();
        }
        return;
    }

    if(m_currSendBuf.empty()){
        std::swap(m_currSendBuf, m_nextSendBuf);
        doSendBuf();
    }
}

void NetIO::doSendDelayed()
{
    // fires at poll() after its expiry time, up to a frame late
    m_delayTimer.expires_at(m_delaySendQ.front().first);
    m_delayTimer.async_wait([this](std::error_code ec)
    {
        if(ec){
            return;
        }

        for(const auto now = std::chrono::steady_clock::now(); !m_delaySendQ.empty() && m_delaySendQ.front().first <= now; m_delaySendQ.pop_front()){
            m_nextSendBuf.insert(m_nextSendBuf.end(), m_delaySendQ.front().second.begin(), m_delaySendQ.front().second.end());
        }

        if(m_currSendBuf.empty()){
            std::swap(m_currSendBuf, m_nextSendBuf);
            doSendBuf();
        }

        if(!m_delaySendQ.empty()){
            doSendDelayed();
        }
    });
}

void NetIO::onConnectionError(std::error_code ec)
{
    shutdown();
    if(auto onError = std::move(m_onConnectionError)){
        onError(ec);
    }
}

void NetIO::start(
        const std::string &ipStr,
        const std::string &portStr,

        std::function<void()> onDone,
        std::function<void(std::error_code)> onError,

        std::function<void(uint8_t, const uint8_t *, size_t, uint64_t)> msgHandler)
{
    fflassert(str_haschar(  ipStr));
    fflassert(str_haschar(portStr));

    fflassert(onDone);
    fflassert(onError);
    fflassert(msgHandler);

    m_onConnectionDone  = std::move(onDone);
    m_onConnectionError = std::move(onError);
    m_msgHandler        = std::move(msgHandler);

    m_resolver.async_resolve(ipStr, portStr, [this](std::error_code ec, asio::ip::tcp::resolver::results_type endpoints)
    {
        if(ec){
            onConnectionError(ec);
            return;
        }

        asio::async_connect(m_socket, endpoints, [this](std::error_code connectError, const asio::ip::tcp::endpoint &)
        {
            if(connectError){
                onConnectionError(connectError);
                return;
            }

            // disable nagle, it holds a small message till the previous one is acknowledged
            // actions are small and timed, a held one reaches the server late
            asio::error_code noDelayError;
            m_socket.set_option(asio::ip::tcp::no_delay(true), noDelayError);

            if(noDelayError){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to disable nagle: %s", noDelayError.message().c_str());
            }

            doReadPacketHeadCode(); // queue a read request, executed till poll()

            // onDone may destroy this object
            // so issue the read before calling onDone to avoid use-after-free

            if(auto onDone = std::move(m_onConnectionDone)){
                onDone();
            }
        });
    });
}
