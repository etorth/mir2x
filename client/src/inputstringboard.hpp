#pragma once
#include <vector>
#include <cstdint>
#include "widget.hpp"
#include "itemflex.hpp"
#include "imageboard.hpp"
#include "gfxcropboard.hpp"
#include "gfxdupboard.hpp"
#include "inputline.hpp"
#include "layoutboard.hpp"
#include "tritexbutton.hpp"
#include "gfxshapeboard.hpp"
#include "radioselector.hpp"

class InputStringBoard: public Widget
{
    public:
        struct InitArgs final
        {
            Widget::VarDir dir = DIR_UPLEFT;

            Widget::VarInt x = 0;
            Widget::VarInt y = 0;

            bool security = false;

            Widget::InstAttrs attrs {};
            Widget::WADPair  parent {};
        };

    public:
        struct WaitInputArgs final
        {
            std::u8string layoutString {};
            bool security = false;
            bool modal    = false;
            int  ime      = IME_DISABLE; // ignored when security is set

            std::function<void(std::u8string)>            onAccept = nullptr;
            std::function<void()>                         onReject = nullptr;
            std::function<bool(std::string, std::string)> validate = nullptr;
        };

    private:
        std::function<void(std::u8string)> m_onAccept;
        std::function<void()> m_onReject;

    private:
        bool m_modal = false;
        int  m_ime   = IME_DISABLE;

    private:
        ImageBoard m_bg;

    private:
        GfxCropBoard m_bgUp;
        GfxDupBoard  m_bgMiddle;
        GfxCropBoard m_bgDown;

    private:
        LayoutBoard m_textInfo;
        Widget      m_textInfoInk; // only the ink of m_textInfo, w() keeps the whole line width even for a short left-aligned prompt

    private:
        RadioSelector *m_choice = nullptr;

    private:
        // m_textInfoInk and m_choice
        // then centered in the dark area of 0X07000000
        ItemFlex m_flex;

    private:
        GfxShapeBoard m_inputBg;
        InputLine m_input;

    private:
        TritexButton m_yesButton;
        TritexButton m_nopButton;
        ItemFlex     m_buttonFlex;

    public:
        InputStringBoard(InputStringBoard::InitArgs);

    private:
        void acceptInput();

    private:
        void resetChoice();
        void buildChoice(const std::vector<std::u8string> &, size_t);

    public:
        size_t selectedChoice() const;

    public:
        void clear()
        {
            m_input.clear();
        }

    public:
        bool showModal() const
        {
            return show() && m_modal;
        }

    public:
        void waitInput(InputStringBoard::WaitInputArgs);
        void waitChoice(std::u8string, std::vector<std::u8string>, bool, std::function<void(size_t)>, std::function<void()> = {});

    public:
        void updateChoices(std::vector<std::u8string>, size_t);
};
