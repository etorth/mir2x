#include <array>
#include <limits>
#include <string>
#include <utility>
#include "luaf.hpp"
#include "mathf.hpp"
#include "parserf.hpp"
#include "xmlf.hpp"
#include "platform.hpp"
#include "pngtexdb.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "soundeffectdb.hpp"
#include "touchrouter.hpp"
#include "processrun.hpp"
#include "inventoryboard.hpp"
#include "inputstringboard.hpp"

extern ProgUseDB *g_progUseDB;
extern PNGTexDB *g_itemDB;
extern SoundEffectDB *g_seffDB;
extern SDLDevice *g_sdlDevice;

InventoryBoard::InventoryBoard(InventoryBoard::InitArgs args)
    : Widget
      {{
          .x = std::move(args.x),
          .y = std::move(args.y),

          .parent = std::move(args.parent),
      }}

    , m_itemText
      {{
          .lineWidth = 200,
          .lineAlign = LALIGN_JUSTIFY,

          .onClickText = [this](const std::unordered_map<std::string, std::string> &attrList, int event)
          {
              if(event == BEVENT_RELEASE){
                  if(const auto idStr = LayoutBoard::findAttrValue(attrList, "id", nullptr)){
                      onItemMenuClick(std::stoi(idStr)); // ids are written by SDItem::getXMLLayout()
                  }
              }
          },
      }}

    , m_processRun(args.runProc)

    , m_wmdAniBoard
      {{
          .x = 23,
          .y = 14,

          .texAniID = 0X04000010,
          .crossFade = true,

          .parent{this},
      }}

    , m_slider
      {{
          .bar
          {
              .x = 410,
              .y = 63,
              .w = 8,
              .h = [this]{ return 369 - cutH(); },
              .v = true,
          },

          .index = 0,
          .parent{this},
      }}

    , m_sortButton
      {{
          .x = 374,
          .y = 12,

          .texAniOpt = 0X000000C0,

          .onTrigger = [this](Widget *, int)
          {
              m_processRun->getMyHero()->getInvPack().repack();
          },

          .parent{this},
      }}

    , m_closeButton
      {{
          .x = 394,
          .y = [this]{ return 498 - cutH(); },

          .texAniOpt = 0X0000001C,

          .onTrigger = [this](Widget *, int)
          {
              setShow(false);
              m_sdInvOp.clear();
              cancelTouch();
          },

          .parent{this},
      }}

    , m_invOpButton
      {{
          .x = m_invOpButtonX + 3,
          .y = [this]{ return m_invOpButtonY + 3 - cutH(); },

          .texIDFunc = [this](int state) -> TritexButton::AniFrameOpt
          {
              switch(m_sdInvOp.invOp){
                  case INVOP_TRADE : return {0X000000B3U, state - BEVENT_BEGIN};
                  case INVOP_SECURE: return {0X000000B5U, state - BEVENT_BEGIN};
                  case INVOP_REPAIR: return {0X000000B1U, state - BEVENT_BEGIN};
                  case INVOP_STALL : return {0X000000B3U, state - BEVENT_BEGIN};
                  default          : return {0X000000B3U, state - BEVENT_BEGIN}; // use trade gfx, needs it to setup widget size
              }
          },

          .onTrigger = [this](Widget *, int)
          {
              commitInvOp();
          },

          .parent{this},
      }}

    , m_invOpTitle
      {{
          .dir = DIR_NONE,
          .x = 238,
          .y = 25,

          .textFunc = [this] -> std::string
          {
              switch(m_sdInvOp.invOp){
                  case INVOP_NONE  : return "【背包】";
                  case INVOP_TRADE : return "【请选择出售物品】";
                  case INVOP_SECURE: return "【请选择存储物品】";
                  case INVOP_REPAIR: return "【请选择修理物品】";
                  case INVOP_STALL : return "【请选择摆摊物品】";
                  default: return {};
              }
          },

          .parent{this},
      }}

    , m_goldStr
      {{
          .dir = DIR_NONE,
          .x = 132,
          .y = [this]{ return 486 - cutH(); },

          .textFunc = [this] -> std::string
          {
              return str_ksep([this]() -> size_t
              {
                  if(auto p = m_processRun->getMyHero()){
                      return p->getGold();
                  }
                  return 0;
              }(), ',');
          },

          .font
          {
              .color = colorf::RGBA(0XFF, 0XFF, 0X00, 0XFF),
          },

          .parent{this},
      }}

    , m_invOpCostStr
      {{
          .dir = DIR_NONE,
          .x = 132,
          .y = [this]{ return 503 - cutH(); },

          .textFunc = [this]{ return str_ksep(m_invOpCost, ','); },
          .font
          {
              .color = colorf::RGBA(0XFF, 0XFF, 0X00, 0XFF),
          },

          .parent{this},
      }}
{
    setShow(false);
    auto texPtr = g_progUseDB->retrieve(0X0000001B);
    if(!texPtr){
        throw fflpanic("no valid inventory frame texture");
    }

    setW(SDLDeviceHelper::getTextureWidth (texPtr));
    setH([frameH = SDLDeviceHelper::getTextureHeight(texPtr), this]{ return frameH - cutH(); });
}

