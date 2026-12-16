// inventory class
// server won't store the item place
// it only stores the item weight in total
//
// client can use different strategy to store them
// player has max weight to hold only

#pragma once
#include <tuple>
#include <string>
#include <optional>
#include "widget.hpp"
#include "layoutboard.hpp"
#include "texslider.hpp"
#include "labelboard.hpp"
#include "textboard.hpp"
#include "texaniboard.hpp"
#include "tritexbutton.hpp"

class ProcessRun;
class InventoryBoard: public Widget
{
    private:
        struct InitArgs final
        {
            Widget::VarInt x = 0;
            Widget::VarInt y = 0;

            ProcessRun *runProc {};
            Widget::WADPair parent{};
        };

    private:
        const int m_invGridX0 = 18;
        const int m_invGridY0 = 59;

    private:
        const int m_invOpButtonX = 295;
        const int m_invOpButtonY = 475;

    private:
        int m_invOpCost = -1;
        int m_selectedIndex = -1;

    private:
        bool m_dragBoard = false; // left press landed on empty board space, motion moves the board

    private:
        // mobile, a press on a bag item waits to tell
        //
        //     1. drag past the slop: picks it up
        //     2. release in time   : picks it up
        //     3. hold still        : opens the item menu
        struct TouchPress
        {
            uint32_t itemID = 0;
            uint32_t seqID  = 0;

            float pressX = 0.0f;
            float pressY = 0.0f;
            Uint64 pressTime = 0;
        };

        struct ItemMenu
        {
            uint32_t itemID = 0;
            uint32_t seqID  = 0;

            int x = 0;
            int y = 0;
        };

        std::optional<TouchPress> m_touchPress;
        std::optional<ItemMenu>   m_itemMenu;

    private:
        // PC: hover text of the item under the cursor, never takes events
        // mobile: the item menu, with the actions
        // loaded when the item changes, draw is const
        mutable LayoutBoard m_itemText;
        mutable std::optional<std::tuple<uint32_t, uint32_t>> m_itemTextKey;

    private:
        ProcessRun *m_processRun;

    private:
        SDStartInvOp m_sdInvOp;

    private:
        TexAniBoard m_wmdAniBoard;

    private:
        TexSlider m_slider;

    private:
        TritexButton m_sortButton;
        TritexButton m_closeButton;

    private:
        TritexButton m_invOpButton;
        TextBoard    m_invOpTitle;

    private:
        TextBoard m_goldStr;
        TextBoard m_invOpCostStr;

    public:
        InventoryBoard(InventoryBoard::InitArgs);

    private:
        void drawGold() const;
        void drawInvOpTitle() const;
        void drawItem(int, int, size_t, const PackBin &, uint32_t) const;

    public:
        void updateDefault(double) override;

    public:
        void drawDefault(Widget::ROIMap) const override;

    public:
        bool processEventDefault(const SDL_Event &, bool, Widget::ROIMap) override;

    private:
        // on mobile, cuts whole grid rows out of the middle of the frame, the board stays within 90% of the window height
        // the board's y in [0, cutY()) draws the frame as is, y >= cutY() draws the frame at y + cutH()
        int cutRows() const;
        int cutY() const;
        int cutH() const;
        int gridRows() const; // rows shown, SYS_INVGRIDGH - cutRows()

    private:
        size_t getStartRow() const;
        size_t getRowCount() const;

    private:
        int getPackBinIndex(int, int) const;
        std::tuple<int, int> getInvGrid(int, int) const;

    private:
        void loadItemText(const SDItem &) const;
        std::tuple<int, int> itemTextBoxSize() const;

    private:
        void drawItemHoverText(const PackBin &) const;
        void drawItemMenu() const;

    private:
        const PackBin *findPackBin(uint32_t, uint32_t) const;
        void pickUpItem(uint32_t, uint32_t);

    private:
        void openItemMenu(const TouchPress &);
        bool processItemMenuEvent(const SDL_Event &);
        void onItemMenuClick(int);

    public:
        // drops the pending press and closes the item menu
        // i.e. touch cancelled, a following button up is not a tap
        void cancelTouch();

    private:
        void packBinConsume(const PackBin &);
        static const char8_t *packBinConsumeLabel(uint32_t);

    public:
        void clearInvOp();
        void startInvOp(SDStartInvOp);
        void setInvOpCost(int, uint32_t, uint32_t, size_t);

    public:
        int getInvOp() const
        {
            return m_sdInvOp.invOp;
        }

    private:
        void commitInvOp();
        void commitStallItem(const SDItem &);

    public:
        void removeItem(uint32_t, uint32_t, size_t);

    public:
        // the item changed in place, i.e. repaired, keeps (itemID, seqID)
        // its text reloads at the next draw
        void reloadItemText(uint32_t, uint32_t);

    private:
        static std::u8string typeListString(const std::vector<std::u8string> &typeList);
};
