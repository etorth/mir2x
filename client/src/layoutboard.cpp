#include <cmath>
#include <optional>
#include <algorithm>
#include "colorf.hpp"
#include "fflerror.hpp"
#include "fontexdb.hpp"
#include "layoutboard.hpp"
#include "imeboard.hpp"
#include "sdldevice.hpp"
#include "log.hpp"
#include "mathf.hpp"
#include "strf.hpp"
#include "bevent.hpp"
#include "xmltypeset.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern FontexDB *g_fontexDB;
extern IMEBoard *g_imeBoard;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

LayoutBoard::LayoutBoard(LayoutBoard::InitArgs args)
    : Widget
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),

          .w = [this]
          {
              int maxW = 0;
              for(const auto &node: m_parNodeList){
                  maxW = std::max<int>(maxW, node.margin[2] + node.tpset->fw() + node.margin[3]);
              }

              if(Widget::evalBool(m_canEdit, this)){
                  maxW = std::max<int>(maxW, m_cursorWidth);
              }
              return maxW;
          },

          .h = [this]
          {
              if(empty()){
                  if(Widget::evalBool(m_canEdit, this)){
                      throw fflpanic("editable layout shall have at least one par");
                  }
                  return 0;
              }

              const auto &backNode = m_parNodeList.back();
              /* */ auto lastPerHeight = backNode.tpset->fh();

              if(Widget::evalBool(m_canEdit, this)){
                    lastPerHeight = std::max<int>(lastPerHeight, backNode.tpset->getDefaultFontHeight());
              }
              return backNode.startY + lastPerHeight + backNode.margin[1];
          },

          .attrs
          {
              .type
              {
                  .setSize = false,
              },
          },
          .parent = std::move(args.parent),
      }}

    , m_parNodeConfig
      {
          fflcheck(args.lineWidth, args.lineWidth >= 0),
          fflcheck(args.margin, std::ranges::all_of(std::views::iota(0, 4), [&args](auto i){ return args.margin[i] >= 0; })),

          args.canThrough,
          args.compactLine,

          args.font.id,
          args.font.size,
          args.font.style,

          std::move(args.font.color),
          std::move(args.font.bgColor),

          fflcheck(args.lineAlign, args.lineAlign >= LALIGN_NONE && args.lineAlign < LALIGN_END),
          fflcheck(args.lineSpace, args.lineSpace >= 0),
          fflcheck(args.wordSpace, args.wordSpace >= 0),

          fflcheck(args.lineMargin, std::ranges::all_of(std::views::iota(0, 2), [&args](auto i){ return args.lineMargin[i] >= 0; })),
      }

    , m_cursorClip
      {{
          .w = [this]{ return w(); },
          .h = [this]{ return h(); },

          .drawFunc = [this](const Widget *, int drawDstX, int drawDstY)
          {
              drawCursorBlink(drawDstX, drawDstY);
          },

          .parent{this},
      }}

    , m_canSelect (std::move(args.canSelect))
    , m_canEdit   (std::move(args.canEdit  ))
    , m_imeEnabled(std::move(args.enableIME))

    , m_cursorWidth(args.cursor.width)
    , m_cursorColor(std::move(args.cursor.color))

    , m_onTab(std::move(args.onTab))
    , m_onCR(std::move(args.onCR))
    , m_onCursorMove(std::move(args.onCursorMove))
    , m_eventCB(std::move(args.onClickText))
{
    if(str_haschar(args.initXML)){
        loadXML(args.initXML, args.parLimit);
    }

    if(Widget::evalBool(m_canEdit, this)){
        if(empty()){
            loadXML("<layout><par></par></layout>");
        }

        m_cursorLoc.par = parCount() - 1;
        std::tie(m_cursorLoc.x, m_cursorLoc.y) = m_parNodeList.rbegin()->tpset->lastCursorLoc();
    }
}

void LayoutBoard::updateGfx()
{
    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    for(int parIndex = 0, parTotalCount = parCount(); parIndex < parTotalCount; ++parIndex){
        auto parNodeIter = ithParIterator(parIndex);
        auto xmlNode = parNodeIter->tpset->getXMLNode()->DeepClone(&xmlDoc);

        m_parNodeList.erase(parNodeIter);
        addPar(parIndex, m_parNodeConfig.margin, xmlNode);
    }
}