void InventoryBoard::drawItem(int dstX, int dstY, size_t startRow, const PackBin &bin, uint32_t fillColor) const
{
    if(true
            && bin
            && bin.x >= 0
            && bin.y >= 0
            && bin.w >  0
            && bin.h >  0){

        if(auto texPtr = g_itemDB->retrieve(DBCOM_ITEMRECORD(bin.item.itemID).pkgGfxID | 0X01000000)){
            const int startX = dstX + m_invGridX0;
            const int startY = dstY + m_invGridY0 - startRow * SYS_INVGRIDPH;
            const int  viewX = dstX + m_invGridX0;
            const int  viewY = dstY + m_invGridY0;

            const auto [itemPW, itemPH] = SDLDeviceHelper::getTextureSize(texPtr);
            int drawDstX = startX + bin.x * SYS_INVGRIDPW + (bin.w * SYS_INVGRIDPW - itemPW) / 2;
            int drawDstY = startY + bin.y * SYS_INVGRIDPH + (bin.h * SYS_INVGRIDPH - itemPH) / 2;
            int drawSrcX = 0;
            int drawSrcY = 0;
            int drawSrcW = itemPW;
            int drawSrcH = itemPH;

            if(mathf::cropROI(
                        &drawSrcX, &drawSrcY,
                        &drawSrcW, &drawSrcH,
                        &drawDstX, &drawDstY,

                        drawSrcW,
                        drawSrcH,

                        0, 0, -1, -1,
                        viewX, viewY, SYS_INVGRIDPW * SYS_INVGRIDGW, SYS_INVGRIDPH * gridRows())){
                g_sdlDevice->drawTexture(texPtr, drawDstX, drawDstY, drawSrcX, drawSrcY, drawSrcW, drawSrcH);
            }

            int binGridX = bin.x;
            int binGridY = bin.y;
            int binGridW = bin.w;
            int binGridH = bin.h;

            if(mathf::rectangleOverlapRegion<int>(0, startRow, SYS_INVGRIDGW, gridRows(), binGridX, binGridY, binGridW, binGridH)){
                g_sdlDevice->fillRectangle(fillColor,
                        startX + binGridX * SYS_INVGRIDPW,
                        startY + binGridY * SYS_INVGRIDPH, // startY is for (0, 0), not for (0, startRow)
                        binGridW * SYS_INVGRIDPW,
                        binGridH * SYS_INVGRIDPH);

                if(bin.item.count > 1){
                    const LabelBoard itemCount
                    {{
                        .label = to_u8rawstr(std::to_string(bin.item.count)).c_str(),
                        .font
                        {
                            .id = 1,
                            .size = 10,
                            .color = colorf::RGBA(0XFF, 0XFF, 0X00, 0XFF),
                        },
                    }};
                    itemCount.draw({.dir=DIR_UPRIGHT, .x = startX + (binGridX + binGridW) * SYS_INVGRIDPW, .y = startY + binGridY * SYS_INVGRIDPH - 2 /* pixel adjust */});
                }
            }
        }
    }
}

void InventoryBoard::updateDefault(double fUpdateTime)
{
    m_wmdAniBoard.update(fUpdateTime);
    m_itemText.update(fUpdateTime);

    if(m_touchPress.has_value() && SDL_GetTicksNS() >= m_touchPress->pressTime + TouchRouter::LONG_PRESS_TIME){
        openItemMenu(std::exchange(m_touchPress, std::nullopt).value());
    }
}

void InventoryBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    // board can be partially out of window, m.x/y is the visible top-left
    const auto startOffX = m.x - m.ro->x;
    const auto startOffY = m.y - m.ro->y;

    if(auto texPtr = g_progUseDB->retrieve(0X0000001B)){
        const int roiY0 = m.ro->y;
        const int roiY1 = m.ro->y + m.ro->h;

        if(const int drawY1 = std::min<int>(roiY1, cutY()); roiY0 < drawY1){
            g_sdlDevice->drawTexture(texPtr, m.x, m.y, m.ro->x, roiY0, m.ro->w, drawY1 - roiY0);
        }

        if(const int drawY0 = std::max<int>(roiY0, cutY()); drawY0 < roiY1){
            g_sdlDevice->drawTexture(texPtr, m.x, m.y + drawY0 - roiY0, m.ro->x, drawY0 + cutH(), m.ro->w, roiY1 - drawY0);
        }
    }

    const auto myHeroPtr = m_processRun->getMyHero();
    if(!myHeroPtr){
        return;
    }

    const auto startRow = getStartRow();
    const auto [mousePX, mousePY] = g_sdlDevice->getMousePLoc();
    const auto cursorOnIndex = getPackBinIndex(mousePX - startOffX, mousePY - startOffY);
    for(int i = 0; i < std::ssize(myHeroPtr->getInvPack().getPackBinList()); ++i){
        const auto fillColor = [i, cursorOnIndex, this]() -> uint32_t
        {
            if(i == cursorOnIndex){
                return colorf::WHITE + colorf::A_SHF(48);
            }
            else if(m_sdInvOp.invOp != INVOP_NONE && i == m_selectedIndex){
                return colorf::BLUE + colorf::A_SHF(48);
            }
            else{
                return 0;
            }
        }();
        drawItem(startOffX, startOffY, startRow, myHeroPtr->getInvPack().getPackBinList().at(i), fillColor);
    }

    drawChild(&m_goldStr    , m);
    drawChild(&m_invOpTitle , m);
    drawChild(&m_wmdAniBoard, m);
    drawChild(&m_slider     , m);
    drawChild(&m_closeButton, m);

    if(m_sdInvOp.invOp == INVOP_NONE){
        drawChild(&m_sortButton, m);
    }
    else if(m_selectedIndex >= 0){
        g_sdlDevice->drawTexture(g_progUseDB->retrieve(0X0000B0), startOffX + m_invOpButtonX, startOffY + m_invOpButtonY - cutH());
        drawChild(&m_invOpButton, m);
        if(m_invOpCost >= 0){
            drawChild(&m_invOpCostStr, m);
        }
    }

    if(SDLDevice::touchInput()){
        drawItemMenu();
    }
    else if(cursorOnIndex >= 0){
        drawItemHoverText(myHeroPtr->getInvPack().getPackBinList().at(cursorOnIndex));
    }
}

