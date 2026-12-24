#pragma once
#include <string>
#include <cstdint>
#include <utility>
#include <variant>
#include <optional>
#include "platform.hpp"
#include "process.hpp"
#include "inputstringboard.hpp"

class ProcessConnectionError: public Process
{
    private:
        struct StateInput       { std::string badInput; };           // type a server address, badInput is the input rejected last time, empty for the first prompt
        struct StateConnecting  { std::string host; int port = 0; }; // waits for g_client->connectServer(), a failure creates a new ProcessConnectionError

#if !MIR2X_PLATFORM_IOS
        struct StateChoose      { bool localServerFailed = false; }; // type a server address, or start the local server, localServerFailed shows the local server failed
        struct StateLocalServer { uint64_t retryTime = 0; };         // connects 127.0.0.1 at this SDL_GetTicks(), 0 means there is a connection attempt in progress
#endif

#if !MIR2X_PLATFORM_IOS
        using State = std::variant<StateInput, StateConnecting, StateChoose, StateLocalServer>;
#else
        using State = std::variant<StateInput, StateConnecting>;
#endif

    private:
        InputStringBoard m_board;

    private:
        State m_state;

    public:
        ProcessConnectionError();

    public:
        int id() const override
        {
            return PROCESSID_CONNECTIONERROR;
        }

    private:
        void setState(State);

#if !MIR2X_PLATFORM_IOS
    public:
        // starts the local server, a ProcessConnectionError created after it waits for it and connects, e.g. for --local-server
        // false if it can't start, the next ProcessConnectionError shows it
        static bool requestLocalServer();

    private:
        void startLocalServer();
#endif

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        static std::optional<std::pair<std::string, int>> parseServerAddress(const std::string &addr);
};