void LayoutBoard::loadXML(const char *xmlString, size_t parLimit)
{
    fflassert(str_haschar(xmlString));
    m_parNodeList.clear();
    addLayoutXML(0, m_parNodeConfig.margin, xmlString, parLimit);
}

void LayoutBoard::addPar(int loc, const Widget::IntMargin &parMargin, const tinyxml2::XMLNode *node)
{
    if(loc < 0 || loc > parCount()){
        throw fflpanic("invalid location: {}", loc);
    }

    if(!std::ranges::all_of(std::views::iota(0, 4), [&parMargin](auto i){ return parMargin[i] >= 0; })){
        throw fflpanic("invalid margin: {} {} {} {}", parMargin[0], parMargin[1], parMargin[2], parMargin[3]);
    }

    if(!node){
        throw fflpanic("null xml node");
    }

    const auto elemNode = node->ToElement();
    if(!elemNode){
        throw fflpanic("can't cast to XMLElement");
    }

    bool parXML = false;
    for(const char *cstr: {"par", "Par", "PAR"}){
        if(to_sv(elemNode->Name()) == cstr){
            parXML = true;
            break;
        }
    }

    if(!parXML){
        throw fflpanic("not a paragraph node");
    }

    const int lineWidth = [elemNode, this]()
    {
        // even we use default size
        // we won't let it create one-line mode by default
        // user should explicitly note that they want this special mode

        int lineWidth = m_parNodeConfig.lineWidth;
        elemNode->QueryIntAttribute("lineWidth", &lineWidth);

        if(lineWidth >= 0){
            return lineWidth;
        }
        throw fflpanic("invalid line width: {}", lineWidth);
    }();

    const auto lineAlign = [elemNode, this]() -> int
    {
        if(const auto val = elemNode->Attribute("align")){
            if(to_sv(val) == "left"       ) return LALIGN_LEFT;
            if(to_sv(val) == "right"      ) return LALIGN_RIGHT;
            if(to_sv(val) == "center"     ) return LALIGN_CENTER;
            if(to_sv(val) == "justify"    ) return LALIGN_JUSTIFY;
            if(to_sv(val) == "distributed") return LALIGN_DISTRIBUTED;
        }
        return m_parNodeConfig.align;
    }();

    const bool canThrough = [elemNode, this]()
    {
        bool canThrough = m_parNodeConfig.canThrough;
        elemNode->QueryBoolAttribute("canThrough", &canThrough);
        return canThrough;
    }();

    const bool compactLine = [elemNode, this]()
    {
        bool compactLine = m_parNodeConfig.compactLine;
        elemNode->QueryBoolAttribute("compactLine", &compactLine);
        return compactLine;
    }();

    const uint8_t font = [elemNode, this]()
    {
        int font = m_parNodeConfig.font;
        if(const auto val = elemNode->Attribute("font")){
            try{
                font = std::stoi(val);
            }
            catch(...){
                font = g_fontexDB->findFontName(val);
            }
        }

        if(g_fontexDB->hasFont(font)){
            return font;
        }
        return 0;
    }();

    const uint8_t fontSize = [elemNode, this]()
    {
        int fontSize = m_parNodeConfig.fontSize;
        elemNode->QueryIntAttribute("size", &fontSize);

        if(fontSize >= 0 && fontSize < 255){
            return fontSize;
        }
        throw fflpanic("invalid font size: {}", fontSize);
    }();

    const uint8_t fontStyle = m_parNodeConfig.fontStyle; // TODO

    auto fontColor = [elemNode, this]() -> Widget::VarU32
    {
        if(const char *val = elemNode->Attribute("color")){
            return colorf::string2RGBA(val);
        }
        return m_parNodeConfig.fontColor;
    }();

    auto fontBGColor = [elemNode, this]() -> Widget::VarU32
    {
        if(const char *val = elemNode->Attribute("bgcolor")){
            return colorf::string2RGBA(val);
        }
        return m_parNodeConfig.fontBGColor;
    }();

    const int lineSpace = [elemNode, this]()
    {
        int lineSpace = m_parNodeConfig.lineSpace;
        elemNode->QueryIntAttribute("lineSpace", &lineSpace);

        if(lineSpace >= 0){
            return lineSpace;
        }
        throw fflpanic("invalid line space: {}", lineSpace);
    }();

    const int wordSpace = [elemNode, this]()
    {
        int wordSpace = m_parNodeConfig.lineSpace;
        elemNode->QueryIntAttribute("wordSpace", &wordSpace);

        if(wordSpace >= 0){
            return wordSpace;
        }
        throw fflpanic("invalid word space: {}", wordSpace);
    }();

    const auto lineMargin = [elemNode, this]() -> std::array<int, 2>
    {
        auto lineMargin = m_parNodeConfig.lineMargin;
        if(const char *lineMarginStr = elemNode->Attribute("lineMargin")){
            if(std::sscanf(lineMarginStr, "%d:%d", &lineMargin[0], &lineMargin[1]) != 2){
                throw fflpanic("invalid line margin: {}", lineMarginStr);
            }

            if(lineMargin[0] < 0 || lineMargin[1] < 0){
                throw fflpanic("invalid line margin: {} {}", lineMargin[0], lineMargin[1]);
            }
        }
        return lineMargin;
    }();

    auto parNodePtr = std::unique_ptr<XMLTypeset>(new XMLTypeset
    {{
        .lineWidth = lineWidth,
        .lineAlign = lineAlign,
        .canThrough = canThrough,
        .compactLine = compactLine,

        .font
        {
            .id = font,
            .size = fontSize,
            .style = fontStyle,
            .color = std::move(fontColor),
            .bgColor = std::move(fontBGColor),
        },

        .lineSpace = lineSpace,
        .wordSpace = wordSpace,
        .lineMargin = lineMargin,
    }});

    parNodePtr->loadXMLNode(node);
    auto currNode = m_parNodeList.insert(ithParIterator(loc), {-1, parMargin, std::move(parNodePtr)});

    if(currNode == m_parNodeList.begin()){
        currNode->startY = currNode->margin[0];
    }
    else{
        const auto prevNode = std::prev(currNode);
        currNode->startY = prevNode->startY + std::max<int>(prevNode->tpset->fh(), prevNode->tpset->getDefaultFontHeight()) + prevNode->margin[1] + currNode->margin[0];
    }

    const int extraH = std::max<int>(currNode->tpset->fh(), currNode->tpset->getDefaultFontHeight()) + currNode->margin[0] + currNode->margin[1];
    for(auto p = std::next(currNode); p != m_parNodeList.end(); ++p){
        p->startY += extraH;
    }
}