bool InventoryBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    if(!valid){
        return consumeFocus(false);
    }

    if(m_itemMenu.has_value() && processItemMenuEvent(event)){
        return consumeFocus(true);
    }

    if(m_closeButton.processEventParent(event, valid, m)){
        consumeFocus(false);
        return true;
    }

    if(m_slider.processEventParent(event, valid, m)){
        return true;
    }

    if(m_sdInvOp.invOp == INVOP_NONE){
        if(m_sortButton.processEventParent(event, valid, m)){
            return true;
        }
    }
    else{
        if(m_selectedIndex >= 0 && m_invOpButton.processEventParent(event, valid, m)){
            return true;
        }
    }

    const auto startXOff = m.x - m.ro->x;
    const auto startYOff = m.y - m.ro->y;

    switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_ESCAPE:
                        {
                            setShow(false);
                            setFocus(false);
                            cancelTouch();
                            return true;
                        }
                    default:
                        {
                            return consumeFocus(false);
                        }
                }
            }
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
                        pickUpItem(press.itemID, press.seqID);
                    }
                    return consumeFocus(true);
                }

                if(m_dragBoard){
                    if(const auto par = parent()){
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), par->roi());
                    }
                    else{
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), Widget::makeROI(0, 0, g_sdlDevice->getWindowLogicalSize()));
                    }
                    return consumeFocus(true);
                }
                return consumeFocus(false);
            }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                auto myHeroPtr = m_processRun->getMyHero();
                auto &invPackRef = myHeroPtr->getInvPack();
                auto lastGrabbedItem = invPackRef.getGrabbedItem();

                switch(event.button.button){
                    case SDL_BUTTON_LEFT:
                        {
                            m_dragBoard = false;
                            m_touchPress.reset();

                            if(m.in(to_d(event.button.x), to_d(event.button.y))){
                                const int selectedPackIndex = getPackBinIndex(to_d(event.button.x) - startXOff, to_d(event.button.y) - startYOff);
                                m_dragBoard = (selectedPackIndex < 0) && !lastGrabbedItem;

                                if(m_sdInvOp.invOp == INVOP_NONE){
                                    if(selectedPackIndex >= 0 && SDLDevice::touchInput() && !lastGrabbedItem){
                                        const auto &item = invPackRef.getPackBinList().at(selectedPackIndex).item;
                                        m_touchPress = TouchPress
                                        {
                                            .itemID = item.itemID,
                                            .seqID  = item.seqID,

                                            .pressX = event.button.x,
                                            .pressY = event.button.y,
                                            .pressTime = event.button.timestamp,
                                        };
                                    }
                                    else if(selectedPackIndex >= 0){
                                        auto selectedPackBin = invPackRef.getPackBinList().at(selectedPackIndex);
                                        invPackRef.setGrabbedItem(selectedPackBin.item);
                                        invPackRef.remove(selectedPackBin.item);
                                        if(lastGrabbedItem){
                                            // when swapping
                                            // prefer to use current location to store
                                            invPackRef.add(lastGrabbedItem, selectedPackBin.x, selectedPackBin.y);
                                        }
                                    }
                                    else if(lastGrabbedItem){
                                        const auto [gridX, gridY] = getInvGrid(to_d(event.button.x) - startXOff, to_d(event.button.y) - startYOff);
                                        const auto [gridW, gridH] = InvPack::getPackBinSize(lastGrabbedItem.itemID);
                                        const auto startGridX = gridX - gridW / 2; // can give an invalid (x, y)
                                        const auto startGridY = gridY - gridH / 2;
                                        invPackRef.add(lastGrabbedItem, startGridX, startGridY);
                                        invPackRef.setGrabbedItem({});
                                    }
                                }
                                else{
                                    if(selectedPackIndex >= 0){
                                        m_selectedIndex = selectedPackIndex;
                                        const auto &selectedItem = invPackRef.getPackBinList().at(selectedPackIndex);

                                        if(m_sdInvOp.invOp == INVOP_STALL){
                                            // no npc involved, any item can be put on stall
                                        }
                                        else if(m_sdInvOp.hasType(DBCOM_ITEMRECORD(selectedItem.item.itemID).type)){
                                            m_processRun->sendNPCEvent(m_sdInvOp.uid, SYS_EPDEF, m_sdInvOp.queryTag.c_str(), str_printf("%d:%d", to_d(selectedItem.item.itemID), to_d(selectedItem.item. seqID)).c_str());
                                        }
                                        else{
                                            m_processRun->addCBLog(CBLOG_ERR, u8"只能维修%s", to_cstr(typeListString(m_sdInvOp.typeList)));
                                            m_selectedIndex = -1;
                                            m_invOpCost = -1;
                                        }
                                    }
                                    else{
                                        m_selectedIndex = -1;
                                        m_invOpCost = -1;
                                    }
                                }
                                return consumeFocus(true);
                            }
                            return consumeFocus(false);
                        }
                    case SDL_BUTTON_RIGHT:
                        {
                            if(m.in(to_d(event.button.x), to_d(event.button.y))){
                                if(const int selectedPackIndex = getPackBinIndex(to_d(event.button.x) - startXOff, to_d(event.button.y) - startYOff); selectedPackIndex >= 0){
                                    const auto &packBin = invPackRef.getPackBinList().at(selectedPackIndex);
                                    packBinConsume(packBin);
                                }
                                return consumeFocus(true);
                            }
                            return consumeFocus(false);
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
                            pickUpItem(press.itemID, press.seqID);
                        }
                        else{
                            openItemMenu(press); // update didn't run in time
                        }
                        return consumeFocus(true);
                    }
                }
                return consumeFocus(false);
            }
        case SDL_EVENT_MOUSE_WHEEL:
            {
                const auto [mousePX, mousePY] = g_sdlDevice->getMousePLoc();
                if(mathf::pointInRectangle<int>(mousePX, mousePY, startXOff + m_invGridX0, startYOff + m_invGridY0, SYS_INVGRIDGW * SYS_INVGRIDPW, gridRows() * SYS_INVGRIDPH)){
                    const auto rowCount = getRowCount();
                    if(const auto rows = to_uz(gridRows()); rowCount > rows){
                        m_slider.addValue((to_d(event.wheel.y) > 0 ? -1.0 : 1.0) / (rowCount - rows), false);
                    }
                    return consumeFocus(true);
                }
                return false;
            }
        default:
            {
                return consumeFocus(false);
            }
    }
}

