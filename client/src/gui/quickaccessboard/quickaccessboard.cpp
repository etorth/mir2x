#include <tuple>
#include <utility>
#include "totype.hpp"
#include "mathf.hpp"
#include "invpack.hpp"
#include "pngtexdb.hpp"
#include "progusedb.hpp"
#include "sysconst.hpp"
#include "sdldevice.hpp"
#include "touchrouter.hpp"
#include "processrun.hpp"
#include "widget.hpp"
#include "quickaccessgrid.hpp"
#include "quickaccessboard.hpp"

extern PNGTexDB *g_itemDB;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;

QuickAccessBoard::QuickAccessBoard(
        dir8_t argDir,

        Widget::VarInt argX,
        Widget::VarInt argY,

        ProcessRun *argProc,

        Widget *argParent,
        bool    argAutoDelete)

    : Widget
      {{
          .dir = argDir,

          .x = std::move(argX),
          .y = std::move(argY),

          .w = std::nullopt,
          .h = std::nullopt,

          .attrs
          {
              .inst
              {
                  .show = false, // hide by default
              },
          },

          .parent
          {
              .widget = argParent,
              .autoDelete = argAutoDelete,
          }
      }}

    , m_processRun(argProc)
    , m_bg
      {{
          .texLoadFunc = []{ return g_progUseDB->retrieve(m_texID); },
          .parent{this},
      }}

    , m_buttonClose
      {{
          .x = 263,
          .y = 32,

          .texAniOpt = 0X00000061,

          .onTrigger = [this](Widget *, int)
          {
              setShow(false);
              cancelTouch();
          },

          .parent{this},
      }}

    , m_menuText
      {{
          .initXML = "<layout><par><event id='use'>使用</event><t> </t><event id='takeoff'>取下</event></par></layout>", // tinyxml2 drops a blank between tags, keeps it inside <t>
          .onClickText = [this](const std::unordered_map<std::string, std::string> &attrList, int event)
          {
              if(event == BEVENT_RELEASE){
                  if(const auto id = LayoutBoard::findAttrValue(attrList, "id", nullptr)){
                      onSlotMenuClick(id);
                  }
              }
          },
      }}
{
    for(int slot = 0; slot < 6; ++slot){
        addChild(new QuickAccessGrid
        {
            DIR_UPLEFT,

            getGridLoc(slot).x,
            getGridLoc(slot).y,
            getGridLoc(slot).w,
            getGridLoc(slot).h,

            slot,
            m_processRun,
        },

        true);
    }
}

void QuickAccessBoard::updateDefault(double fUpdateTime)
{
    Widget::updateDefault(fUpdateTime);
    m_menuText.update(fUpdateTime);

    if(m_touchPress.has_value() && SDL_GetTicksNS() >= m_touchPress->pressTime + TouchRouter::LONG_PRESS_TIME){
        openSlotMenu(std::exchange(m_touchPress, std::nullopt).value());
    }
}

void QuickAccessBoard::drawDefault(Widget::ROIMap m) const
{
    Widget::drawDefault(m);
    if(m_slotMenu.has_value()){
        const auto [boxW, boxH] = menuBoxSize();
        g_sdlDevice->fillRectangle(colorf::RGBA(  0,   0,   0, 200), m_slotMenu->x, m_slotMenu->y, boxW, boxH, 5);
        g_sdlDevice->drawRectangle(colorf::RGBA(231, 231, 189, 200), m_slotMenu->x, m_slotMenu->y, boxW, boxH, 5);
        m_menuText.draw({.x=m_slotMenu->x + 10, .y=m_slotMenu->y + 10});
    }
}