void LayoutBoard::setupStartY(int fromPar)
{
    fflassert(fromPar >= 0, fromPar);
    if(fromPar < parCount()){
        int offsetY = [this, fromPar]
        {
            if(fromPar == 0){
                return 0;
            }

            auto prevNode = std::prev(ithParIterator(fromPar));
            return prevNode->startY + std::max<int>(prevNode->tpset->fh(), prevNode->tpset->getDefaultFontHeight()) + prevNode->margin[1];
        }();

        for(auto par = ithParIterator(fromPar); par != m_parNodeList.end(); ++par){
            offsetY += par->margin[0];
            par->startY = offsetY;

            offsetY += par->margin[1];
            offsetY += std::max<int>(par->tpset->fh(), par->tpset->getDefaultFontHeight());
        }
    }
}

void LayoutBoard::removePar(int loc, int count)
{
    if(loc < 0){
        count += loc;
        loc = 0;
    }

    if(loc >= parCount()){
        return;
    }

    if(count <= 0){
        return;
    }

    if(loc + count > parCount()){
        count = parCount() - loc;
    }

    const auto begin = ithParIterator(loc);
    const auto end   = std::next(begin, count);

    m_parNodeList.erase(begin, end);
    setupStartY(loc);

    if(!Widget::evalBool(m_canEdit, this)){
        return;
    }

    if(empty()){
        clear(); // editable board needs at least one par, same as clear()
        return;
    }

    if(m_cursorLoc.par >= loc + count){
        m_cursorLoc.par -= count;
    }
    else if(m_cursorLoc.par >= loc){
        if(loc > 0){
            m_cursorLoc.par = loc - 1;
            std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->lastCursorLoc();
        }
        else{
            m_cursorLoc.par = 0;
            std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->firstCursorLoc();
        }
    }
}