size_t InventoryBoard::getRowCount() const
{
    const auto &packBinList = m_processRun->getMyHero()->getInvPack().getPackBinList();
    if(packBinList.empty()){
        return 0;
    }

    size_t rowCount = 0;
    for(const auto &bin: packBinList){
        rowCount = std::max<size_t>(rowCount, bin.y + bin.h);
    }
    return rowCount;
}

size_t InventoryBoard::getStartRow() const
{
    const size_t rowCount = getRowCount();
    const size_t rows = to_uz(gridRows());

    if(rowCount <= rows){
        return 0;
    }
    return std::lround((rowCount - rows) * m_slider.getValue());
}

int InventoryBoard::cutRows() const
{
    if(MIR2X_PLATFORM_MOBILE){
        const int frameH = SDLDeviceHelper::getTextureHeight(g_progUseDB->retrieve(0X0000001B));
        const int maxH = g_sdlDevice->getWindowLogicalHeight() * 9 / 10;

        if(frameH <= maxH){
            return 0;
        }
        return std::min<int>((frameH - maxH + SYS_INVGRIDPH - 1) / SYS_INVGRIDPH, SYS_INVGRIDGH - 1); // keeps one row at least
    }
    return 0;
}

int InventoryBoard::cutY() const
{
    // on a grid line, half of the rows shown stay above it
    return m_invGridY0 + (gridRows() / 2) * SYS_INVGRIDPH;
}

int InventoryBoard::cutH() const
{
    return cutRows() * SYS_INVGRIDPH;
}

int InventoryBoard::gridRows() const
{
    return SYS_INVGRIDGH - cutRows();
}

int InventoryBoard::getPackBinIndex(int locPDX, int locPDY) const
{
    const auto [gridX, gridY] = getInvGrid(locPDX, locPDY);
    if(gridX < 0 || gridY < 0){
        return -1;
    }

    const auto startRow = getStartRow();
    const auto myHeroPtr = m_processRun->getMyHero();

    const auto &packBinList = myHeroPtr->getInvPack().getPackBinList();
    for(int i = 0; i < std::ssize(packBinList); ++i){
        const auto &bin = packBinList.at(i);
        if(mathf::pointInRectangle<int>(gridX, gridY, bin.x, bin.y - startRow, bin.w, bin.h)){
            return i;
        }
    }
    return -1;
}

std::tuple<int, int> InventoryBoard::getInvGrid(int locPDX, int locPDY) const
{
    const int gridPX0 = m_invGridX0;
    const int gridPY0 = m_invGridY0;

    if(!mathf::pointInRectangle<int>(locPDX, locPDY, gridPX0, gridPY0, SYS_INVGRIDGW * SYS_INVGRIDPW, gridRows() * SYS_INVGRIDPH)){
        return {-1, -1};
    }

    return
    {
        (locPDX - gridPX0) / SYS_INVGRIDPW,
        (locPDY - gridPY0) / SYS_INVGRIDPH,
    };
}

void InventoryBoard::loadItemText(const SDItem &item) const
{
    if(m_itemTextKey == std::make_tuple(item.itemID, item.seqID)){
        return;
    }

    std::unordered_map<int, std::string> params;
    if(SDLDevice::touchInput()){
        if(const auto label = packBinConsumeLabel(item.itemID)){
            params.emplace(SDItem::XML_CONSUME, to_cstr(label));
        }
        params.emplace(SDItem::XML_DROP, to_cstr(u8"丢弃"));
    }

    m_itemText.loadXML(to_cstr(item.getXMLLayout(params).c_str()));
    m_itemTextKey = std::make_tuple(item.itemID, item.seqID);
}

std::tuple<int, int> InventoryBoard::itemTextBoxSize() const
{
    return
    {
        std::max<int>(m_itemText.w(), 200) + 20,
        m_itemText.h() + 20,
    };
}

