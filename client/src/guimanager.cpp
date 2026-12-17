#include <cmath>
#include "totype.hpp"
#include "fflerror.hpp"
#include "sdldevice.hpp"
#include "imeboard.hpp"
#include "processrun.hpp"
#include "guimanager.hpp"
#include "clientargparser.hpp"

extern IMEBoard *g_imeBoard;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

GUIManager::GUIManager(ProcessRun *argProc)
    : Widget
      {{
          .w = []{ return g_sdlDevice->getWindowLogicalWidth();  },
          .h = []{ return g_sdlDevice->getWindowLogicalHeight(); },
      }}

    , m_processRun(argProc)
    , m_NPCChatBoard
      {
          DIR_UPLEFT,
          0,
          0,
          argProc,
      }

    , m_controlBoard
      {
          argProc,
      }

    // joystick and magic slots in the middle of the two sides, where thumbs are when holding the phone
    // stay there even with the control board on, margins to the window edges are in dp

    , m_joystickBoard
      {
          DIR_LEFT,
          []{ return to_d(std::lround(g_sdlDevice->dpToLogical(16.0f))); },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2; },
          argProc,
      }

    , m_magicSlotBoard
      {
          DIR_RIGHT,
          []{ return g_sdlDevice->getWindowLogicalWidth() - to_d(std::lround(g_sdlDevice->dpToLogical(16.0f))); },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2; },
          argProc,
      }

    // boards open around the window center, they follow it when the window resizes
    // a drag adds an offset, see Widget::moveBy()

    , m_friendChatBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 250; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 250; },
          argProc,
          this,
      }

    , m_horseBoard
      {
          DIR_UPLEFT,
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 128; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 161; },
          argProc,
          this,
      }

    , m_skillBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 180; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 224; },
          argProc,
          this,
      }

    , m_guildBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 297; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 222; },
          argProc,
          this,
      }

    , m_miniMapBoard
      {{
          .proc = argProc,
      }}

    , m_auctionBoard
      {
          argProc,
          this,
      }

    , m_auctionRegisterBoard
      {
          argProc,
          this,
      }

    , m_directTradeBoard
      {{
          .dir = DIR_NONE,
          .x = []{ return g_sdlDevice->getWindowLogicalWidth () / 2; },
          .y = []{ return g_sdlDevice->getWindowLogicalHeight() / 2; },
          .runProc = argProc,
          .parent{this},
      }}

    , m_stallBoard
      {{
          .x = []{ return std::max<int>(0, g_sdlDevice->getWindowLogicalWidth() / 2 - 141 - 282); },
          .y = []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 233; },

          .runProc = argProc,
          .parent{this},
      }}

    , m_heroStateBoard
      {{
          .runProc = argProc,
          .parent{this},
      }}

    , m_purchaseBoard
      {
          argProc,
      }

    , m_teamStateBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 300; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 220; },
          argProc,
          this,
      }

    , m_inventoryBoard
      {{
          .x = []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 141; },
          .y = [this]{ return (g_sdlDevice->getWindowLogicalHeight() - m_inventoryBoard.h()) / 2; }, // h() is smaller on mobile, see InventoryBoard::cutRows()

          .runProc = argProc,
          .parent{this},
      }}

    , m_questStateBoard
      {
          DIR_UPLEFT,
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 145; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 223; },
          argProc,
          this,
      }

    , m_quickAccessBoard
      {
          DIR_NONE,
          []{ return g_sdlDevice->getWindowLogicalWidth () / 2; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2; },
          argProc,
          this,
      }

    , m_myHeroStateBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 164; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 233; },
          argProc,
          this,
      }

    , m_inputStringBoard
      {
          DIR_UPLEFT,
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 179; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 134; },
          false,
      }

    , m_runtimeConfigBoard
      {
          []{ return g_sdlDevice->getWindowLogicalWidth()  / 2 - 255; },
          []{ return g_sdlDevice->getWindowLogicalHeight() / 2 - 234; },

          600,
          480,

          argProc,
          this,
      }

    , m_securedItemListBoard
      {
          0,
          0,
          m_processRun,
          this,
      }
{
    fflassert(m_processRun);
    g_imeBoard->dropFocus();
}

void GUIManager::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    // under all boards, as coveredAt() lets them take the finger first
    if(m_joystickBoard.show()){
        m_joystickBoard.drawRoot({});
    }

    if(m_magicSlotBoard.show()){
        m_magicSlotBoard.drawRoot({});
    }

    m_miniMapBoard.drawRoot({});
    m_NPCChatBoard.drawRoot({});
    m_controlBoard.drawRoot({});

    if(m_purchaseBoard.show()){
        m_purchaseBoard.drawRoot({});
    }

    Widget::drawDefault(m);

    if(m_inputStringBoard.showModal()){
        const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();
        g_sdlDevice->fillRectangle(colorf::RGBA(0, 0, 0, 96), 0, 0, winW, winH);
    }

    if(m_inputStringBoard.show()){
        m_inputStringBoard.drawRoot({});
    }

    if(g_imeBoard->show()){
        g_imeBoard->drawRoot({});
    }
}

void GUIManager::updateDefault(double fUpdateTime)
{
    Widget::updateDefault(fUpdateTime);
    m_purchaseBoard.update(fUpdateTime);
    m_controlBoard.update(fUpdateTime);
    m_NPCChatBoard.update(fUpdateTime);
    m_inputStringBoard.update(fUpdateTime);
    g_imeBoard->update(fUpdateTime);
}