void LayoutBoard::addParXML(int loc, const Widget::IntMargin &parMargin, const char *xmlString)
{
    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    if(xmlDoc.Parse(xmlString) != tinyxml2::XML_SUCCESS){
        throw fflpanic("parse xml failed: {}", xmlString ? xmlString : "(null)");
    }

    addPar(loc, parMargin, xmlDoc.RootElement());
}

size_t LayoutBoard::addLayoutXML(int loc, const Widget::IntMargin &parMargin, const char *xmlString, size_t parLimit)
{
    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    if(xmlDoc.Parse(xmlString) != tinyxml2::XML_SUCCESS){
        throw fflpanic("parse xml failed: {}", xmlString ? xmlString : "(null)");
    }

    bool layoutXML = false;
    const auto rootElem = xmlDoc.RootElement();

    for(const char *cstr: {"layout", "Layout", "LAYOUT"}){
        if(to_sv(rootElem->Name()) == cstr){
            layoutXML = true;
            break;
        }
    }

    if(!layoutXML){
        throw fflpanic("string is not layout xml");
    }

    if(rootElem->FirstAttribute()){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Layout XML doesn't accept attributes, ignored");
    }

    size_t addedParCount = 0;
    for(auto p = rootElem->FirstChild(); p && (parLimit == 0 || addedParCount < parLimit); p = p->NextSibling()){
        if(!p->ToElement()){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Not an element: %s", p->Value());
            continue;
        }

        bool parXML = false;
        for(const char *cstr: {"par", "Par", "PAR"}){
            if(to_sv(p->Value()) == cstr){
                parXML = true;
                break;
            }
        }

        if(!parXML){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Not a paragraph element: %s", p->Value());
            continue;
        }

        addPar(loc++, parMargin, p);
        addedParCount++;
    }
    return addedParCount;
}

void LayoutBoard::drawDefault(Widget::ROIMap m) const
{
    if(!m.calibrate(this)){
        return;
    }

    const int boardW = w(); // w() scans all pars, evaluate once instead of per par
    const int boardH = h();

    for(const auto &node: m_parNodeList){
        if(node.startY >= m.ro->y + m.ro->h){
            break;
        }

        if(node.startY + node.tpset->fh() <= m.ro->y){
            continue;
        }

        int dstXCrop = m.x;
        int dstYCrop = m.y;
        int srcXCrop = m.ro->x;
        int srcYCrop = m.ro->y;
        int srcWCrop = m.ro->w;
        int srcHCrop = m.ro->h;

        if(!mathf::cropROI(
                    &srcXCrop, &srcYCrop,
                    &srcWCrop, &srcHCrop,
                    &dstXCrop, &dstYCrop,

                    boardW,
                    boardH,

                    node.margin[2], node.startY, node.tpset->fw(), node.tpset->fh())){
            continue;
        }
        node.tpset->draw({.x=dstXCrop, .y=dstYCrop, .ro{srcXCrop - node.margin[2], srcYCrop - node.startY, srcWCrop, srcHCrop}});
    }

    if(Widget::evalBool(m_canEdit, this) && focus()){
        Widget::drawDefault(m); // draw cursor
    }
}

void LayoutBoard::setFont(uint8_t argFont)
{
    m_parNodeConfig.font = argFont;
    updateGfx();
}

void LayoutBoard::setFontSize(uint8_t argFontSize)
{
    m_parNodeConfig.fontSize = argFontSize;
    updateGfx();
}

void LayoutBoard::setFontStyle(uint8_t argFontStyle)
{
    m_parNodeConfig.fontStyle = argFontStyle;
    updateGfx();
}

void LayoutBoard::setFontColor(Widget::VarU32 argFontColor)
{
    m_parNodeConfig.fontColor = std::move(argFontColor);
    updateGfx();
}

void LayoutBoard::setFontBGColor(Widget::VarU32 argFontBGColor)
{
    m_parNodeConfig.fontBGColor = std::move(argFontBGColor);
    updateGfx();
}