void InventoryBoard::drawItemHoverText(const PackBin &bin) const
{
    loadItemText(bin.item);

    const auto [mousePX, mousePY] = g_sdlDevice->getMousePLoc();
    const auto [textBoxW, textBoxH] = itemTextBoxSize();

    const auto drawBoardPX = mathf::bound<int>(mousePX, 0, g_sdlDevice->getWindowLogicalWidth () - textBoxW);
    const auto drawBoardPY = mathf::bound<int>(mousePY, 0, g_sdlDevice->getWindowLogicalHeight() - textBoxH);

    g_sdlDevice->fillRectangle(colorf::RGBA(  0,   0,   0, 200), drawBoardPX, drawBoardPY, textBoxW, textBoxH, 5);
    g_sdlDevice->drawRectangle(colorf::RGBA(231, 231, 189, 200), drawBoardPX, drawBoardPY, textBoxW, textBoxH, 5);
    m_itemText.draw({.x=drawBoardPX + 10, .y=drawBoardPY + 10});
}

void InventoryBoard::drawItemMenu() const
{
    if(!m_itemMenu.has_value()){
        return;
    }

    const auto [textBoxW, textBoxH] = itemTextBoxSize();
    g_sdlDevice->fillRectangle(colorf::RGBA(  0,   0,   0, 200), m_itemMenu->x, m_itemMenu->y, textBoxW, textBoxH, 5);
    g_sdlDevice->drawRectangle(colorf::RGBA(231, 231, 189, 200), m_itemMenu->x, m_itemMenu->y, textBoxW, textBoxH, 5);
    m_itemText.draw({.x=m_itemMenu->x + 10, .y=m_itemMenu->y + 10});
}

const PackBin *InventoryBoard::findPackBin(uint32_t itemID, uint32_t seqID) const
{
    for(const auto &bin: m_processRun->getMyHero()->getInvPack().getPackBinList()){
        if(bin.item.itemID == itemID && bin.item.seqID == seqID){
            return &bin;
        }
    }
    return nullptr;
}

void InventoryBoard::pickUpItem(uint32_t itemID, uint32_t seqID)
{
    if(const auto bin = findPackBin(itemID, seqID)){
        const auto item = bin->item; // remove() invalidates bin
        auto &invPack = m_processRun->getMyHero()->getInvPack();

        invPack.setGrabbedItem(item);
        invPack.remove(item);
    }
}

void InventoryBoard::openItemMenu(const TouchPress &press)
{
    const auto bin = findPackBin(press.itemID, press.seqID);
    if(!bin){
        return;
    }

    loadItemText(bin->item);

    const auto [textBoxW, textBoxH] = itemTextBoxSize();
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();

    // beside the finger, not under it
    const int gap = to_d(g_sdlDevice->dpToLogical(24.0f));
    const int pressX = to_d(press.pressX);
    const int pressY = to_d(press.pressY);

    const int boxX = (pressX + gap + textBoxW <= winW) ? (pressX + gap) : (pressX - gap - textBoxW);
    const int boxY = pressY - textBoxH / 2;

    m_itemMenu = ItemMenu
    {
        .itemID = press.itemID,
        .seqID  = press.seqID,

        // top-left stays in window if the menu is bigger, actions are on top
        .x = std::max<int>(0, std::min<int>(boxX, winW - textBoxW)),
        .y = std::max<int>(0, std::min<int>(boxY, winH - textBoxH)),
    };
}

bool InventoryBoard::processItemMenuEvent(const SDL_Event &event)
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
    const auto [textBoxW, textBoxH] = itemTextBoxSize();

    if(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !mathf::pointInRectangle<int>(eventPX, eventPY, m_itemMenu->x, m_itemMenu->y, textBoxW, textBoxH)){
        m_itemMenu.reset();
        return true;
    }

    m_itemText.processEvent(event, true, {.x=m_itemMenu->x + 10, .y=m_itemMenu->y + 10}); // may close the menu
    return true;
}

void InventoryBoard::onItemMenuClick(int action)
{
    if(!m_itemMenu.has_value()){
        return; // PC hover text, or menu closed
    }

    const auto menu = std::exchange(m_itemMenu, std::nullopt).value();
    const auto bin = findPackBin(menu.itemID, menu.seqID);

    if(!bin){
        return;
    }

    switch(action){
        case SDItem::XML_CONSUME:
            {
                packBinConsume(*bin);
                return;
            }
        case SDItem::XML_DROP:
            {
                m_processRun->requestDropItem(bin->item.itemID, bin->item.seqID, bin->item.count);
                return;
            }
        default:
            {
                return;
            }
    }
}

