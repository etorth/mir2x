#pragma once
#include <atomic>
#include <string>
#include <memory>
#include <vector>
#include <variant>
#include <functional>
#include <optional>
#include <coroutine>
#include <type_traits>
#include <unordered_map>
#include <SDL3/SDL.h>

#include "stdf.hpp"
#include "corof.hpp"
#include "netio.hpp"
#include "process.hpp"
#include "message.hpp"
#include "sdldevice.hpp"
#include "raiitimer.hpp"
#include "touchrouter.hpp"
#include "coroscheduler.hpp"

struct ServerReply
{
    uint8_t headCode = 0;
    std::vector<uint8_t> data;  // copied, the network buffer is only valid during dispatch
    bool disconnected = false;  // connection lost before the reply came
};

class InitView;
class ProcessRun;
class Client final
{
    public:
        // co_await g_client->request(msg)
        // the message is sent when the coroutine suspends, the reply resumes it
        class ReplyAwaiter final
        {
            private:
                friend class Client;

            private:
                Client &m_client;
                const ClientMsgBuf &m_msg;

            private:
                uint64_t m_respID = 0; // non-zero while registered in m_respHandlers
                std::coroutine_handle<> m_handle;
                std::optional<ServerReply> m_reply;

            public:
                ReplyAwaiter(Client &client, const ClientMsgBuf &msg)
                    : m_client(client)
                    , m_msg(msg)
                {}

            public:
                ReplyAwaiter             (const ReplyAwaiter &) = delete;
                ReplyAwaiter &operator = (const ReplyAwaiter &) = delete;

            public:
                ~ReplyAwaiter()
                {
                    if(m_respID){
                        m_client.m_respHandlers.erase(m_respID);
                    }
                }

            public:
                bool await_ready() const noexcept
                {
                    return false;
                }

                void await_suspend(std::coroutine_handle<> handle)
                {
                    m_handle = handle;
                    m_respID = m_client.sendWithRespID(m_msg, this);
                }

                ServerReply await_resume()
                {
                    return std::move(m_reply.value());
                }

            private:
                void complete(ServerReply reply)
                {
                    m_respID = 0; // caller already erased the entry
                    m_reply = std::move(reply);
                    m_handle.resume();
                }
        };

    private:
        class DrawFrameAwaiter final
        {
            private:
                Client &m_client;
                const uint64_t m_due;

            private:
                bool m_waiting = false;

            public:
                DrawFrameAwaiter(Client &client, uint64_t due)
                    : m_client(client)
                    , m_due(due)
                {}

            public:
                DrawFrameAwaiter             (const DrawFrameAwaiter &) = delete;
                DrawFrameAwaiter &operator = (const DrawFrameAwaiter &) = delete;

            public:
                ~DrawFrameAwaiter()
                {
                    if(m_waiting){
                        m_client.m_drawWaiter = nullptr;
                    }
                }

            public:
                bool await_ready() const noexcept
                {
                    return false;
                }

                void await_suspend(std::coroutine_handle<> handle)
                {
                    m_client.m_drawWaiter = handle;
                    m_client.m_drawDue = m_due;
                    m_waiting = true;
                }

                void await_resume() noexcept
                {
                    m_waiting = false;
                }
        };

    private:
        struct SMProcMonitor
        {
            uint64_t procTick  = 0;
            uint32_t recvCount = 0;
        };

        struct ClientMonitor
        {
            std::array<SMProcMonitor, SM_END> SMProcMonitorList;
            ClientMonitor()
                : SMProcMonitorList()
            {}
        };

    private:
        struct ResponseHandler
        {
            uint64_t timeout;
            std::function<void(uint8_t, const uint8_t *, size_t)> handler;
        };

    private:
        std::string m_token;

    private:
        ClientMonitor m_clientMonitor;

    private:
        hres_timer m_clientTimer;

    private:
        [[maybe_unused]] double m_serverDelay;
        double m_netPackTick;

    private:
        std::string m_serverHost {};
        int         m_serverPort = 0;

    private:
        bool m_serverStopping = false;

    private:
        std::unique_ptr<NetIO> m_netIO;
        uint64_t m_respHandlerIndex = 1;
        std::unordered_map<uint64_t, std::variant<ResponseHandler, ReplyAwaiter *>> m_respHandlers;

    private:
        int m_requestProcess = PROCESSID_NONE;
        std::move_only_function<std::unique_ptr<Process>()> m_requestProcessFunc = nullptr;

    private:
        std::unique_ptr<Process> m_currentProcess;

    private:
        std::unique_ptr<InitView> m_initView; // the loading screen, alive until all resources are loaded