void LayoutBoard::setLineWidth(int argLineWidth, const std::array<int, 2> &argLineMargin)
{
    fflassert(argLineMargin[0] >= 0, argLineMargin);
    fflassert(argLineMargin[1] >= 0, argLineMargin);

    m_parNodeConfig.lineWidth = argLineWidth;
    m_parNodeConfig.lineMargin = argLineMargin;

    for(auto &node: m_parNodeList){
        node.tpset->setLineWidth(argLineWidth, argLineMargin);
    }

    setupStartY(0);
    if(Widget::evalBool(m_canEdit, this)){
        std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->cursorOff2Loc(ithParIterator(m_cursorLoc.par)->tpset->cursorLoc2Off(m_cursorLoc.x, m_cursorLoc.y));
        if(m_onCursorMove){
            m_onCursorMove();
        }
    }
}

Widget::ROI LayoutBoard::inkROI() const
{
    std::optional<Widget::ROI> ink;
    const auto fnAdd = [&ink](int x, int y, int w, int h)
    {
        if(w <= 0 || h <= 0){
            return;
        }

        if(!ink.has_value()){
            ink = Widget::ROI{.x = x, .y = y, .w = w, .h = h};
            return;
        }

        const int x0 = std::min<int>(ink->x, x);
        const int y0 = std::min<int>(ink->y, y);
        const int x1 = std::max<int>(ink->x + ink->w, x + w);
        const int y1 = std::max<int>(ink->y + ink->h, y + h);

        ink = Widget::ROI{.x = x0, .y = y0, .w = x1 - x0, .h = y1 - y0};
    };

    for(const auto &node: m_parNodeList){
        fnAdd(node.margin[2] + node.tpset->px(), node.startY + node.tpset->py(), node.tpset->pw(), node.tpset->ph());
    }

    if(Widget::evalBool(m_canEdit, this) && cursorLocValid(m_cursorLoc)){
        const auto [cursorX, cursorY, cursorW, cursorH] = getCursorPLoc();
        fnAdd(cursorX, cursorY, cursorW, cursorH);
    }
    return ink.value_or(Widget::ROI{});
}

