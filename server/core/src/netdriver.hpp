#pragma once
#include <cstdint>
#include <array>
#include <tuple>
#include <atomic>
#include <mutex>
#include <thread>
#include <queue>
#include <string>
#include <cstdint>
#include <asio.hpp>
#include "uidf.hpp"
#include "fflerror.hpp"
#include "sysconst.hpp"
#include "dispatcher.hpp"
#include "actormsgpack.hpp"

class Channel;
class NetDriver final
{
    private:
        friend class Channel;

    private:
        struct ChannelSlot
        {
            // lock-protected buf
            // actor thread and asio thread access it
            std::mutex lock;
            std::vector<uint8_t> sendBuf;

            // sctatch buffer, accessed by actor thread only
            // used when post messages that need xor compression
            std::vector<uint8_t> encodeBuf;

            // only asio thread can access it
            // actor thread access it through asio::post(access_handler), except channPtr->notify()
            std::shared_ptr<Channel> channPtr;
        };

    private:
        std::unique_ptr<asio::io_context> m_context;
        std::unique_ptr<asio::ip::tcp::acceptor> m_acceptor; // destroyed before m_context

    private:
        std::unique_ptr<asio::ip::udp::socket> m_discoverySocket;
        std::string m_discoveryHostName;

    private:
        std::atomic<bool> m_lanDiscoverable {false};
        std::atomic<bool> m_discoveryAvailable {false};

    private:
        std::mutex m_lanDiscoveryPlatformLock;
        bool m_lanDiscoveryPlatformActive = false;

    private:
        std::thread m_thread;

    private:
        // use queue instead of vector
        // we don't want to reuse a channel slot immediately after it disconnects
        std::deque<uint32_t> m_channelIDList;
        std::vector<ChannelSlot> m_channelSlotList;

    public:
        NetDriver();

    public:
        ~NetDriver();

    public:
        static bool isNetThread();

    public:
        void launch(uint32_t);

    public:
        void stop(); // stops the asio loop and joins the net thread, no-op if not launched or already stopped

    public:
        // LAN discovery replies are gated by this flag, the UDP socket stays bound while it is false
        // returns false when enabling is requested but no discovery socket is bound
        bool setLanDiscoverable(bool);
        bool lanDiscoverable() const
        {
            return m_discoveryAvailable.load() && m_lanDiscoverable.load();
        }

    private:
        void updateLanDiscoveryPlatform(bool = false);

    public:
        // these functions are provided to actor threads
        // actor thread send/receive message by these interfaces
        // actor thread can invalidate channel by calling close(channID), asio loop can invalidate by catching exception
        // but no method to check channel is valid, after actor thread invalidate it, actor thread should keep flag to prevent access an invalidated channel
        void close(uint32_t);                                           // request a channel to be closed
        bool   bindPlayer(uint32_t, uint64_t);                          // request a channel to forward all net message to an UID, false if channel has been closed
        void unbindPlayer(uint32_t, uint64_t);                          // request a channel to forward all net message back to service core
        void post(uint32_t, uint8_t, const void *, size_t, uint64_t);   // post message to a channel

    private:
        asio::awaitable<void> listener();

    private:
        void launchDiscovery();
        asio::awaitable<void> discoveryListener();

    private:
        void doClose(uint32_t);

    private:
        static std::array<std::tuple<const uint8_t *, size_t>, 2> encodePostBuf(uint8_t, const void *, size_t, uint64_t, std::vector<uint8_t> &);
};
