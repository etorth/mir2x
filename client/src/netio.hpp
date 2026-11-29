#pragma once
#include <cstdint>
#include <concepts>
#include <functional>
#include <asio.hpp>
#include "servermsg.hpp"

class NetIO final
{
    private:
        asio::io_context        m_io;
        asio::ip::tcp::resolver m_resolver;
        asio::ip::tcp::socket   m_socket;

    private:
        uint8_t m_readSBuf[64];
        std::vector<uint8_t> m_readDBuf;

    private:
        std::vector<uint8_t> m_currSendBuf;
        std::vector<uint8_t> m_nextSendBuf;

    private:
        std::optional<uint64_t> m_respIDOpt;

    private:
        ServerMsg m_serverMsgBuf;
        const ServerMsg *m_serverMsg = nullptr;

    private:
        std::function<void()> m_onConnectionDone;
        std::function<void(std::error_code)> m_onConnectionError;
        std::function<void(uint8_t, const uint8_t *, size_t, uint64_t)> m_msgHandler;

    public:
        NetIO()
            : m_io()
            , m_resolver(m_io)
            , m_socket  (m_io)
            , m_serverMsgBuf(SM_NONE_0)
        {}

    public:
        ~NetIO()
        {
            m_io.stop();
        }

    public:
        void start(const std::string &, // hostname
                   const std::string &, // port

                   std::function<void()>,                                            // call once on connected
                   std::function<void(std::error_code)>,                             // call once on connection error
                   std::function<void(uint8_t, const uint8_t *, size_t, uint64_t)>); // message handler

    public:
        void poll()
        {
            m_io.poll();
        }

        void stop()
        {
            asio::post(m_io, [this]()
            {
                shutdown();
            });
        }

    private:
        void onConnectionError(std::error_code);
        void doSendBuf();

    public:
        void send(uint8_t, const uint8_t *, size_t, uint64_t);

    private:
        void afterReadPacketHeadCode();

    private:
        void doReadPacketHeadCode();
        void doReadPacketResp();

        void doReadPacketBodySize();
        void doReadPacketBody(size_t, size_t);

    private:
        void shutdown()
        {
            m_io.stop();
        }

    private:
        void prepareServerMsg(uint8_t headCode)
        {
            m_serverMsgBuf.~ServerMsg();
            m_serverMsg = new (&m_serverMsgBuf) ServerMsg(headCode);
        }

    private:
        template<std::unsigned_integral T, std::invocable<T> F> void doReadVLInteger(size_t offset, F fnOp)
        {
            asio::async_read(m_socket, asio::buffer(m_readSBuf + offset, 1), [offset, fnOp, this](std::error_code ec, size_t)
            {
                if(ec){
                    onConnectionError(ec);
                    return;
                }

                if(m_readSBuf[offset] & 0x80){
                    if(offset + 1 >= (sizeof(T) * 8 + 6) / 7){
                        throw fflpanic("variant packet size uses more than {} bytes", offset + 1);
                    }
                    else{
                        doReadVLInteger<T>(offset + 1, fnOp);
                    }
                }
                else{
                    fnOp(msgf::decodeLength<T>(m_readSBuf, offset + 1));
                }
            });
        }
};
