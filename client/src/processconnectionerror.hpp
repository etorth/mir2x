#pragma once
#include <string>
#include <utility>
#include <optional>
#include "process.hpp"
#include "inputstringboard.hpp"

class ProcessConnectionError: public Process
{
    private:
        InputStringBoard m_board;

    private:
        bool m_connecting = false;
        std::string m_promptXMLStr;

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

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        static std::optional<std::pair<std::string, int>> parseServerAddress(const std::string &addr);
};