void InventoryBoard::cancelTouch()
{
    m_touchPress.reset();
    m_itemMenu.reset(); // a finger drifting on the menu may be on an action
}

void InventoryBoard::reloadItemText(uint32_t itemID, uint32_t seqID)
{
    if(m_itemTextKey == std::make_tuple(itemID, seqID)){
        m_itemTextKey.reset();
    }
}

const char8_t *InventoryBoard::packBinConsumeLabel(uint32_t itemID)
{
    // same item types as packBinConsume()
    const auto &ir = DBCOM_ITEMRECORD(itemID);
    fflassert(ir);

    for(const auto type: {u8"恢复药水", u8"强化药水", u8"技能书"}){
        if(to_u8sv(ir.type) == type){
            return u8"使用";
        }
    }

    for(const auto type: {u8"头盔", u8"武器", u8"衣服", u8"鞋", u8"项链", u8"手镯", u8"戒指"}){
        if(to_u8sv(ir.type) == type){
            return u8"装备";
        }
    }
    return nullptr;
}

void InventoryBoard::packBinConsume(const PackBin &bin)
{
    const auto &ir = DBCOM_ITEMRECORD(bin.item.itemID);
    fflassert(ir);

    // play item consuming sound effect without server confirmation
    // because for some items like 药水, server won't send back confirmation message

    if(false
            || to_u8sv(ir.type) == u8"恢复药水"
            || to_u8sv(ir.type) == u8"强化药水"
            || to_u8sv(ir.type) == u8"技能书"){
        InvPack::playItemSoundEffect(bin.item.itemID, true);
        m_processRun->requestConsumeItem(bin.item.itemID, bin.item.seqID, 1);
    }

    else if(to_u8sv(ir.type) == u8"头盔"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_HELMET, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_HELMET);
        }
    }

    else if(to_u8sv(ir.type) == u8"武器"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_WEAPON, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_WEAPON);
        }
    }

    else if(to_u8sv(ir.type) == u8"衣服"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_DRESS, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_DRESS);
        }
    }

    else if(to_u8sv(ir.type) == u8"鞋"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_SHOES, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_SHOES);
        }
    }

    else if(to_u8sv(ir.type) == u8"项链"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_NECKLACE, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_NECKLACE);
        }
    }

    else if(to_u8sv(ir.type) == u8"手镯"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_ARMRING0, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            if(!m_processRun->getMyHero()->getWLDesp().wear.getWLItem(WLG_ARMRING0)){
                m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_ARMRING0);
            }
            else{
                m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_ARMRING1);
            }
        }
    }

    else if(to_u8sv(ir.type) == u8"戒指"){
        if(m_processRun->getMyHero()->checkEquip(bin.item, WLG_RING0, true)){
            InvPack::playItemSoundEffect(bin.item.itemID, true);
            if(!m_processRun->getMyHero()->getWLDesp().wear.getWLItem(WLG_RING0)){
                m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_RING0);
            }
            else{
                m_processRun->requestEquipWear(bin.item.itemID, bin.item.seqID, WLG_RING1);
            }
        }
    }
}

void InventoryBoard::clearInvOp()
{
    m_sdInvOp.clear();
    m_selectedIndex = -1;
    m_invOpCost = -1;
}

void InventoryBoard::startInvOp(SDStartInvOp sdSIOP)
{
    m_sdInvOp = std::move(sdSIOP);
    cancelTouch(); // a press in invOp selects the item for npc
}

void InventoryBoard::setInvOpCost(int mode, uint32_t itemID, uint32_t seqID, size_t cost)
{
    fflassert(mode >= INVOP_BEGIN);
    fflassert(mode <  INVOP_END);

    if(m_sdInvOp.invOp != mode){
        return;
    }

    if(m_selectedIndex < 0){
        return;
    }

    const auto myHeroPtr = m_processRun->getMyHero();
    const auto &packBinListCRef = myHeroPtr->getInvPack().getPackBinList();

    if(m_selectedIndex >= to_d(packBinListCRef.size())){
        return;
    }

    const auto &binCRef = packBinListCRef.at(m_selectedIndex);
    if(binCRef.item.itemID != itemID || binCRef.item.seqID != seqID){
        return;
    }

    m_invOpCost = to_d(cost);
}