bool LayoutBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    if(m_parNodeList.empty()){
        return false;
    }

    switch(event.type){
        case SDL_EVENT_TEXT_INPUT:
            {
                if(!valid || !focus() || !Widget::evalBool(m_canEdit, this)){
                    return false;
                }

                if(const auto ime = imeType(); ime != IME_SYSTEM){
                    throw fflpanic("received valid SDL_EVENT_TEXT_INPUT while system input is not enabled: IME {}", ime);
                }

                if(str_haschar(event.text.text)){
                    const auto addedCount = ithParIterator(m_cursorLoc.par)->tpset->insertUTF8String(m_cursorLoc.x, m_cursorLoc.y, event.text.text);
                    std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->nextCursorLoc(m_cursorLoc.x, m_cursorLoc.y, to_d(addedCount), false);

                    setupStartY(m_cursorLoc.par);

                    if(m_onCursorMove){
                        m_onCursorMove();
                    }
                }

                m_cursorBlink = 0.0;
                return true;
            }
        case SDL_EVENT_KEY_DOWN:
            {
                if(!focus()){
                    return false;
                }

                if(!Widget::evalBool(m_canEdit, this)){
                    return false;
                }

                if(!valid){
                    return false;
                }

                switch(event.key.key){
                    case SDLK_TAB:
                        {
                            if(m_onTab){
                                m_onTab();
                            }
                            return true;
                        }
                    case SDLK_RETURN:
                        {
                            const bool shiftHold = (event.key.mod & SDL_KMOD_LSHIFT) || (event.key.mod & SDL_KMOD_RSHIFT);
                            const bool cbTriggered = m_onCR && m_onCR(shiftHold);

                            if(!cbTriggered){
                                auto currPar = ithParIterator(m_cursorLoc.par);
                                auto  newPar = currPar->tpset->split(m_cursorLoc.x, m_cursorLoc.y);

                                m_parNodeList.insert(currPar, {-1, currPar->margin, std::unique_ptr<XMLTypeset>(newPar)});
                                setupStartY(m_cursorLoc.par);

                                m_cursorLoc.par++;
                                m_cursorLoc.x = 0;
                                m_cursorLoc.y = 0;

                                if(m_onCursorMove){
                                    m_onCursorMove();
                                }
                            }

                            m_cursorBlink = 0.0;
                            return true;
                        }
                    case SDLK_LEFT:
                        {
                            if(m_cursorLoc.x == 0 && m_cursorLoc.y == 0){
                                if(m_cursorLoc.par == 0){
                                }
                                else{
                                    m_cursorLoc.par--;
                                    std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->lastCursorLoc();
                                }
                            }
                            else{
                                std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->prevCursorLoc(m_cursorLoc.x, m_cursorLoc.y, true);
                            }

                            if(m_onCursorMove){
                                m_onCursorMove();
                            }

                            m_cursorBlink = 0.0;
                            return true;
                        }
                    case SDLK_RIGHT:
                        {
                            if(auto par = ithParIterator(m_cursorLoc.par); std::tie(m_cursorLoc.x, m_cursorLoc.y) == par->tpset->lastCursorLoc()){
                                if(m_cursorLoc.par + 1 >= parCount()){
                                }
                                else{
                                    m_cursorLoc.par++;
                                    std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->firstCursorLoc();
                                }
                            }
                            else{
                                std::tie(m_cursorLoc.x, m_cursorLoc.y) = par->tpset->nextCursorLoc(m_cursorLoc.x, m_cursorLoc.y, true);
                            }

                            if(m_onCursorMove){
                                m_onCursorMove();
                            }

                            m_cursorBlink = 0.0;
                            return true;
                        }
                    case SDLK_BACKSPACE:
                        {
                            if(auto currPar = ithParIterator(m_cursorLoc.par); auto tokenLocOpt = currPar->tpset->tokenLocBeforeCursor(m_cursorLoc.x, m_cursorLoc.y)){
                                const auto [tokenX, tokenY] = tokenLocOpt.value();
                                const bool needMoveCursorUp = tokenLocOpt.value() == currPar->tpset->lastTokenLoc() && tokenX == 0;

                                currPar->tpset->deleteToken(tokenX, tokenY, 1);

                                // micmic MS-word, MS-notepad behavior: when deleting the first token of last line
                                //
                                //   (a). if last line has  1 token : move cursor to end of previous line
                                //   (b). if last line has >1 tokens: keep cursor at the beginning of current line
                                //
                                // this behavior is different from vim/nvim
                                // vim/nvim always behaves as (b), no matter how many tokens in the last line

                                if(needMoveCursorUp){
                                    std::tie(m_cursorLoc.x, m_cursorLoc.y) = currPar->tpset->lastCursorLoc();
                                }
                                else{
                                    m_cursorLoc.x = tokenX;
                                    m_cursorLoc.y = tokenY;
                                }
                            }
                            else if(m_cursorLoc.par > 0){
                                auto currPar = ithParIterator(m_cursorLoc.par);
                                auto prevPar = std::prev(currPar);

                                std::tie(m_cursorLoc.x, m_cursorLoc.y) = prevPar->tpset->lastCursorLoc();
                                prevPar->tpset->join(*currPar->tpset, true);

                                m_parNodeList.erase(currPar);
                                m_cursorLoc.par--;
                            }

                            setupStartY(m_cursorLoc.par);

                            if(m_onCursorMove){
                                m_onCursorMove();
                            }

                            m_cursorBlink = 0.0;
                            return true;
                        }
                    case SDLK_ESCAPE:
                        {
                            setFocus(false);
                            return true;
                        }
                    default:
                        {
                            const auto ime = imeType();
                            const char keyChar = SDLDeviceHelper::getKeyChar(event, true);
                            const auto fnInsertString = [this](std::string s)
                            {
                                const auto addedCount = ithParIterator(m_cursorLoc.par)->tpset->insertUTF8String(m_cursorLoc.x, m_cursorLoc.y, s.c_str());
                                std::tie(m_cursorLoc.x, m_cursorLoc.y) = ithParIterator(m_cursorLoc.par)->tpset->nextCursorLoc(m_cursorLoc.x, m_cursorLoc.y, to_d(addedCount), false);

                                setupStartY(m_cursorLoc.par);

                                if(m_onCursorMove){
                                    m_onCursorMove();
                                }
                            };

                            if(ime == IME_SYSTEM){
                                // when System IME is enabled
                                // SDL3 still dispatch SDL_EVENT_KEY_DOWN, need to ignore
                            }

                            else if((ime == IME_EMBEDED) && g_imeBoard->active() && (keyChar >= 'a' && keyChar <= 'z')){
                                g_imeBoard->gainFocus("", str_printf("%c", keyChar), this, [fnInsertString](std::string s)
                                {
                                    fnInsertString(std::move(s));
                                });
                            }
                            else if(keyChar != '\0'){
                                fnInsertString(str_printf("%c", keyChar));
                            }

                            m_cursorBlink = 0.0;
                            return true;
                        }
                }
            }
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                const auto newState = [&event]
                {
                    if(event.type == SDL_EVENT_MOUSE_MOTION) return (event.motion.state & SDL_BUTTON_LMASK)     ? BEVENT_DOWN : BEVENT_ON;
                    else                                     return (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? BEVENT_DOWN : BEVENT_ON;
                }();

                const auto [eventPX, eventPY] = SDLDeviceHelper::getEventPLoc(event).value();
                const auto fnHandleEvent = [&event, newState, eventPX, eventPY, m, this](ParNode *node, bool currValid) -> bool
                {
                    if(!currValid){
                        node->tpset->clearEvent();
                        return false;
                    }

                    const int xOff = eventPX - (m.x + node->margin[2]);
                    const int yOff = eventPY - (m.y + node->startY);

                    const auto [tokenX, tokenY] = node->tpset->locToken(xOff, yOff, true, true);

                    if(!node->tpset->tokenLocValid(tokenX, tokenY)){
                        node->tpset->clearEvent();
                        return false;
                    }

                    const auto leafID = node->tpset->getToken(tokenX, tokenY)->leaf;
                    const auto attrList = node->tpset->leafEvent(leafID);
                    const auto transitRes = node->tpset->transitLeafState(leafID, newState);

                    if(attrList && transitRes.first && m_eventCB){
                        const auto event = bevent::to_event(transitRes.second, newState);
                        const auto click = (event == BEVENT_PRESS || event == BEVENT_RELEASE);

                        if(click
                                && node->tpset->leafSingleClick(leafID)
                                && node->tpset->leafEventCount(leafID, event) > 1){ // skip
                        }
                        else{
                            m_eventCB(*attrList, event);
                        }
                    }

                    node->tpset->clearEvent(leafID);
                    if(!attrList && event.type == SDL_EVENT_MOUSE_MOTION){
                        // it's not an event text, and no click happens
                        // don't take the event
                        return false;
                    }
                    return true;
                };

                bool takeEvent = false;
                for(auto &node: m_parNodeList){
                    takeEvent |= fnHandleEvent(&node, valid && !takeEvent);
                }

                if(valid && !takeEvent && event.type != SDL_EVENT_MOUSE_MOTION){
                    takeEvent = m.in(eventPX, eventPY);
                }

                if(takeEvent){
                    return consumeFocus(true);
                }
                return false;
            }
        default:
            {
                // layout board only handle mouse motion/click events
                // ignore any other unexcepted events

                // for GNOME3 I found sometimes here comes SDL_KEYMAPCHANGED after SDL_EVENT_MOUSE_BUTTON_DOWN
                // need to ignore this event, don't call clearEvent()
                return false;
            }
    }
}