bool QuickAccessBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    if(!valid){
        return consumeFocus(false);
    }

    if(m_slotMenu.has_value() && processSlotMenuEvent(event)){
        return consumeFocus(true);
    }

    if(m_buttonClose.processEventParent(event, valid, m)){
        return true;
    }

    // board can be partially out of window, m.x/y is the visible top-left
    const auto startX = m.x - m.ro->x;
    const auto startY = m.y - m.ro->y;

    const auto fnGetSlot = [startX, startY, this](int eventX, int eventY) -> int
    {
        for(int slot = 0; slot < 6; ++slot){
            const auto [gridX, gridY, gridW, gridH] = getGridLoc(slot);
            if(mathf::pointInRectangle(eventX, eventY, startX + gridX, startY + gridY, gridW, gridH)){
                return slot;
            }
        }
        return -1;
    };

    switch(event.type){
        case SDL_EVENT_MOUSE_MOTION:
            {
                // also clears the flags if the button up went to other widgets
                if(!(event.motion.state & SDL_BUTTON_LMASK)){
                    m_dragBoard = false;
                    m_touchPress.reset();
                }

                if(m_touchPress.has_value()){
                    const auto slop = g_sdlDevice->dpToLogical(TouchRouter::SLOP_DP);
                    if(mathf::LDistance2<float>(event.motion.x, event.motion.y, m_touchPress->pressX, m_touchPress->pressY) > slop * slop){
                        const auto press = std::exchange(m_touchPress, std::nullopt).value();
                        m_processRun->requestGrabBelt(press.slot, false);
                    }
                    return consumeFocus(true);
                }

                if(m_dragBoard){
                    moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), Widget::makeROI(0, 0, g_sdlDevice->getWindowLogicalSize()));
                    return consumeFocus(true);
                }
                return consumeFocus(false);
            }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                switch(event.button.button){
                    case SDL_BUTTON_LEFT:
                        {
                            m_dragBoard = false;
                            m_touchPress.reset();

                            const int slot = fnGetSlot(to_d(event.button.x), to_d(event.button.y));
                            const auto grabbedItem = m_processRun->getMyHero()->getInvPack().getGrabbedItem();

                            if(m.in(to_d(event.button.x), to_d(event.button.y))){
                                m_dragBoard = !grabbedItem && (slot < 0 || !m_processRun->getMyHero()->getBelt(slot));
                            }

                            if(slot >= 0){
                                if(grabbedItem){
                                    const auto &ir = DBCOM_ITEMRECORD(grabbedItem.itemID);
                                    if(ir.beltable()){
                                        m_processRun->requestEquipBelt(grabbedItem.itemID, grabbedItem.seqID, slot);
                                    }
                                    else{
                                        m_processRun->getMyHero()->getInvPack().add(grabbedItem);
                                        m_processRun->getMyHero()->getInvPack().setGrabbedItem({});
                                    }
                                }
                                else if(m_processRun->getMyHero()->getBelt(slot)){
                                    if(SDLDevice::touchInput()){
                                        m_touchPress = TouchPress
                                        {
                                            .slot = slot,

                                            .pressX = event.button.x,
                                            .pressY = event.button.y,
                                            .pressTime = event.button.timestamp,
                                        };
                                    }
                                    else{
                                        m_processRun->requestGrabBelt(slot, false);
                                    }
                                }
                            }

                            if(m.in(to_d(event.button.x), to_d(event.button.y))){
                                return consumeFocus(true);
                            }
                            else{
                                return consumeFocus(false);
                            }
                        }
                    case SDL_BUTTON_RIGHT:
                        {
                            if(const int slot = fnGetSlot(to_d(event.button.x), to_d(event.button.y)); slot >= 0){
                                gridConsume(slot);
                            }

                            if(m.in(to_d(event.button.x), to_d(event.button.y))){
                                return consumeFocus(true);
                            }
                            else{
                                return consumeFocus(false);
                            }
                        }
                    default:
                        {
                            return consumeFocus(false);
                        }
                }
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                if(event.button.button == SDL_BUTTON_LEFT){
                    m_dragBoard = false;
                    if(m_touchPress.has_value()){
                        const auto press = std::exchange(m_touchPress, std::nullopt).value();
                        if(event.button.timestamp < press.pressTime + TouchRouter::LONG_PRESS_TIME){
                            gridConsume(press.slot);
                        }
                        else{
                            openSlotMenu(press); // update didn't run in time
                        }
                        return consumeFocus(true);
                    }
                }
                return false;
            }
        case SDL_EVENT_KEY_DOWN:
            {
                if(focus()){
                    if(const auto ch = SDLDeviceHelper::getKeyChar(event, false); ch >= '1' && ch <= '6'){
                        gridConsume(ch - '1');
                    }
                    return consumeFocus(true);
                }
                return consumeFocus(false);
            }
        default:
            {
                return false;
            }
    }
}

void QuickAccessBoard::gridConsume(int slot)
{
    fflassert(slot >= 0, slot);
    fflassert(slot <  6, slot);

    if(const auto &item = m_processRun->getMyHero()->getBelt(slot)){
        InvPack::playItemSoundEffect(item.itemID, true);
        m_processRun->requestConsumeBelt(slot);
    }
}

std::tuple<int, int> QuickAccessBoard::menuBoxSize() const
{
    return
    {
        m_menuText.px() + m_menuText.pw() + 20,
        m_menuText.h()                    + 20,
    };
}

void QuickAccessBoard::openSlotMenu(const TouchPress &press)
{
    if(!m_processRun->getMyHero()->getBelt(press.slot)){
        return;
    }

    const auto [boxW, boxH] = menuBoxSize();
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();

    // beside the finger, not under it
    const int gap = to_d(g_sdlDevice->dpToLogical(24.0f));
    const int pressX = to_d(press.pressX);
    const int pressY = to_d(press.pressY);

    const int boxX = (pressX + gap + boxW <= winW) ? (pressX + gap) : (pressX - gap - boxW);
    const int boxY = pressY - boxH / 2;

    m_slotMenu = SlotMenu
    {
        .slot = press.slot,

        .x = std::max<int>(0, std::min<int>(boxX, winW - boxW)),
        .y = std::max<int>(0, std::min<int>(boxY, winH - boxH)),
    };
}

bool QuickAccessBoard::processSlotMenuEvent(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                break;
            }
        default:
            {
                return false;
            }
    }

    // takes all pointer events while open
    // a press outside closes it and does nothing else

    const auto [eventPX, eventPY] = SDLDeviceHelper::getEventPLoc(event).value();
    const auto [boxW, boxH] = menuBoxSize();

    if(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !mathf::pointInRectangle<int>(eventPX, eventPY, m_slotMenu->x, m_slotMenu->y, boxW, boxH)){
        m_slotMenu.reset();
        return true;
    }

    m_menuText.processEvent(event, true, {.x=m_slotMenu->x + 10, .y=m_slotMenu->y + 10}); // may close the menu
    return true;
}

void QuickAccessBoard::onSlotMenuClick(const std::string &id)
{
    if(!m_slotMenu.has_value()){
        return;
    }

    const auto menu = std::exchange(m_slotMenu, std::nullopt).value();
    if(!m_processRun->getMyHero()->getBelt(menu.slot)){
        return;
    }

    if(id == "use"){
        gridConsume(menu.slot);
    }
    else if(id == "takeoff"){
        m_processRun->requestGrabBelt(menu.slot, true);
    }
}

void QuickAccessBoard::cancelTouch()
{
    m_touchPress.reset();
    m_slotMenu.reset(); // a finger drifting on the menu may be on an action
}
