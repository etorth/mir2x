#pragma once
#include <cstdint>
#include <optional>
#include "process.hpp"
#include "raiitimer.hpp"
#include "labelboard.hpp"
#include "inputline.hpp"
#include "layoutboard.hpp"
#include "tritexbutton.hpp"

class ProcessCreateAccount: public Process
{
    public:
        constexpr static int processID = PROCESSID_CREATEACCOUNT;
        struct InitArgs {};

    private:
        constexpr static int m_x = 180;
        constexpr static int m_y = 145;

    private:
        LabelBoard m_LBID;
        LabelBoard m_LBPwd;
        LabelBoard m_LBPwdConfirm;

    private:
        InputLine m_boxID;
        InputLine m_boxPwd;
        InputLine m_boxPwdConfirm;

    private:
        LabelBoard m_LBCheckID;
        LabelBoard m_LBCheckPwd;
        LabelBoard m_LBCheckPwdConfirm;

    private:
        TritexButton m_submit;
        TritexButton m_quit;

    private:
        LayoutBoard m_hintStr; // live input check hint, doesn't block input

    private:
        LabelBoard m_infoStr;
        uint32_t   m_infoStrSec {};
        hres_timer m_infoStrTimer {};

    public:
        explicit ProcessCreateAccount(InitArgs);
        virtual ~ProcessCreateAccount() = default;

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
        void doPostAccount();
        void doExit();

    private:
        void localCheck();

    private:
        void clearInput();

    private:
        bool hasInfo() const;
        void setInfoStr(const char8_t *);
        void setInfoStr(const char8_t *, uint32_t);

    public:
        void on_SM_CREATEACCOUNTOK   (const uint8_t *, size_t);
        void on_SM_CREATEACCOUNTERROR(const uint8_t *, size_t);
};