std::u8string InventoryBoard::typeListString(const std::vector<std::u8string> &typeList)
{
    const auto fnConn = []() -> const char8_t *
    {
        const char8_t * connList[]
        {
            u8"和",
            u8"以及",
            u8"或者",
        };

        return connList[std::rand() % std::extent_v<decltype(connList)>];
    };

    switch(typeList.size()){
        case 0:
            {
                return {};
            }
        case 1:
            {
                return typeList[0];
            }
        case 2:
            {
                return typeList[0] + fnConn() + typeList[1];
            }
        default:
            {
                std::u8string result;
                for(size_t i = 0; i < typeList.size() - 2; ++i){
                    result += typeList[i];
                    result += u8"，";
                }
                return result + *(typeList.rbegin() + 1) + fnConn() + *typeList.rbegin();
            }
    }
}

void InventoryBoard::commitInvOp()
{
    if(m_sdInvOp.invOp == INVOP_NONE){
        return;
    }

    if(m_selectedIndex < 0){
        return;
    }

    const auto &selectedItem = m_processRun->getMyHero()->getInvPack().getPackBinList().at(m_selectedIndex);
    if(!selectedItem){
        return;
    }

    if(m_sdInvOp.invOp == INVOP_STALL){
        commitStallItem(selectedItem.item);
        return;
    }

    if(!m_sdInvOp.hasType(DBCOM_ITEMRECORD(selectedItem.item.itemID).type)){
        return;
    }

    m_processRun->sendNPCEvent(m_sdInvOp.uid, SYS_EPDEF, m_sdInvOp.commitTag.c_str(), str_printf("%d:%d", to_d(selectedItem.item.itemID), to_d(selectedItem.item.seqID)).c_str());
    m_invOpCost = -1;
}

void InventoryBoard::commitStallItem(const SDItem &item)
{
    if(m_processRun->getMyHero()->stallSelling()){
        m_processRun->addCBLog(CBLOG_ERR, u8"摊位已开张，不能再添加物品");
        return;
    }

    const auto &ir = DBCOM_ITEMRECORD(item.itemID);
    fflassert(ir);

    auto inputBoard = dynamic_cast<InputStringBoard *>(m_processRun->getWidget("InputStringBoard"));
    fflassert(inputBoard);

    inputBoard->waitInput(
    {
        .layoutString = to_u8rawstr("<layout>" + xmlf::toParString(item.count > 1 ? "请输入%s的单价" : "请输入%s的价格", to_cstr(ir.name)) + "</layout>"),
        .onAccept = [itemID = item.itemID, seqID = item.seqID, this](std::u8string input)
        {
            if(const auto price = parserf::price(input)){
                m_processRun->requestAddStallItem(itemID, seqID, to_uz(price.value()));
            }
            else{
                m_processRun->addCBLog(CBLOG_ERR, u8"无效的摆摊价格：%s", to_cstr(input));
            }
        },
        .validate = [](const std::string &currentInput, const std::string &newInput)
        {
            return currentInput.size() + newInput.size() <= 19
                && newInput.find_first_not_of("0123456789") == std::string::npos;
        },
    });
}

void InventoryBoard::removeItem(uint32_t itemID, uint32_t seqID, size_t count)
{
    auto grabbedItem = m_processRun->getMyHero()->getInvPack().getGrabbedItem();
    if((itemID == grabbedItem.itemID) && (seqID == grabbedItem.seqID)){
        if(count < grabbedItem.count){
            grabbedItem.count -= count;
            m_processRun->getMyHero()->getInvPack().setGrabbedItem(grabbedItem);
        }
        else{
            m_processRun->getMyHero()->getInvPack().setGrabbedItem({});
        }
    }
    else{
        if(m_itemMenu.has_value() && m_itemMenu->itemID == itemID && m_itemMenu->seqID == seqID){
            m_itemMenu.reset(); // consumed, dropped, or sold
        }

        if(m_selectedIndex >= 0){
            const auto &selectedItem = m_processRun->getMyHero()->getInvPack().getPackBinList().at(m_selectedIndex);
            if(selectedItem.item.itemID == itemID && selectedItem.item.seqID == seqID){
                m_selectedIndex = -1;
            }
        }
        m_processRun->getMyHero()->getInvPack().remove(itemID, seqID, count);
    }
}
