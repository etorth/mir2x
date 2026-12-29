#pragma once
#include <SDL3/SDL.h>
#include "process.hpp"

class ProcessLogo: public Process
{
    public:
        constexpr static int processID = PROCESSID_LOGO;
        struct InitArgs {};

    private:
        const double m_timeR1 = 0.3;
        const double m_timeR2 = 0.3;

    private:
        const double m_fullTime = 5000.0;

    private:
        double m_totalTime = 0.0;

    public:
        explicit ProcessLogo(InitArgs): Process() {}

    public:
        virtual ~ProcessLogo() = default;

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
        double colorRatio() const;
};
