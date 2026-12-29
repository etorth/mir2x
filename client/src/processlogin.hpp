#pragma once
#include <cstdint>
#include <SDL3/SDL.h>

#include "strf.hpp"
#include "totype.hpp"
#include "process.hpp"
#include "message.hpp"
#include "inputline.hpp"
#include "textboard.hpp"
#include "messagestackboard.hpp"
#include "tritexbutton.hpp"
#include "gfxshapeboard.hpp"

class ProcessLogin: public Process
{
    public:
        constexpr static int processID = PROCESSID_LOGIN;
        struct InitArgs {};

    private:
        Widget m_canvas;

    private:
        TritexButton m_button1;
        TritexButton m_button2;
        TritexButton m_button3;
        TritexButton m_button4;

    private:
        InputLine m_idBox;
        InputLine m_passwordBox;

    private:
        TextBoard m_buildSignature;

    private:
        GfxShapeBoard m_notifyBoardBg;
        MessageStackBoard m_notifyBoard;

    public:
        explicit ProcessLogin(InitArgs);
        virtual ~ProcessLogin() = default;

    public:
        int id() const override
        {
            return processID;
        }

    public:
        void draw() const override;
        void update(double) override;
        void processEvent(const SDL_Event &) override;

    private:
        void doExit();
        void doLogin();
        void doCreateAccount();
        void doChangePassword();

    private:
        void sendLogin(const std::string &, const std::string &);

    public:
        void on_SM_LOGINOK   (const uint8_t *, size_t);
        void on_SM_LOGINERROR(const uint8_t *, size_t);
};