    private:
        bool m_started = false; // main window, processes and network are up
        int m_tickRate = 0;     // current SDL_HINT_MAIN_CALLBACK_RATE

    private:
        std::coroutine_handle<> m_drawWaiter;
        uint64_t m_drawDue = 0;

    private:
        Scheduler m_scheduler;
        corof::registry m_coroList; // after m_scheduler: destroying the coroutines unregisters their timers

    private:
        std::string m_clipboardBuf;

    private:
        TouchRouter m_touchRouter;

    public:
        Client();

    public:
        ~Client();

    public:
        SDL_AppResult iterate();
        void processEvent(const SDL_Event &);

    private:
        void dispatchEvent(const SDL_Event &);

    private:
        // the only way to start a detached coroutine
        // then ~Client can destroy the coroutines that still suspended
        void coroSpawn(corof::awaitable<> task)
        {
            task.resume(m_coroList);
        }

    private:
        corof::awaitable<> startup();
        corof::awaitable<> updateLoop();
        corof::awaitable<> drawLoop();

    private:
        void updateTickRate();

    public:
        Scheduler &scheduler()
        {
            return m_scheduler;
        }

    public:
        int getDrawFPS() const;

    public:
        void Clipboard(const std::string &szInfo)
        {
            m_clipboardBuf = szInfo;
        }

        std::string Clipboard()
        {
            return m_clipboardBuf;
        }

    public:
        template<typename P> void requestProcess(typename P::InitArgs args = {})
        {
            m_requestProcess = P::processID;
            m_requestProcessFunc = [args = std::move(args)]() mutable
            {
                return std::make_unique<P>(std::move(args));
            };
        }

        void requestExit()
        {
            m_requestProcess = PROCESSID_EXIT;
            m_requestProcessFunc = nullptr;
        }

    private:
        void checkProcessSwitch();
        void switchProcess(int);
        void switchProcess(int, int, std::move_only_function<std::unique_ptr<Process>()>);

    public:
        void connectServer(std::string, int, std::function<void()> = nullptr);

    public:
        std::pair<const std::string &, int> serverAddress() const
        {
            return {m_serverHost, m_serverPort};
        }

        bool serverStopping() const
        {
            return m_serverStopping;
        }

    private:
        void onServerMessage(uint8_t, const uint8_t *, size_t);
        void failPendingReplies();

    private:
        void draw()
        {
            if(m_currentProcess){
                m_currentProcess->draw();
            }
        }

        void update(double fUpdateTime)
        {
            if(m_currentProcess){
                m_currentProcess->update(fUpdateTime);
                checkProcessSwitch();
            }
        }

    public:
        Process *ProcessValid(int processID)
        {
            return (m_currentProcess && m_currentProcess->id() == processID) ? m_currentProcess.get() : nullptr;
        }

    public:
        template<typename T> auto getProcess() const
        {
            return m_currentProcess ? dynamic_cast<T *>(m_currentProcess.get()) : nullptr;
        }

    private:
        void sendCMsgLog(uint8_t);
        void sendSMsgLog(uint8_t);

    public:
        void send(const ClientMsgBuf &msg, std::function<void(uint8_t, const uint8_t *, size_t)> fnOp = nullptr)
        {
            if(fnOp){
                if(m_respHandlers.empty()){
                    m_respHandlerIndex = 1;
                }

                m_respHandlers.emplace(m_respHandlerIndex, ResponseHandler{hres_tstamp::localtime() + 1000, std::move(fnOp)});
                m_netIO->send(msg.headCode, msg.data, msg.size, m_respHandlerIndex);
                m_respHandlerIndex++;
            }
            else{
                m_netIO->send(msg.headCode, msg.data, msg.size, 0);
            }

            sendCMsgLog(msg.headCode);
        }

        ReplyAwaiter request(const ClientMsgBuf &msg)
        {
            return ReplyAwaiter(*this, msg);
        }

    private:
        uint64_t sendWithRespID(const ClientMsgBuf &msg, ReplyAwaiter *awaiter)
        {
            if(m_respHandlers.empty()){
                m_respHandlerIndex = 1;
            }

            const auto respID = m_respHandlerIndex++;
            m_respHandlers.emplace(respID, awaiter);

            m_netIO->send(msg.headCode, msg.data, msg.size, respID);
            sendCMsgLog(msg.headCode);
            return respID;
        }

    public:
        void PrintMonitor() const;

    public:
        void setToken(std::string token)
        {
            m_token = std::move(token);
        }

        const std::string &getToken() const
        {
            return m_token;
        }
};
