#pragma once
#include "widget.hpp"
#include "minimapboard.hpp"
#include "horseboard.hpp"
#include "gui/skillboard/skillboard.hpp"
#include "gui/auctionboard/auctionboard.hpp"
#include "gui/auctionboard/auctionregisterboard.hpp"
#include "gui/directtradeboard/directtradeboard.hpp"
#include "gui/stallboard/stallboard.hpp"
#include "gui/herostateboard/herostateboard.hpp"
#include "guildboard.hpp"
#include "gui/npcchatboard/npcchatboard.hpp"
#include "gui/friendchatboard/friendchatboard.hpp"
#include "gui/controlboard/controlboard.hpp"
#include "gui/joystickboard/joystickboard.hpp"
#include "gui/magicslotboard/magicslotboard.hpp"
#include "gui/purchaseboard/purchaseboard.hpp"
#include "gui/teamstateboard/teamstateboard.hpp"
#include "inventoryboard.hpp"
#include "queststateboard.hpp"
#include "gui/quickaccessboard/quickaccessboard.hpp"
#include "gui/myherostateboard/myherostateboard.hpp"
#include "inputstringboard.hpp"
#include "gui/runtimeconfigboard/runtimeconfigboard.hpp"
#include "secureditemlistboard.hpp"

class ProcessRun;
class GUIManager: public Widget
{
    private:
        ProcessRun *m_processRun;

    private:
        NPCChatBoard m_NPCChatBoard;
        ControlBoard m_controlBoard;
        JoystickBoard m_joystickBoard;
        MagicSlotBoard m_magicSlotBoard;

    private:
        FriendChatBoard m_friendChatBoard;

    private:
        HorseBoard m_horseBoard;
        SkillBoard m_skillBoard;
        GuildBoard m_guildBoard;
        MiniMapBoard m_miniMapBoard;
        AuctionBoard m_auctionBoard;
        AuctionRegisterBoard m_auctionRegisterBoard;
        DirectTradeBoard m_directTradeBoard;
        StallBoard m_stallBoard;
        HeroStateBoard m_heroStateBoard;
        PurchaseBoard m_purchaseBoard;
        TeamStateBoard m_teamStateBoard;
        InventoryBoard m_inventoryBoard;
        QuestStateBoard m_questStateBoard;
        QuickAccessBoard m_quickAccessBoard;
        MyHeroStateBoard m_myHeroStateBoard;
        InputStringBoard m_inputStringBoard;
        RuntimeConfigBoard m_runtimeConfigBoard;
        SecuredItemListBoard m_securedItemListBoard;

    public:
        GUIManager(ProcessRun *);

    public:
        void updateDefault(double) override;

    public:
        void drawDefault(Widget::ROIMap) const override;

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

    public:
        bool processFinger(const SDL_Event &);

    private:
        bool coveredAt(int, int) const; // if a shown widget above the joystick covers the point

    public:
        Widget *getWidget(const std::string_view &);

    public:
        const Widget *getWidget(const std::string_view &name) const
        {
            return const_cast<GUIManager *>(this)->getWidget(name);
        }

    private:
        void afterResizeDefault() override;
};