int LayoutBoard::imeType() const
{
    return SDLDeviceHelper::getPlatformIME(Widget::evalInt(m_imeEnabled, this));
}

void LayoutBoard::setFocus(bool argFocus)
{
    Widget::setFocus(argFocus);

    // a read-only board also takes focus when clicked
    // don't start text input for it, on android it pops up the on-screen keyboard
    if(focus() && Widget::evalBool(m_canEdit, this) && (imeType() == IME_SYSTEM)){
        g_sdlDevice->enableSystemIME(id());
    }
    else{
        g_sdlDevice->disableSystemIME(id());
    }
    m_cursorBlink = 0.0;
}

void LayoutBoard::drawCursorBlink(int drawDstX, int drawDstY) const
{
    if(!Widget::evalBool(m_canEdit, this)){
        return;
    }

    if(!cursorLocValid(m_cursorLoc)){
        throw fflpanic("invalid cursor location: par {}, x {}, y {}", m_cursorLoc.par, m_cursorLoc.x, m_cursorLoc.y);
    }

    if(std::fmod(m_cursorBlink, 1000.0) > 500.0){
        return;
    }

    const auto [cursorPX, cursorPY, cursorPW, cursorPH] = getCursorPLoc();
    g_sdlDevice->fillRectangle(colorf::RED + colorf::A_SHF(255), drawDstX + cursorPX, drawDstY + cursorPY, cursorPW, cursorPH);
}

