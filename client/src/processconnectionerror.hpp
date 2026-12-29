#pragma once
#include <string>
#include <cstdint>
#include <utility>
#include <variant>
#include <optional>
#include "process.hpp"
#include "inputstringboard.hpp"

class ProcessConnectionError: public Process
{
    public:
        constexpr static int processID = PROCESSID_CONNECTIONERROR;
        struct InitArgs
        {
            std::string initialMessage;
            bool localServerFailed = false;
            bool noServer = false; // no --server-ip given: show the server choice without a connection attempt
        };

    private:
        struct StateInput       { std::string badInput; };           // type a server address, badInput is the input rejected last time, empty for the first prompt
        struct StateConnecting  { std::string host; int port = 0; }; // waits for g_client->connectServer(), a failure creates a new ProcessConnectionError

        struct StateChoose      { bool noServer = false; bool localServerFailed = false; std::string errorMessage; }; // type a server address, or start the local server, noServer means no address was given yet, localServerFailed shows the local server failed, errorMessage shows the last connection error
        struct StateLocalServer { uint64_t retryTime = 0; };         // connects 127.0.0.1 at this SDL_GetTicks(), 0 means there is a connection attempt in progress

        using State = std::variant<StateInput, StateConnecting, StateChoose, StateLocalServer>;

    private:
        InputStringBoard m_board;

    private:
        State m_state;

    public:
        explicit ProcessConnectionError(InitArgs);

    public:
        int id() const override
        {
            return processID;
        }

    private:
        void setState(State);

    public:
        // starts the local server, a ProcessConnectionError created after it waits for it and connects, e.g. for --local-server
        // false if it can't start, the next ProcessConnectionError shows it
        static bool requestLocalServer();

    private:
        void startLocalServer();

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        static std::optional<std::pair<std::string, int>> parseServerAddress(const std::string &addr);
};
