#pragma once
#include <string>
#include <vector>
#include <memory>
#include <cstdint>
#include <utility>
#include <variant>
#include <optional>
#include <format>
#include "process.hpp"
#include "lanbrowser.hpp"
#include "inputstringboard.hpp"

class ProcessConnectionCenter: public Process
{
    public:
        constexpr static int processID = PROCESSID_CONNECTIONCENTER;
        struct InitArgs
        {
            std::string initialMessage;
            bool localServerFailed = false;
            bool noServer = false; // no --server-ip given: show the server choice without a connection attempt
        };

    private:
        struct StateInput       { std::string badInput; };           // type a server address, badInput is the input rejected last time, empty for the first prompt
        struct StateConnecting  { std::string host; int port = 0; }; // waits for g_client->connectServer(), a failure creates a new ProcessConnectionCenter

        struct StateChoose      { bool noServer = false; bool localServerFailed = false; std::string errorMessage; }; // choose a discovered LAN server, type an address, or start the local server, noServer means no address was given yet, localServerFailed shows the local server failed, errorMessage shows the last connection error
        struct StateLocalServer { uint64_t retryTime = 0; bool discoverable = true; }; // connects 127.0.0.1 at this SDL_GetTicks(), 0 means there is a connection attempt in progress

        using State = std::variant<StateInput, StateConnecting, StateChoose, StateLocalServer>;

    private:
        struct ChoiceLanServer
        {
            std::string ip;
            int port = 0;

            std::u8string label;
            std::string tag() const
            {
                return std::format("LanServer:{}:{}", ip, port);
            }
        };

        struct ChoiceCreateLocalServer
        {
            bool discoverable = true;
            std::u8string label;

            std::string tag() const
            {
                return discoverable ? "CreateLocalServer" : "CreateHiddenLocalServer";
            }
        };

        struct ChoiceInputServerAddress
        {
            std::u8string label;
            std::string tag() const
            {
                return "InputServerAddress";
            }
        };

        using ChoiceVar = std::variant<ChoiceLanServer, ChoiceCreateLocalServer, ChoiceInputServerAddress>;

    private:
        InputStringBoard m_board;
        std::unique_ptr<LanBrowser> m_lanBrowser;

    private:
        std::string m_choiceTag;
        std::vector<ChoiceVar> m_choiceList;

    private:
        State m_state;

    public:
        explicit ProcessConnectionCenter(InitArgs);

    public:
        int id() const override
        {
            return processID;
        }

    private:
        void setState(State);

    private:
        void enterState(const StateInput &);
        void enterState(const StateConnecting &);
        void enterState(const StateChoose &);
        void enterState(const StateLocalServer &);

    private:
        std::string buildInputPrompt(const StateInput &) const;
        std::string buildConnectingPrompt(const StateConnecting &) const;
        std::string buildChoosePrompt(const StateChoose &) const;
        std::string buildLocalServerPrompt(const StateLocalServer &) const;

    private:
        std::vector<std::u8string> buildChoiceXML() const;

    private:
        void submitServerAddress(std::string);
        void connectToServer(std::string, int);
        void chooseOption(size_t);
        void changeChoice(size_t);
        bool advanceLocalServer(StateLocalServer &);

    private:
        std::vector<ChoiceVar> buildChoiceList() const;
        void refreshChooseOptions();

    public:
        // starts the local server, a ProcessConnectionCenter created after it waits for it and connects, e.g. for --local-server
        // discoverable: false starts it hidden from LAN discovery until toggled
        // false if it can't start, the next ProcessConnectionCenter shows it
        static bool requestLocalServer(bool discoverable = true);

    private:
        void startLocalServer(bool discoverable);

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        static std::optional<std::pair<std::string, int>> parseServerAddress(const std::string &addr);
};
