#pragma once
#include <cstdint>
#include <optional>
#include "process.hpp"
#include "raiitimer.hpp"
#include "servermsg.hpp"
#include "labelboard.hpp"
#include "messagestackboard.hpp"
#include "tritexbutton.hpp"
#include "gfxshapeboard.hpp"
#include "inputstringboard.hpp"

class ProcessSelectChar: public Process
{
    public:
        constexpr static int processID = PROCESSID_SELECTCHAR;
        struct InitArgs {};

    private:
        std::optional<SMQueryCharOK> m_smChar;

    private:
        int m_charAni = 0;
        double m_charAniTime = 0.0;
        uint32_t m_charAniSwitchFrame = 0;

    private:
        Widget m_canvas;

    private:
        TritexButton m_start;
        TritexButton m_create;
        TritexButton m_delete;
        TritexButton m_exit;

    private:
        GfxShapeBoard m_notifyBoardBg;
        MessageStackBoard m_notifyBoard;

    private:
        InputStringBoard m_deleteInput;

    public:
        explicit ProcessSelectChar(InitArgs);

    public:
        ~ProcessSelectChar() override;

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
        void drawChar() const;
        void drawCharName() const;

    private:
        void switchCharGfx();

    private:
        uint32_t charFrameCount() const;
        std::optional<uint32_t> charGfxBaseID() const;

    private:
        uint32_t absFrame() const
        {
            return to_u32(std::lround(m_charAniTime / 200.0));
        }

    private:
        bool hasChar() const
        {
            return m_smChar.has_value() && !m_smChar.value().name.empty();
        }

    private:
        void onStart();
        void onCreate();
        void onDelete();
        void onExit();

    public:
        void on_SM_QUERYCHAROK    (const uint8_t *, size_t);
        void on_SM_QUERYCHARERROR (const uint8_t *, size_t);
        void on_SM_DELETECHAROK   (const uint8_t *, size_t);
        void on_SM_DELETECHARERROR(const uint8_t *, size_t);
        void on_SM_ONLINEOK       (const uint8_t *, size_t);
        void on_SM_ONLINEERROR    (const uint8_t *, size_t);
};