std::string LayoutBoard::getXML() const
{
    std::string xmlString = "<layout>";
    for(const auto &node: m_parNodeList){
        xmlString.append(node.tpset->getXML());
    }

    xmlString.append("</layout>");
    return xmlString;
}

std::string LayoutBoard::getText() const
{
    std::vector<std::string> lines;
    for(const auto &node: m_parNodeList){
        if(node.tpset->empty()){
            lines.push_back({});
        }
        else{
            lines.push_back(node.tpset->getText());
        }
    }
    return str_join(lines, "\n");
}

const char * LayoutBoard::findAttrValue(const std::unordered_map<std::string, std::string> &attrList, const char *key, const char *valDefault)
{
    if(auto p = attrList.find(key); p != attrList.end()){
        return p->second.c_str();
    }
    return valDefault;
}

std::tuple<int, int> LayoutBoard::getCursorOff() const
{
    if(!cursorLocValid(m_cursorLoc)){
        throw fflpanic("invalid cursor location: par {}, x {}, y {}", m_cursorLoc.par, m_cursorLoc.x, m_cursorLoc.y);
    }
    return {m_cursorLoc.par, ithParIterator(m_cursorLoc.par)->tpset->cursorLoc2Off(m_cursorLoc.x, m_cursorLoc.y)};
}

std::tuple<int, int, int> LayoutBoard::getCursorLoc() const
{
    return {m_cursorLoc.par, m_cursorLoc.x, m_cursorLoc.y};
}

std::tuple<int, int, int, int> LayoutBoard::getCursorPLoc() const
{
    if(auto par = ithParIterator(m_cursorLoc.par); par->tpset->empty()){
        const auto [cursorH1, cursorH2] = par->tpset->getDefaultFontHk();
        return
        {
            par->margin[2],
            par->startY,

            m_cursorWidth,
            cursorH1 + cursorH2,
        };
    }

    else{
        const auto [cursorH1, cursorH2] = [this, par] -> std::tuple<int, int>
        {
            if(par->tpset->lineEmpty(m_cursorLoc.y)){
                return par->tpset->getDefaultFontHk();
            }
            return par->tpset->getTokenCursorHk(std::max<int>(m_cursorLoc.x - 1, 0), m_cursorLoc.y);
        }();

        const auto cursorY = par->startY + par->tpset->lineStartY(m_cursorLoc.y) - cursorH1 + 1;
        const auto cursorH = cursorH1 + cursorH2;

        if(par->tpset->lineEmpty(m_cursorLoc.y)){
            return
            {
                par->margin[2],
                cursorY,

                m_cursorWidth,
                cursorH,
            };
        }

        if(m_cursorLoc.x < par->tpset->lineTokenCount(m_cursorLoc.y)){
            const auto tkptr = par->tpset->getToken(m_cursorLoc.x, m_cursorLoc.y);
            return
            {
                par->margin[2] + tkptr->box.state.x - tkptr->box.state.w1,
                cursorY,

                m_cursorWidth,
                cursorH,
            };
        }

        // cursor is after last token
        // we should draw it inside widget
        const auto tkptr = par->tpset->getToken(m_cursorLoc.x - 1, m_cursorLoc.y);
        return
        {
            par->margin[2] + tkptr->box.state.x + tkptr->box.info.w + tkptr->box.state.w2 - m_cursorWidth,
            cursorY,

            m_cursorWidth,
            cursorH,
        };
    }
}