bool GUIManager::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    switch(event.type){
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            {
                afterResize();
                return true;
            }
        default:
            {
                break;
            }
    }

    const bool modalEnabled = m_inputStringBoard.showModal();

    bool tookEvent = false;
    const auto fnProcEventRoot = [&event, &tookEvent](Widget *widget, bool widgetValid)
    {
        if(widget->show()){
            tookEvent |= widget->processEventRoot(event, widgetValid && !tookEvent, {});
        }
    };

    fnProcEventRoot(g_imeBoard, valid);
    fnProcEventRoot(&m_inputStringBoard, valid);

    const bool otherValid = valid && !modalEnabled;
    tookEvent |= Widget::processEventDefault(event, otherValid && !tookEvent, m);

    fnProcEventRoot(&m_purchaseBoard, otherValid);
    fnProcEventRoot(&m_controlBoard , otherValid);
    fnProcEventRoot(&m_NPCChatBoard , otherValid);
    fnProcEventRoot(&m_miniMapBoard , otherValid);

    fnProcEventRoot(&m_magicSlotBoard, otherValid); // under all boards

    return tookEvent || modalEnabled;
}

bool GUIManager::processFinger(const SDL_Event &event)
{
    if(event.type == SDL_EVENT_FINGER_DOWN && coveredAt(to_d(event.tfinger.x), to_d(event.tfinger.y))){
        return false;
    }
    return m_joystickBoard.processFinger(event);
}

bool GUIManager::coveredAt(int x, int y) const
{
    if(m_inputStringBoard.showModal()){
        return true;
    }

    const auto fnCover = [x, y](const Widget *widget)
    {
        return widget->show() && Widget::ROI{widget->dx(), widget->dy(), widget->w(), widget->h()}.in(x, y);
    };

    for(const Widget *widget: std::initializer_list<const Widget *>
    {
        g_imeBoard,
        &m_inputStringBoard,
        &m_purchaseBoard,
        &m_controlBoard,
        &m_NPCChatBoard,
        &m_miniMapBoard,
    }){
        if(fnCover(widget)){
            return true;
        }
    }
    return hasChild(fnCover) != nullptr;
}

Widget *GUIManager::getWidget(const std::string_view &name)
{
    if(name == "InventoryBoard"){
        return &m_inventoryBoard;
    }

    else if(name == "QuickAccessBoard"){
        return &m_quickAccessBoard;
    }

    else if(name == "NPCChatBoard"){
        return &m_NPCChatBoard;
    }

    else if(name == "ControlBoard"){
        return &m_controlBoard;
    }

    else if(name == "JoystickBoard"){
        return &m_joystickBoard;
    }

    else if(name == "MagicSlotBoard"){
        return &m_magicSlotBoard;
    }

    else if(name == "FriendChatBoard"){
        return &m_friendChatBoard;
    }

    else if(name == "HorseBoard"){
        return &m_horseBoard;
    }

    else if(name == "SkillBoard"){
        return &m_skillBoard;
    }

    else if(name == "GuildBoard"){
        return &m_guildBoard;
    }

    else if(name == "MiniMapBoard"){
        return &m_miniMapBoard;
    }

    else if(name == "AuctionBoard"){
        return &m_auctionBoard;
    }

    else if(name == "AuctionRegisterBoard"){
        return &m_auctionRegisterBoard;
    }

    else if(name == "DirectTradeBoard"){
        return &m_directTradeBoard;
    }

    else if(name == "StallBoard"){
        return &m_stallBoard;
    }

    else if(name == "HeroStateBoard"){
        return &m_heroStateBoard;
    }

    else if(name == "TeamStateBoard"){
        return &m_teamStateBoard;
    }

    else if(name == "MyHeroStateBoard"){
        return &m_myHeroStateBoard;
    }

    else if(name == "QuestStateBoard"){
        return &m_questStateBoard;
    }

    else if(name == "PurchaseBoard"){
        return &m_purchaseBoard;
    }

    else if(name == "InputStringBoard"){
        return &m_inputStringBoard;
    }

    else if(name == "RuntimeConfigBoard"){
        return &m_runtimeConfigBoard;
    }

    else if(name == "SecuredItemListBoard"){
        return &m_securedItemListBoard;
    }

    else{
        throw fflvalue(name);
    }
}

void GUIManager::afterResizeDefault()
{
    m_controlBoard.afterResize();
    m_runtimeConfigBoard.onWindowChanged();

    const auto fnSetWidgetPLoc = [this](Widget *widgetPtr)
    {
        const auto moveDX = std::max<int>(widgetPtr->dx() - (w() - widgetPtr->w()), 0);
        const auto moveDY = std::max<int>(widgetPtr->dy() - (h() - widgetPtr->h()), 0);

        // move upper-left
        //
        widgetPtr->moveBy(-moveDX, -moveDY);
    };

    fnSetWidgetPLoc(g_imeBoard);
    fnSetWidgetPLoc(&m_horseBoard);
    fnSetWidgetPLoc(&m_skillBoard);
    fnSetWidgetPLoc(&m_guildBoard);
    fnSetWidgetPLoc(&m_directTradeBoard);
    fnSetWidgetPLoc(&m_stallBoard);
    fnSetWidgetPLoc(&m_heroStateBoard);
    fnSetWidgetPLoc(&m_inventoryBoard);
    fnSetWidgetPLoc(&m_quickAccessBoard);
    fnSetWidgetPLoc(&m_myHeroStateBoard);
    fnSetWidgetPLoc(&m_inputStringBoard);
    fnSetWidgetPLoc(&m_friendChatBoard);
}
