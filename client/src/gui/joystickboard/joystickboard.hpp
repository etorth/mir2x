#pragma once
#include <tuple>
#include <cstdint>
#include <optional>
#include <SDL3/SDL.h>
#include "widget.hpp"

// android and iOS virtual joystick, driven by fingers from TouchRouter, never by mouse events
// the base and knob are drawn smaller than their textures

class ProcessRun;
class JoystickBoard: public Widget
{
    private:
        constexpr static uint32_t m_baseTexID = 0X00003000;
        constexpr static uint32_t m_knobTexID = 0X00003001;

    private:
        constexpr static int m_baseSize = 160;
        constexpr static int m_knobSize =  50; // textures are 384 and 120

    private:
        // the knob center stays within this distance to the base center
        constexpr static int m_knobRange = (m_baseSize - m_knobSize) / 2;

    private:
        ProcessRun *m_processRun;

    private:
        std::optional<SDL_FingerID> m_finger;

    private:
        // knob center relative to the base center
        int m_knobX = 0;
        int m_knobY = 0;

    public:
        JoystickBoard(Widget::VarDir,
                Widget::VarInt,
                Widget::VarInt,

                ProcessRun *);

    public:
        bool processFinger(const SDL_Event &);

    public:
        // direction of the knob, and if it's pushed far enough to run
        std::optional<std::tuple<int, bool>> getMoveDir() const;

    protected:
        void drawDefault(Widget::ROIMap) const override;

    private:
        void setKnob(float, float);
};
