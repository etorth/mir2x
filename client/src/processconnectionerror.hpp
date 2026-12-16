#pragma once
#include <string>
#include <cstdint>
#include <utility>
#include <optional>
#include "platform.hpp"
#include "process.hpp"
#include "inputstringboard.hpp"

class ProcessConnectionError: public Process
{
    private:
        InputStringBoard m_board;

    private:
        bool m_connecting = false;
        std::string m_promptXMLStr;

#if MIR2X_PLATFORM_ANDROID
    private:
        bool m_addressInput = false; // chose to type a server address, not the local server
        uint64_t m_retryTime = 0;    // SDL_GetTicks() to connect the local server again, 0 if not waiting
#endif

    public:
        ProcessConnectionError();

    public:
        int id() const override
        {
            return PROCESSID_CONNECTIONERROR;
        }

    private:
        void prompt();
        void connectServer(std::string, int);

#if MIR2X_PLATFORM_ANDROID
    private:
        void startLocalServer();
        static void connectLocalServer();
#endif

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        static std::optional<std::pair<std::string, int>> parseServerAddress(const std::string &addr);
};
