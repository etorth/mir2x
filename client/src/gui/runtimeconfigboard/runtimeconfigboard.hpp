#pragma once
#include <cstdint>
#include <tuple>
#include <string>
#include <expected>
#include "mathf.hpp"
#include "serdesmsg.hpp"
#include "widget.hpp"
#include "menuboard.hpp"
#include "imageboard.hpp"
#include "gfxresizeboard.hpp"
#include "menubutton.hpp"
#include "checklabel.hpp"
#include "labelboard.hpp"
#include "layoutboard.hpp"
#include "texslider.hpp"
#include "tritexbutton.hpp"
#include "trigfxbutton.hpp"
#include "texsliderbar.hpp"
#include "gfxshapeboard.hpp"
#include "baseframeboard.hpp"
#include "textinput.hpp"
#include "pullmenu.hpp"
#include "sdruntimeconfig.hpp"
#include "labelsliderbar.hpp"
#include "menupage.hpp"
#include "rankinglistboard.hpp"

class ProcessRun;
class RuntimeConfigBoard: public Widget
{
    private:
        friend class LabelSliderBar;
        friend class MenuPage;

    private:
        SDRuntimeConfig m_sdRuntimeConfig;

    private:
        BaseFrameBoard m_frameBoard;

    private:
        GfxShapeBoard m_leftMenuBackground;
        LayoutBoard    m_leftMenu;

    private:
        PullMenu       m_pageSystem_frameRate;
        PullMenu       m_pageSystem_resolution;
        PullMenu       m_pageSystem_scale;
        PullMenu       m_pageSystem_ime;
        LabelSliderBar m_pageSystem_musicSlider;
        LabelSliderBar m_pageSystem_soundEffectSlider;
        MenuPage       m_pageSystem;

    private:
        MenuPage m_pageSocial;

    private:
        MenuPage m_pageGameConfig;

    private:
        RankingListBoard m_rankLevel;
        RankingListBoard m_rankGold;
        MenuPage m_pageRanking;

    private:
        ProcessRun *m_processRun;

    private:
        std::expected<SDServerStatus, uint8_t> m_serverStatus = std::unexpected(SVRSTSERR_NONE);

    public:
        RuntimeConfigBoard(Widget::VarInt, Widget::VarInt, int, int, ProcessRun *, Widget * = nullptr, bool = false);

    public:
        void drawDefault(Widget::ROIMap) const override;

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

    private:
        void doReportRuntimeConfig(int type, std::string key);

    public:
        template<int INDEX, typename... Args> void reportRuntimeConfig(Args && ... args)
        {
            doReportRuntimeConfig(INDEX, SDRuntimeConfigAccessor<INDEX>::keyString(std::forward<Args>(args)...));
        }

    private:
        void applyAudioConfig();
        void updateWindowGeometry(std::optional<std::tuple<int, int>>);

    public:
        uint32_t dropItemRule(uint32_t) const;
        void     setDropItemRule(uint32_t, uint32_t, bool);

    public:
        void setMagicSlot(size_t, uint32_t); // slot, magicID, 0 clears the slot

    public:
        //和平 ->
        //编队 ->
        //行会 ->
        //全体 -> 和平
        int cycleAttackMode();


    private:
        void fixConfig(bool);

    public:
        void setConfig(const SDRuntimeConfig &);
        const SDRuntimeConfig &getConfig() const
        {
            return m_sdRuntimeConfig;
        }

    public:
        void setRankingList(const SDRankingList &);

    public:
        void setServerStatus(std::expected<SDServerStatus, uint8_t>);

    public:
        void onWindowChanged();
};
