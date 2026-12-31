#include <cmath>
#include <ranges>
#include <tuple>
#include <memory>
#include <vector>
#include <numeric>
#include <iterator>
#include <cstring>
#include <algorithm>
#include "client.hpp"
#include "cerealf.hpp"
#include "serdesmsg.hpp"
#include "clientmsg.hpp"
#include "actionnode.hpp"
#include "dbcomid.hpp"
#include "clientmonster.hpp"
#include "uidf.hpp"
#include "mathf.hpp"
#include "pathf.hpp"
#include "raiitimer.hpp"
#include "sysconst.hpp"
#include "parserf.hpp"
#include "log.hpp"
#include "mapbindb.hpp"
#include "pngtexdb.hpp"
#include "progusedb.hpp"
#include "bgmusicdb.hpp"
#include "soundeffectdb.hpp"
#include "sdldevice.hpp"
#include "touchrouter.hpp"
#include "clientargparser.hpp"
#include "processrun.hpp"
#include "clientluamodule.hpp"
#include "clientpathfinder.hpp"
#include "messagestackboard.hpp"
#include "gui/npcchatboard/npcchatboard.hpp"
#include "modalstringboard.hpp"
#include "fflerror.hpp"
#include "totype.hpp"
#include "gui/skillboard/skillboard.hpp"
#include "gui/herostateboard/herostateboard.hpp"
#include "gui/quickaccessboard/quickaccessboard.hpp"
#include "gui/stallboard/stallboard.hpp"
#include "inventoryboard.hpp"
#include "lochashtable.hpp"
#include "clienttaodog.hpp"
#include "clienttaoskeleton.hpp"
#include "clienttaoskeletonext.hpp"
#include "localserver.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern PNGTexDB *g_mapDB;
extern MapBinDB *g_mapBinDB;
extern SDLDevice *g_sdlDevice;
extern ProgUseDB *g_progUseDB;
extern BGMusicDB *g_bgmDB;
extern SoundEffectDB *g_seffDB;
extern PNGTexDB *g_itemDB;
extern MessageStackBoard *g_notifyBoard;
extern ClientArgParser *g_clientArgParser;
extern std::unique_ptr<LocalServer> g_localServer;

ProcessRun::ProcessRun(InitArgs initArgs)
    : Process(std::nullopt)
    , m_myHeroUID(initArgs.smOnlineOK.uid)
    , m_luaModule(this)
    , m_defaultChatPeer
      {
          .id = uidf::getPlayerDBID(initArgs.smOnlineOK.uid),
          .name = initArgs.smOnlineOK.name.as_rawcstr(),
          .despvar = SDChatPeerPlayerVar
          {
              .gender = to_bool(initArgs.smOnlineOK.gender),
              .job = initArgs.smOnlineOK.job,
          },
      }

    , m_coList([&smOOK = initArgs.smOnlineOK, this]
      {
          // prepare MyHero in m_coList
          // make sure getMyHero() always possible

          // preload mapBin
          // because MyHero::ctor() checks processRun->mapBin
          preloadMapBin(smOOK.mapUID);

          // cannot initialize m_coList using initializer_list
          // because mapped type is std::unique_ptr<ClientCreature>, which is non-copyable

          std::remove_cvref_t<decltype(this->m_coList)> coList;
          coList.insert_or_assign(smOOK.uid, std::unique_ptr<ClientCreature>(new MyHero
          {
              smOOK.uid,
              to_bool(smOOK.gender),
              smOOK.job,
              this,
              ActionStand
              {
                  .direction = DIR_DOWN,
                  .x = smOOK.action.x,
                  .y = smOOK.action.y,
              },
          }));
          return coList;
      }())

    , m_mousePixlLoc{{.font{.color = colorf::RGBA(0XFF, 0X00, 0X00, 0X00)}}}
    , m_mouseGridLoc{{.font{.color = colorf::RGBA(0XFF, 0X00, 0X00, 0X00)}}}
    , m_teamFlag{{.texAniID = 0X00000210}}
    , m_guiManager(this)
{
    loadMap(initArgs.smOnlineOK.mapUID, initArgs.smOnlineOK.action.x, initArgs.smOnlineOK.action.y);
    RegisterUserCommand();
}

void ProcessRun::update(double fUpdateTime)
{
    m_accuUpdateTime += fUpdateTime;

    updateMouseFocus();
    m_teamFlag.update(fUpdateTime);
    m_aniTimer.update(std::lround(fUpdateTime));

    m_guiManager.update(fUpdateTime);
    m_delayCmdQ.exec();

    for(auto p = m_strikeGridList.begin(); p != m_strikeGridList.end();){
        if(hres_tstamp().to_msec() > p->second + 1000){
            p = m_strikeGridList.erase(p);
        }
        else{
            p++;
        }
    }

    getMyHero()->update(fUpdateTime);

    for(auto p = m_coList.begin(); p != m_coList.end();){
        if(p->second.get() == getMyHero()){
            ++p;
            continue;
        }

        if(p->second->visible() && getMyHero()->inViewRange(p->second.get())){
            if(p->second->lastActive() + 5000 < SDL_GetTicks() && p->second->lastQuerySelf() + 5000 < SDL_GetTicks()){
                p->second->querySelf();
            }
            p->second->update(fUpdateTime);
            ++p;
        }
        else{
            p = m_coList.erase(p);
        }
    }

    for(auto p = m_fixedLocMagicList.begin(); p != m_fixedLocMagicList.end();){
        if((*p)->update(fUpdateTime)){
            p = m_fixedLocMagicList.erase(p);
        }
        else{
            ++p;
        }
    }

    for(auto p = m_followUIDMagicList.begin(); p != m_followUIDMagicList.end();){
        if((*p)->update(fUpdateTime)){
            p = m_followUIDMagicList.erase(p);
        }
        else{
            ++p;
        }
    }

    for(auto p = m_ascendStrList.begin(); p != m_ascendStrList.end();){
        if((*p)->ratio() < 1.00){
            (*p)->update(fUpdateTime);
            ++p;
        }
        else{
            p = m_ascendStrList.erase(p);
        }
    }

    centerMyHero();

    m_starRatio = std::fmod(m_starRatio + 0.05, 2.50);
    m_iconRatio = std::fmod(m_iconRatio + 0.05, 1.00);

    if(const auto currTick = SDL_GetTicks(); m_lastPingDone && (m_lastPingTick + 10ULL * 1000 < currTick)){
        m_lastPingDone = false;
        m_lastPingTick = currTick;

        CMPing cmP;
        std::memset(&cmP, 0, sizeof(cmP));

        cmP.Tick = currTick;
        g_client->send({CM_PING, cmP});
    }
}

uint64_t ProcessRun::getFocusUID(int focusType, bool allowMyHero) const
{
    switch(focusType){
        case FOCUS_MOUSE:
            {
                const auto [mouseWinPX, mouseWinPY] = g_sdlDevice->getMousePLoc();
                const auto mousePX = mouseWinPX + m_viewX;
                const auto mousePY = mouseWinPY + m_viewY;

                if(auto coPtr = findUID(m_focusUIDTable[FOCUS_MOUSE]); coPtr && coPtr->canFocus(mousePX, mousePY)){
                    return m_focusUIDTable[FOCUS_MOUSE];
                }

                ClientCreature *focusCOPtr = nullptr;
                for(const auto &[uid, coPtr]: m_coList){
                    if((uid == getMyHeroUID()) && !allowMyHero){
                        continue;
                    }

                    if(!coPtr->canFocus(mousePX, mousePY)){
                        continue;
                    }

                    if(!focusCOPtr || focusCOPtr->y() < coPtr->y()){
                        focusCOPtr = coPtr.get();
                    }
                }
                return focusCOPtr ? focusCOPtr->UID() : 0;
            }
        case FOCUS_MAGIC:
        case FOCUS_FOLLOW:
        case FOCUS_ATTACK:
            {
                return m_focusUIDTable[focusType];
            }
        default:
            {
                throw fflvalue(focusType, allowMyHero);
            }
    }
}

void ProcessRun::setFocusUID(int focusType, uint64_t uid)
{
    switch(focusType){
        case FOCUS_MAGIC:
        case FOCUS_FOLLOW:
        case FOCUS_ATTACK:
            {
                m_focusUIDTable[focusType] = uid;
                return;
            }
        default:
            {
                throw fflpanic("invalid focus type: {}", focusType);
            }
    }
}

void ProcessRun::draw() const
{
    SDLDeviceHelper::RenderNewFrame newFrame;
    const int x0 = mathf::bound<int>(-SYS_OBJMAXW + (m_viewX - 2 * SYS_MAPGRIDXP) / SYS_MAPGRIDXP,                                    0, m_mir2xMapData.w());
    const int y0 = mathf::bound<int>(-SYS_OBJMAXH + (m_viewY - 2 * SYS_MAPGRIDYP) / SYS_MAPGRIDYP,                                    0, m_mir2xMapData.h());
    const int x1 = mathf::bound<int>(+SYS_OBJMAXW + (m_viewX + 2 * SYS_MAPGRIDXP + g_sdlDevice->getWindowLogicalWidth() ) / SYS_MAPGRIDXP, 0, m_mir2xMapData.w());
    const int y1 = mathf::bound<int>(+SYS_OBJMAXH + (m_viewY + 2 * SYS_MAPGRIDYP + g_sdlDevice->getWindowLogicalHeight()) / SYS_MAPGRIDYP, 0, m_mir2xMapData.h());

    drawTile(x0, y0, x1, y1);

    // ground objects
    for(int y = y0; y <= y1; ++y){
        for(int x = x0; x <= x1; ++x){
            drawObject(x, y, OBJD_GROUND, false);
        }
    }

    if(g_clientArgParser->drawTranspGrid){
        for(const auto &entry: DBCOM_MAPRECORD(mapID()).switchList){
            for(int tpy = entry.y; tpy < entry.y + entry.h; ++tpy){
                for(int tpx = entry.x; tpx < entry.x + entry.w; ++tpx){
                    if(true
                            && m_mir2xMapData.validC(tpx, tpy)
                            && mathf::pointInRectangle(tpx, tpy, x0, y0, x1 - x0 + 1, y1 - y0 + 1)){
                        g_sdlDevice->fillRectangle(colorf::RGBA(0XFF, 0, 0, 100), tpx * SYS_MAPGRIDXP - m_viewX, tpy * SYS_MAPGRIDYP - m_viewY, SYS_MAPGRIDXP, SYS_MAPGRIDYP);
                    }
                }
            }
        }
    }

    // over ground object
    for(int y = y0; y <= y1; ++y){
        for(int x = x0; x <= x1; ++x){
            drawObject(x, y, OBJD_OVERGROUND0, false);
            drawObject(x, y, OBJD_OVERGROUND1, false);
        }
    }

    // draw ground ash, ice mark etc.
    // should be draw immediately before dead actors, like over-ground objects
    for(const auto &p: m_fixedLocMagicList){
        if(p->checkMagic(u8"魔法特效_火焰灰烬", u8"运行")){
            dynamic_cast<FireAshEffect_RUN *>(p.get())->drawGroundAsh(m_viewX, m_viewY, colorf::WHITE + colorf::A_SHF(150));
        }

        if(p->checkMagic(u8"冰沙掌", u8"运行")){
            dynamic_cast<IceThrust_RUN *>(p.get())->drawGroundIce(m_viewX, m_viewY, colorf::WHITE + colorf::A_SHF(150));
        }
    }

    // draw dead actors
    // dead actors are shown before all active actors
    for(auto &p: m_coList){
        p.second->draw(m_viewX, m_viewY, 0);
    }

    drawGroundItem(x0, y0, x1, y1);

    const auto coLocList = [this]()
    {
        LocHashTable<std::vector<ClientCreature *>> table;
        for(auto &p: m_coList){
            table[p.second->location()].push_back(p.second.get());
        }
        return table;
    }();

    const auto fireWallList = [this]()
    {
        LocHashTable<std::vector<FixedLocMagic *>> table;
        for(auto &p: m_fixedLocMagicList){
            if(p->getGfxEntry()->onGround){
                table[{p->x(), p->y()}].push_back(p.get());
            }
        }
        return table;
    }();

    // over ground objects
    for(int y = y0; y <= y1; ++y){
        for(int x = x0; x <= x1; ++x){
            drawObject(x, y, OBJD_OVERGROUND0, false);
        }

        for(int x = x0; x <= x1; ++x){
            if(auto p = fireWallList.find({x, y}); p != fireWallList.end()){
                for(auto magicPtr: p->second){
                    magicPtr->drawViewOff(m_viewX, m_viewY, colorf::WHITE_A255);
                }
            }

            if(auto p = m_strikeGridList.find({x, y}); p != m_strikeGridList.end()){
                if(hres_tstamp().to_msec() <= p->second + 1000){
                    g_sdlDevice->fillRectangle(colorf::RED + colorf::A_SHF(96), x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY, SYS_MAPGRIDXP, SYS_MAPGRIDYP);
                }
            }

            if(auto p = coLocList.find({x, y}); p != coLocList.end()){
                for(auto creaturePtr: p->second){
                    if(!(creaturePtr && creaturePtr->location() == std::make_tuple(x, y))){
                        throw fflpanic("invalid creature location table");
                    }

                    if(!creaturePtr->alive()){
                        continue;
                    }

                    int focusMask = 0;
                    for(int f = FOCUS_BEGIN; f < FOCUS_END; ++f){
                        if(getFocusUID(f) == creaturePtr->UID()){
                            focusMask |= (1 << f);
                        }
                    }
                    creaturePtr->draw(m_viewX, m_viewY, focusMask);
                }

                if(g_clientArgParser->drawCreatureCover){
                    SDLDeviceHelper::EnableRenderColor enableColor(colorf::RGBA(0, 0, 255, 128));
                    SDLDeviceHelper::EnableRenderBlendMode enableBlendMode(SDL_BLENDMODE_BLEND);
                    g_sdlDevice->fillRectangle(x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY, SYS_MAPGRIDXP, SYS_MAPGRIDYP);
                }
            }
        }

        for(int x = x0; x <= x1; ++x){
            drawObject(x, y, OBJD_OVERGROUND1, false);
        }
    }

    if(g_clientArgParser->fillMapBlockGrid){
        for(int y = y0; y <= y1; ++y){
            for(int x = x0; x <= x1; ++x){
                if(!(m_mir2xMapData.validC(x, y) && m_mir2xMapData.cell(x, y).land.canThrough())){
                    g_sdlDevice->fillRectangle(colorf::YELLOW + colorf::A_SHF(127), x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY, SYS_MAPGRIDXP, SYS_MAPGRIDYP);
                }
            }
        }
    }

    if(g_clientArgParser->drawMapGrid){
        const int gridX0 = m_viewX / SYS_MAPGRIDXP;
        const int gridY0 = m_viewY / SYS_MAPGRIDYP;

        const int gridX1 = (m_viewX + g_sdlDevice->getWindowLogicalWidth ()) / SYS_MAPGRIDXP;
        const int gridY1 = (m_viewY + g_sdlDevice->getWindowLogicalHeight()) / SYS_MAPGRIDYP;

        SDLDeviceHelper::EnableRenderColor drawColor(colorf::RGBA(0, 255, 0, 128));
        for(int x = gridX0; x <= gridX1; ++x){
            g_sdlDevice->drawLine(x * SYS_MAPGRIDXP - m_viewX, 0, x * SYS_MAPGRIDXP - m_viewX, g_sdlDevice->getWindowLogicalHeight());
        }

        for(int y = gridY0; y <= gridY1; ++y){
            g_sdlDevice->drawLine(0, y * SYS_MAPGRIDYP - m_viewY, g_sdlDevice->getWindowLogicalWidth(), y * SYS_MAPGRIDYP - m_viewY);
        }
    }

    // draw all rotating stars
    // notify players that there is somethig to check
    drawRotateStar(x0, y0, x1, y1);

    // draw magics
    for(auto &p: m_fixedLocMagicList){
        if(!p->getGfxEntry()->onGround){
            p->drawViewOff(m_viewX, m_viewY, colorf::WHITE_A255);
        }
    }

    for(auto &p: m_followUIDMagicList){
        if(!p->done()){
            p->drawViewOff(m_viewX, m_viewY, colorf::WHITE_A255);
        }
    }

    if(m_drawMagicKey){
        int magicKeyOffX = 0;
        for(const auto &[magicID, magicKey]: dynamic_cast<const SkillBoard *>(this->getWidget("SkillBoard"))->getConfig().getMagicKeyList()){
            if(const auto iconGfx = SkillBoard::getMagicIconGfx(magicID); iconGfx && iconGfx->magicIcon != SYS_U32NIL){
                if(auto texPtr = g_progUseDB->retrieve(iconGfx->magicIcon + to_u32(0X00001000))){
                    const auto texW = SDLDeviceHelper::getTextureWidth(texPtr);
                    g_sdlDevice->drawTexture(texPtr, magicKeyOffX, 0);
                    drawMagicCoolDown(magicID, magicKeyOffX, 0, texW, false);
                    magicKeyOffX += texW;
                }
            }
        }
    }

    if(getMyHero()->getSDBuffIDListOpt().has_value()){
        constexpr int buffIconDrawW = 30;
        constexpr int buffIconDrawH = 30;
        int buffIconOffX = g_sdlDevice->getWindowLogicalWidth() - buffIconDrawW;

        if(auto boardPtr = getWidget("MiniMapBoard"); boardPtr->show()){
            buffIconOffX -= boardPtr->w();
        }

        for(const auto id: getMyHero()->getSDBuffIDListOpt().value().idList | std::views::reverse){
            const auto &br = DBCOM_BUFFRECORD(id);
            fflassert(br);

            if(br.icon.gfxID != SYS_U32NIL){
                if(auto iconTexPtr = g_progUseDB->retrieve(br.icon.gfxID)){
                    const auto [texW, texH] = SDLDeviceHelper::getTextureSize(iconTexPtr);
                    g_sdlDevice->drawTexture(iconTexPtr, buffIconOffX, 0, buffIconDrawW, buffIconDrawH, 0, 0, texW, texH);
                    buffIconOffX -= buffIconDrawW;
                }
            }
        }
    }

    for(auto p: m_ascendStrList){
        p->draw(m_viewX, m_viewY);
    }

    // draw underlay at the bottom
    // there is one pixel transparent rectangle
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();
    g_sdlDevice->fillRectangle(colorf::RGBA(0, 0, 0, 0), 0, winH - 4, winW, 4);

    if(getMyHero()->dead().value_or(false)){
        g_sdlDevice->fillRectangle(colorf::RGBA(128, 0, 0, 64), 0, 0, winW, winH);
    }

    m_guiManager.drawRoot({});
    if(const auto selectedItemID = getMyHero()->getInvPack().getGrabbedItem().itemID){
        if(const auto &ir = DBCOM_ITEMRECORD(selectedItemID)){
            if(auto texPtr = g_itemDB->retrieve(ir.pkgGfxID | 0X01000000)){
                const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
                const auto [ptrX, ptrY] = [this]() -> std::tuple<int, int>
                {
                    if(SDLDevice::touchInput() && m_touchItemLoc.has_value()){
                        return {to_d(std::get<0>(m_touchItemLoc.value())), to_d(std::get<1>(m_touchItemLoc.value()))};
                    }
                    return g_sdlDevice->getMousePLoc();
                }();
                g_sdlDevice->drawTexture(texPtr, ptrX - texW / 2, ptrY - texH / 2);
            }
        }
    }

    switch(m_cursorState){
        case CURSOR_TEAMFLAG:
            {
                const auto [mouseX, mouseY] = g_sdlDevice->getMousePLoc();
                m_teamFlag.draw({.dir = DIR_NONE, .x = mouseX, .y = mouseY});
                break;
            }
        default:
            {
                break;
            }
    }

    // draw message stack board
    if(false){
        const int w = std::max<int>(g_notifyBoard->w() + 10, 160);
        const int h = g_notifyBoard->h();
        const int x = 0;
        const int y = g_sdlDevice->getWindowLogicalHeight() - h - 133;

        g_sdlDevice->fillRectangle(colorf::GREEN + colorf::A_SHF(180), x, y, w, h);
        g_sdlDevice->drawRectangle(colorf::BLUE  + colorf::A_SHF(255), x, y, w, h);
        g_notifyBoard->draw({.x=x, .y=y});
    }

    if(g_clientArgParser->drawMouseLocation){
        drawMouseLocation();
    }

    if(getRuntimeConfig<RTCFG_SHOWFPS>()){
        drawFPS();
    }
}

void ProcessRun::processEvent(const SDL_Event &event)
{
    // gui system requires a minimum size to prevent internal assertion failures
    // if the size is too small, reset it here and return immediately without processing of gui system

    switch(event.type){
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            {
                const auto rtcfgBoard = dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"));
                const auto windowScale = SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE>(rtcfgBoard->getConfig());

                const auto [pixelW, pixelH] = g_sdlDevice->getWindowSize();
                const auto [minPixelW, minPixelH] = SDLDeviceHelper::fromWindowLogicalSize({SDLDevice::WINDOW_MIN_LOGICAL_W, SDLDevice::WINDOW_MIN_LOGICAL_H}, windowScale);

                if(pixelW < minPixelW || pixelH < minPixelH){
                    // this schedules another window size change event
                    // then will not shortcut the event and it goes through so RuntimeConfigBoard can update windows size by it
                    g_sdlDevice->setWindowSize({std::max<int>(pixelW, minPixelW), std::max<int>(pixelH, minPixelH)});
                    return;
                }
                break;
            }
        default:
            {
                break;
            }
    }

    if(processTouchItem(event)){
        return;
    }

    const bool handEmpty = !getMyHero()->getInvPack().getGrabbedItem();
    const bool tookEvent = m_guiManager.processEventRoot(event, true, {});
    m_guiManager.purge();

    if(handEmpty){
        beginTouchItemPickUp(event);
    }

    if(tookEvent){
        return;
    }

    if(getMyHero()->dead().value_or(true)){
        return;
    }

    if(processStallBarEvent(event)){
        return;
    }

    switch(event.type){
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            {
                m_leftHoldMove = false;
                break;
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                if(event.button.button == SDL_BUTTON_LEFT){
                    m_leftHoldMove = false;
                }
                break;
            }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                const auto [mouseGridX, mouseGridY] = fromPLoc2Grid(to_d(event.button.x), to_d(event.button.y));
                switch(event.button.button){
                    case SDL_BUTTON_LEFT:
                        {
                            const auto leftHoldMove = (!getRuntimeConfig<RTCFG_点击右键移动>()) && (m_cursorState == CURSOR_DEFAULT);
                            const auto uid = getFocusUID(FOCUS_MOUSE, true);

                            if(uid && !(leftHoldMove && uid == getMyHeroUID())){
                                switch(m_cursorState){
                                    case CURSOR_DEFAULT:
                                        {
                                            const auto forceAttack = to_boolint(SDL_GetModState() & SDL_KMOD_SHIFT);
                                            switch(uidf::getUIDType(uid)){
                                                case UID_MON:
                                                    {
                                                        // mobile: one tap selects the magic target, a quick second tap also attacks it
                                                        if(SDLDevice::touchInput()){
                                                            setFocusUID(FOCUS_MAGIC, uid);
                                                            if(event.button.clicks < 2){
                                                                break;
                                                            }
                                                        }

                                                        setFocusUID(FOCUS_ATTACK, uid);
                                                        trackAttack(true, uid);
                                                        break;
                                                    }
                                                case UID_PLY:
                                                    {
                                                        if(SDLDevice::touchInput() && uid != getMyHeroUID()){
                                                            setFocusUID(FOCUS_MAGIC, uid); // to heal or buff
                                                        }

                                                        if(forceAttack && uid != getMyHeroUID()){
                                                            setFocusUID(FOCUS_ATTACK, uid);
                                                            trackAttack(true, uid);
                                                        }
                                                        break;
                                                    }
                                                case UID_NPC:
                                                    {
                                                        if(!forceAttack){
                                                            sendNPCEvent(uid, {}, SYS_ENTER);
                                                        }
                                                        break;
                                                    }
                                                default:
                                                    {
                                                        break;
                                                    }
                                            }
                                            break;
                                        }
                                    case CURSOR_TEAMFLAG:
                                        {
                                            if(uidf::isPlayer(uid)){
                                                requestJoinTeam(uid);
                                                setCursor(CURSOR_DEFAULT);
                                            }
                                            break;
                                        }
                                    default:
                                        {
                                            break;
                                        }
                                }
                            }

                            else if(const auto grabbedItem = getMyHero()->getInvPack().getGrabbedItem(); grabbedItem){
                                requestDropItem(grabbedItem.itemID, grabbedItem.seqID, grabbedItem.count);
                            }

                            else if(m_mir2xMapData.validC(mouseGridX, mouseGridY) && !getGroundItemIDList(mouseGridX, mouseGridY).empty() && !getMyHero()->onHorse()){
                                // for small map becasue hero may be forced to put in center
                                // then there are some grid on screen are actually invalid, skip them
                                getMyHero()->emplaceAction(ActionPickUp
                                {
                                    .speed = SYS_DEFSPEED,
                                    .x = mouseGridX,
                                    .y = mouseGridY,
                                });
                            }

                            else if(m_mir2xMapData.cell(mouseGridX, mouseGridY).land.canMine() && DBCOM_ITEMRECORD(getMyHero()->getWLItem(WLG_WEAPON).itemID).equip.weapon.mine && !getMyHero()->onHorse()){
                                getMyHero()->emplaceAction(ActionMine
                                {
                                    .speed = SYS_DEFSPEED,
                                    .x = mouseGridX,
                                    .y = mouseGridY,
                                });
                            }

                            else if(leftHoldMove){
                                m_leftHoldMove = true;
                                beginHoldMove();
                            }
                            break;
                        }
                    case SDL_BUTTON_RIGHT:
                        {
                            switch(m_cursorState){
                                case CURSOR_NONE:
                                    {
                                        break;
                                    }
                                case CURSOR_DEFAULT:
                                    {
                                        if(SDL_GetModState() & SDL_KMOD_CTRL){
                                            if(const auto uid = getFocusUID(FOCUS_MOUSE); uidf::isPlayer(uid)){
                                                dynamic_cast<HeroStateBoard *>(getWidget("HeroStateBoard"))->inspect(uid);
                                                break;
                                            }
                                        }

                                        // in mir2ei how human moves
                                        // 1. client send motion request to server
                                        // 2. client put motion lock to human
                                        // 3. server response with "+GOOD" or "+FAIL" to client
                                        // 4. if "+GOOD" client will release the motion lock
                                        // 5. if "+FAIL" client will use the backup position and direction

                                        setFocusUID(FOCUS_ATTACK, 0);
                                        setFocusUID(FOCUS_FOLLOW, 0);

                                        if(auto nUID = getFocusUID(FOCUS_MOUSE)){
                                            setFocusUID(FOCUS_FOLLOW, nUID);
                                            m_leftHoldMove = false;
                                        }

                                        else if(const auto [x, y, direction] = getMyHero()->actionStartGLoc(); getRuntimeConfig<RTCFG_点击右键移动>() && mathf::LDistance2(x, y, mouseGridX, mouseGridY)){
                                            getMyHero()->moveTo(mouseGridX, mouseGridY);
                                        }
                                        break;
                                    }
                                default:
                                    {
                                        setCursor(CURSOR_DEFAULT);
                                        break;
                                    }
                            }
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                break;
            }
        case SDL_EVENT_KEY_DOWN:
            {
                switch(event.key.key){
                    case SDLK_TAB:
                        {
                            requestPickUp();
                            break;
                        }
                    default:
                        {
                            if(event.key.mod & (SDL_KMOD_LALT | SDL_KMOD_RALT)){
                                switch(SDLDeviceHelper::getKeyChar(event, false)){
                                    case 'e':
                                        {
                                            g_client->requestExit();
                                            break;
                                        }
                                    case 'f':
                                        {
                                            g_sdlDevice->flipWindowFullscreen();
                                            break;
                                        }
                                    case 'h':
                                        {
                                            const auto attackMode = dynamic_cast<RuntimeConfigBoard *>(getWidget("RuntimeConfigBoard"))->cycleAttackMode();
                                            addCBLog(CBLOG_SYS, u8"攻击模式：%s", to_cstr(attackModeName(attackMode)));
                                            break;
                                        }
                                    case 'm':
                                        {
                                            requestMount(!getMyHero()->onHorse());
                                            break;
                                        }
                                    default:
                                        {
                                            break;
                                        }
                                }
                            }
                            else if(const auto key = SDLDeviceHelper::getKeyChar(event, false); key >= '1' && key <= '6'){
                                dynamic_cast<QuickAccessBoard *>(getWidget("QuickAccessBoard"))->gridConsume(key - '1');
                            }
                            else{
                                checkMagicSpell(event);
                            }
                            break;
                        }
                }
                break;
            }
        default:
            {
                break;
            }
    }
}

std::tuple<int, int> ProcessRun::getMouseGLoc() const
{
    const auto [mousePX, mousePY] = g_sdlDevice->getMousePLoc();
    return fromPLoc2Grid(mousePX, mousePY);
}

void ProcessRun::preloadMapBin(uint64_t newMapUID)
{
    if(auto mapBinPtr = g_mapBinDB->retrieve(uidf::getMapID(newMapUID))){
        m_mapUID = newMapUID;
        m_mir2xMapData = *mapBinPtr;
    }
    else{
        throw fflpanic("failed to preload mapBin for mapUID: {}", newMapUID);
    }
}

void ProcessRun::loadMap(uint64_t newMapUID, int centerGX, int centerGY)
{
    fflassert(uidf::isMap(newMapUID));

    const auto lastMapUID = mapUID();
    ModalStringBoard loadStringBoard;

    const auto fnUpdateLoadRatio = [&loadStringBoard, newMapUID](int ratio)
    {
        const std::string mapName = to_cstr(DBCOM_MAPRECORD(uidf::getMapID(newMapUID)).name);
        loadStringBoard.loadXML(str_printf
        (
            u8R"###( <layout>                                                    )###""\n"
            u8R"###(     <par align="center">加载地图<t color="red">%s</t></par> )###""\n"
            u8R"###(     <par align="center">完成<t color="red">%%%d</t></par>   )###""\n"
            u8R"###( </layout>                                                   )###""\n",

            mapName.substr(0, mapName.find('_')).c_str(),
            mathf::bound<int>(ratio, 0, 100)
        ));
        loadStringBoard.drawScreen(true);
    };

    g_sdlDevice->stopSoundEffect();
    fnUpdateLoadRatio(0);
    {
        if(uidf::getMapID(lastMapUID) == uidf::getMapID(newMapUID)){
            m_mapUID = newMapUID;
        }
        else{
            preloadMapBin(newMapUID);
        }

        m_groundItemIDList.clear();
        if(m_safeZoneList.mapUID != newMapUID){
            m_safeZoneList.clear();
        }
        fnUpdateLoadRatio(40);

        const int winW = 1200;
        const int winH = 1200;

        const int x0 = mathf::bound<int>(centerGX - winW / 2 / SYS_MAPGRIDXP - SYS_OBJMAXW, 0, m_mir2xMapData.w());
        const int x1 = mathf::bound<int>(centerGX + winW / 2 / SYS_MAPGRIDXP + SYS_OBJMAXW, 0, m_mir2xMapData.w());
        const int y0 = mathf::bound<int>(centerGY - winH / 2 / SYS_MAPGRIDYP - SYS_OBJMAXH, 0, m_mir2xMapData.h());
        const int y1 = mathf::bound<int>(centerGY + winH / 2 / SYS_MAPGRIDYP + SYS_OBJMAXH, 0, m_mir2xMapData.h());

        int lastRatio = 0;
        int doneGridCount = 0;
        const int totalGridCount = (y1 - y0 + 1) * (x1 - x0 + 1);

        for(int y = y0; y < y1; ++y){
            for(int x = x0; x <= x1; ++x){
                if(m_mir2xMapData.validC(x, y)){
                    if((x % 2 == 0) && (y % 2 == 0)){
                        if(const auto &tile = m_mir2xMapData.tile(x, y); tile.valid){
                            g_mapDB->retrieve(tile.texID);
                        }
                    }

                    for(const int i: {0, 1}){
                        if(const auto &obj = m_mir2xMapData.cell(x, y).obj[i]; obj.valid){
                            g_mapDB->retrieve(obj.texID);
                        }
                    }
                }

                if(const auto currRatio = to_d(std::lround(to_f(doneGridCount++ * (100 - 40)) / totalGridCount)); currRatio > lastRatio){
                    lastRatio = currRatio;
                    fnUpdateLoadRatio(40 + currRatio);
                }
            }
        }
    }

    fnUpdateLoadRatio(100);
    if(auto boardPtr = dynamic_cast<MiniMapBoard *>(getWidget("MiniMapBoard"))){
        if(!boardPtr->getMiniMapTexture()){
            addCBLog(CBLOG_ERR, u8"没有可用的地图"); // don't need to flip minimap show explicitly
        }
    }

    if(const auto newBGMIDOpt = DBCOM_MAPRECORD(uidf::getMapID(newMapUID)).bgmID; m_bgmID != newBGMIDOpt){
        m_bgmID = newBGMIDOpt;
        g_sdlDevice->stopBGM();

        if(m_bgmID.has_value()){
            g_sdlDevice->playBGM(g_bgmDB->retrieve(m_bgmID.value()));
        }
    }
}

void ProcessRun::resetSafeZoneEdge()
{
    std::erase_if(m_fixedLocMagicList, [](const auto &magicPtr)
    {
        return dynamic_cast<SafeZoneEdge_RUN *>(magicPtr.get()) != nullptr;
    });

    if(m_safeZoneList.mapUID != mapUID() || m_safeZoneList.zone.empty()){
        return;
    }

    for(const auto &[x, y]: m_safeZoneList.zone.edgeGridList(to_d(m_mir2xMapData.w()), to_d(m_mir2xMapData.h()))){
        if(groundValid(x, y)){
            m_fixedLocMagicList.push_back(std::make_unique<SafeZoneEdge_RUN>(x, y));
        }
    }
}

void ProcessRun::relocateMyHero(uint64_t newMapUID, int x, int y, int direction)
{
    // directly assign a stand motion to myhero and skip all location validation
    // caller should flush or drop myhero's pending motions before calling

    m_leftHoldMove = false;
    if(newMapUID != mapUID()){
        loadMap(newMapUID, x, y);
        dynamic_cast<MiniMapBoard *>(getWidget("MiniMapBoard"))->onSwitchMap();

        auto myHeroPtr = std::move(m_coList.at(m_myHeroUID));
        m_coList.clear();
        m_coList[m_myHeroUID] = std::move(myHeroPtr);

        m_fixedLocMagicList.clear();
        m_followUIDMagicList.clear();
        m_ascendStrList.clear();

        resetSafeZoneEdge();
    }

    dynamic_cast<Hero *>(m_coList.at(m_myHeroUID).get())->jumpLoc(x, y, direction); // don't use getMyHero(), dead myhero may be invisible
    m_actionBlocker.clear();

    centerMyHero();
}

int ProcessRun::checkPathGrid(int argX, int argY) const
{
    if(!m_mir2xMapData.validC(argX, argY)){
        return PF_NONE;
    }

    if(!m_mir2xMapData.cell(argX, argY).land.canThrough()){
        return PF_OBSTACLE;
    }

    // a summon playing its spawn animation isn't created yet, but it's there on the server
    for(const auto &[uid, loc]: m_actionBlocker){
        if(loc == std::make_tuple(argX, argY)){
            return PF_OCCUPIED;
        }
    }

    // we should take EndX/EndY, not X()/Y() as occupied
    // because server only checks EndX/EndY, if we use X()/Y() to request move it just fails

    bool locked = false;
    for(auto &p: m_coList){
        if(p.second && p.second->currMotion()->endLoc() == std::make_tuple(argX, argY)){
            return PF_OCCUPIED;
        }

        // also where its last queued motion ends, the server has it there already
        // e.g. a monster's move waits behind its current attack, which still ends elsewhere

        if(const auto creature = dynamic_cast<const CreatureMovable *>(p.second.get())){
            if(const auto endGLoc = creature->motionEndGLoc().at(2); std::get<0>(endGLoc) == argX && std::get<1>(endGLoc) == argY){
                return PF_OCCUPIED;
            }
        }

        if(!locked
                && p.second->x() == argX
                && p.second->y() == argY){
            locked = true;
        }
    }
    return locked ? PF_LOCKED : PF_FREE;
}

bool ProcessRun::canMove(bool checkGround, int checkCreature, int argX, int argY) const
{
    switch(const auto pfGrid = checkPathGrid(argX, argY)){
        case PF_FREE:
            {
                return true;
            }
        case PF_OBSTACLE:
        case PF_NONE:
            {
                return checkGround ? false : true;
            }
        case PF_OCCUPIED:
        case PF_LOCKED:
            {
                switch(checkCreature){
                    case 0:
                    case 1:
                        {
                            return true;
                        }
                    case 2:
                        {
                            return false;
                        }
                    default:
                        {
                            throw fflvalue(checkCreature);
                        }
                }
            }
        default:
            {
                throw fflvalue(checkGround, checkCreature, argX, argY, pfGrid);
            }
    }
}

bool ProcessRun::canMove(bool checkGround, int checkCreature, int srcX, int srcY, int dstX, int dstY) const
{
    return oneStepCost(nullptr, checkGround, checkCreature, srcX, srcY, DIR_BEGIN, dstX, dstY).value_or(-1.00) >= 0.0;
}

std::optional<double> ProcessRun::oneStepCost(const ClientPathFinder *finder, bool checkGround, int checkCreature, int srcX, int srcY, int srcDir, int dstX, int dstY) const
{
    fflassert(checkCreature >= 0, checkCreature);
    fflassert(checkCreature <= 2, checkCreature);

    int hopSize = -1;
    switch(mathf::LDistance2(srcX, srcY, dstX, dstY)){
        case  1:
        case  2: hopSize = 1; break;
        case  4:
        case  8: hopSize = 2; break;
        case  9:
        case 18: hopSize = 3; break;
        case  0: return .0;
        default: return {};
    }

    double gridExtraPen = 0.00;
    const auto hopDir = pathf::getOffDir(srcX, srcY, dstX, dstY);

    for(int stepSize = 1; stepSize <= hopSize; ++stepSize){
        const auto [currX, currY] = pathf::getFrontGLoc(srcX, srcY, hopDir, stepSize);
        switch(const auto pfGrid = finder ? finder->getGrid(currX, currY) : this->checkPathGrid(currX, currY)){
            case PF_FREE:
                {
                    break;
                }
            case PF_LOCKED:
            case PF_OCCUPIED:
                {
                    switch(checkCreature){
                        case 0:
                            {
                                break;
                            }
                        case 1:
                            {
                                gridExtraPen += 100.00;
                                break;
                            }
                        case 2:
                            {
                                return {};
                            }
                        default:
                            {
                                throw fflvalue(checkCreature);
                            }
                    }
                    break;
                }
            case PF_NONE:
            case PF_OBSTACLE:
                {
                    if(checkGround){
                        return {};
                    }

                    gridExtraPen += 10000.00;
                    break;
                }
            default:
                {
                    throw fflvalue(currX, currY, pfGrid);
                }
        }
    }

    return 1.00 + hopSize * 0.10 + gridExtraPen + pathf::getDirAbsDiff(srcDir, hopDir) * 0.01;
}

bool ProcessRun::luaCommand(const char *luaCmdString)
{
    if(!luaCmdString){
        return false;
    }

    const auto callResult = m_luaModule.execString("%s", luaCmdString);
    if(callResult.valid()){
        return true;
    }

    const auto fnReplaceTabChar = [](std::string line) -> std::string
    {
        for(auto pos = line.find('\t'); pos != std::string::npos; pos = line.find('\t')){
            line.replace(pos, 1, "    ");
        }
        return line;
    };

    const sol::error err = callResult;
    std::stringstream errStream(err.what());

    std::string errLine;
    while(std::getline(errStream, errLine, '\n')){
        addCBLog(CBLOG_ERR, u8"%s", fnReplaceTabChar(errLine).c_str());
    }
    return true;
}

bool ProcessRun::userCommand(const char *userCmdString)
{
    if(!userCmdString){
        return false;
    }

    const char *beginPtr = userCmdString;
    const char *endPtr   = userCmdString + std::strlen(userCmdString);

    std::vector<std::string> tokenList;
    while(true){
        beginPtr = std::find_if_not(beginPtr, endPtr, [](char chByte)
        {
            return chByte == ' ';
        });

        if(beginPtr == endPtr){
            break;
        }

        const char *donePtr = std::find(beginPtr, endPtr, ' ');
        tokenList.emplace_back(beginPtr, donePtr);
        beginPtr = donePtr;
    }

    if(tokenList.empty()){
        return true;
    }

    int matchCount = 0;
    UserCommand *entryPtr = nullptr;

    for(auto &entry : m_userCommandList){
        if(entry.command.substr(0, tokenList[0].size()) == tokenList[0]){
            entryPtr = &entry;
            matchCount++;
        }
    }

    switch(matchCount){
        case 0:
            {
                addCBLog(CBLOG_ERR, u8"-> Invalid user command: %s", tokenList[0].c_str());
                return true;
            }
        case 1:
            {
                if(!entryPtr->callback){
                    throw fflpanic("command callback is not callable: {}", entryPtr->command);
                }

                entryPtr->callback(tokenList);
                return true;
            }
        default:
            {
                addCBLog(CBLOG_ERR, u8">> Ambiguous user command: %s", tokenList[0].c_str());
                for(auto &entry : m_userCommandList){
                    if(entry.command.substr(0, tokenList[0].size()) == tokenList[0]){
                        addCBLog(CBLOG_ERR, u8">> Candicate: %s", entry.command.c_str());
                    }
                }
                return true;
            }
    }
}

std::vector<int> ProcessRun::GetPlayerList()
{
    std::vector<int> result;
    for(auto p = m_coList.begin(); p != m_coList.end();){
        if(p->second->visible()){
            switch(p->second->type()){
                case UID_PLY:
                    {
                        result.push_back(p->second->UID());
                        break;
                    }
                default:
                    {
                        break;
                    }
            }
            ++p;
        }else{
            p = m_coList.erase(p);
        }
    }
    return result;
}

void ProcessRun::RegisterUserCommand()
{
    const auto fnCreateLuaCmdString = [](const std::string &luaCommand, const std::vector<std::string> &parmList) -> std::string
    {
        // don't use parmList[0] as lua function name
        // user commands can have shortcut matching which fails in lua

        switch(parmList.size()){
            case 0:
                {
                    throw fflpanic("argument list empty");
                }
            case 1:
                {
                    return luaCommand + "()";
                }
            default:
                {
                    std::string luaString = luaCommand + "(" + parmList[1];
                    for(size_t i = 2; i < parmList.size(); ++i){
                        luaString += (std::string(", ") + parmList[i]);
                    }
                    return luaString + ")";
                }
        }
    };

    m_userCommandList.emplace_back("moveTo", [&fnCreateLuaCmdString, this](const std::vector<std::string> &parmList) -> int
    {
        return luaCommand(fnCreateLuaCmdString("moveTo", parmList).c_str());
    });

    m_userCommandList.emplace_back("luaEditor", [this](const std::vector<std::string> &) -> int
    {
        addCBLog(CBLOG_ERR, u8">> Lua editor not implemented yet");
        return 0;
    });

    m_userCommandList.emplace_back("makeItem", [this](const std::vector<std::string> &parmList) -> int
    {
        switch(parmList.size()){
            case 1 + 0:
                {
                    addCBLog(CBLOG_SYS, u8"@make 物品名字");
                    return 1;
                }
            case 1 + 1:
            case 1 + 2:
                {
                    if(const auto itemID = DBCOM_ITEMID(parmList[1].c_str())){
                        // CMMakeItem::count is uint16_t
                        const auto count = (parmList.size() == 1 + 1) ? std::optional<size_t>(1) : parserf::itemcount(parmList[2]);
                        if(count && count.value() <= UINT16_MAX){
                            requestMakeItem(itemID, count.value());
                            return 0;
                        }
                        else{
                            addCBLog(CBLOG_ERR, u8"无效的物品数量：%s", to_cstr(parmList[2]));
                            return 1;
                        }
                    }
                    else{
                        addCBLog(CBLOG_ERR, u8"无效的物品名：%s", to_cstr(parmList[1]));
                        return 1;
                    }
                }
            default:
                {
                    addCBLog(CBLOG_ERR, u8"Invalid argument to @make");
                    return 1;
                }
        }
    });

    m_userCommandList.emplace_back("getAttackUID", [this](const std::vector<std::string> &) -> int
    {
        addCBLog(CBLOG_ERR, u8"%s", std::to_string(getFocusUID(FOCUS_ATTACK)).c_str());
        return 1;
    });

    m_userCommandList.emplace_back("addHP", [this](const std::vector<std::string> &parms) -> int
    {
        if(parms.size() >= 2){
            requestAddHealth(std::stoi(parms.at(1)), 0);
        }
        return 0;
    });

    m_userCommandList.emplace_back("addMP", [this](const std::vector<std::string> &parms) -> int
    {
        if(parms.size() >= 2){
            requestAddHealth(0, std::stoi(parms.at(1)));
        }
        return 0;
    });

    m_userCommandList.emplace_back("xcg", [this](const std::vector<std::string> &) -> int
    {
        if(const auto &sdH = getMyHero()->getSDHealth(); sdH.has_value()){
            requestAddHealth(sdH->getMaxHP(), sdH->getMaxMP());
            addCBLog(CBLOG_SYS, u8"恢复全部HP和MP");
        }
        return 0;
    });

    m_userCommandList.emplace_back("addExp", [this](const std::vector<std::string> &parms) -> int
    {
        if(parms.size() >= 2){
            requestAddExp(to_u64(std::stol(parms.at(1))));
        }
        return 0;
    });

    m_userCommandList.emplace_back("addLevel", [this](const std::vector<std::string> &parms) -> int
    {
        if(parms.size() >= 2){
            if(const auto addLevel = parserf::level(parms.at(1))){
                if(const auto newLevel = getMyHero()->getLevel() + addLevel.value(); newLevel <= SYS_MAXLEVEL){
                    requestAddExp(to_u64(SYS_SUMEXP(newLevel) - getMyHero()->getExp()));
                    return 0;
                }
                else{
                    addCBLog(CBLOG_ERR, u8"Invalid level: %d", to_d(newLevel));
                    return 1;
                }
            }
            else{
                addCBLog(CBLOG_ERR, u8"Invalid argument: %s", parms.at(1).c_str());
                return 1;
            }
        }
        return 0;
    });

    m_userCommandList.emplace_back("killPets", [this](const std::vector<std::string> &) -> int
    {
        requestKillPets();
        addCBLog(CBLOG_SYS, u8"杀死所有宝宝");
        return 0;
    });

    m_userCommandList.emplace_back("die", [this](const std::vector<std::string> &) -> int
    {
        requestDie();
        addCBLog(CBLOG_SYS, u8"自杀");
        return 0;
    });

    m_userCommandList.emplace_back("stopServer", [this](const std::vector<std::string> &) -> int
    {
        if(!g_localServer && !uidf::isGM(getMyHeroUID()) && g_clientArgParser->adminKey.empty()){
            addCBLog(CBLOG_ERR, u8"你没有权限关闭服务器");
            return 1;
        }

        auto inputBoard = dynamic_cast<InputStringBoard *>(getWidget("InputStringBoard"));
        fflassert(inputBoard);
        inputBoard->waitChoice(
        {
            .layoutString = u8"<layout><par>你确定要关闭服务器吗？</par></layout>",

            .onAccept = [this](size_t)
            {
                requestStopServer();
            },

            .onReject = []{},
        });

        return 0;
    });

    m_userCommandList.emplace_back("help", [this](const std::vector<std::string> &) -> int
    {
        for(const auto &cmd: m_userCommandList){
            addCBLog(CBLOG_SYS, u8"@%s", cmd.command.c_str());
        }
        return 0;
    });
}

void ProcessRun::registerLuaExport(ClientLuaModule *luaModulePtr)
{
    fflassert(luaModulePtr);

    luaModulePtr->execString("CBLOG_DEF = %d", CBLOG_DEF);
    luaModulePtr->execString("CBLOG_SYS = %d", CBLOG_SYS);
    luaModulePtr->execString("CBLOG_DBG = %d", CBLOG_DBG);
    luaModulePtr->execString("CBLOG_ERR = %d", CBLOG_ERR);

    luaModulePtr->bindFunction("addCBLog", [this](sol::object logType, sol::object logInfo)
    {
        if(logType.is<int>() && logInfo.is<std::string>()){
            switch(logType.as<int>()){
                case CBLOG_DEF:
                case CBLOG_SYS:
                case CBLOG_DBG:
                case CBLOG_ERR:
                    {
                        addCBLog(logType.as<int>(), u8"%s", logInfo.as<std::string>().c_str());
                        return;
                    }
                default:
                    {
                        addCBLog(CBLOG_ERR, u8"Invalid argument: logType requires [CBLOG_DEF, CBLOG_SYS, CBLOG_DBG, CBLOG_ERR]");
                        return;
                    }
            }
        }

        if(logType.is<int>()){
            addCBLog(CBLOG_ERR, str_printf(u8"Invalid argument: addCBLog(%d, \"?\")", logType.as<int>()).c_str());
            return;
        }

        if(logInfo.is<std::string>()){
            addCBLog(CBLOG_ERR, str_printf(u8"Invalid argument: addCBLog(?, \"%s\")", logInfo.as<std::string>().c_str()).c_str());
            return;
        }

        addCBLog(CBLOG_ERR, u8"Invalid argument: addCBLog(?, \"?\")");
        return;
    });

    // register command playerList
    // return a table (userData) to lua for ipairs() check
    luaModulePtr->bindFunction("playerList", [this](sol::this_state stThisLua)
    {
        return sol::make_object(sol::state_view(stThisLua), GetPlayerList());
    });

    // register command moveTo(x, y)
    // wait for server to move player if possible
    luaModulePtr->bindFunction("moveTo", [this](sol::variadic_args args)
    {
        int locX = 0;
        int locY = 0;

        uint32_t argMapID = 0;
        uint64_t argMapUID = 0;

        const std::vector<sol::object> argList(args.begin(), args.end());
        switch(argList.size()){
            case 0:
                {
                    argMapUID = mapUID();
                    std::tie(locX, locY) = getRandLoc(uidf::getMapID(mapUID()));
                    break;
                }
            case 1:
                {
                    if(!argList[0].is<lua_Integer>()){
                        throw fflpanic("invalid arguments: moveTo(mapID: int)");
                    }

                    argMapID = to_u32(argList[0].as<int>());
                    std::tie(locX, locY) = getRandLoc(argMapID);
                    break;
                }
            case 2:
                {
                    if(!(argList[0].is<int>() && argList[1].is<int>())){
                        throw fflpanic("invalid arguments: moveTo(x: int, y: int)");
                    }

                    argMapUID = mapUID();
                    locX  = argList[0].as<int>();
                    locY  = argList[1].as<int>();
                    break;
                }
            case 3:
                {
                    if(!(argList[0].is<lua_Integer>() && argList[1].is<int>() && argList[2].is<int>())){
                        throw fflpanic("invalid arguments: moveTo(mapID: int, x: int, y: int)");
                    }

                    argMapID = to_u32(argList[0].as<int>());
                    locX = argList[1].as<int>();
                    locY = argList[2].as<int>();
                    break;
                }
            default:
                {
                    throw fflpanic("invalid arguments: moveTo([mapID: int,] x: int, y: int)");
                }
        }

        const auto fnRequestSpaceMove = [locX, locY, this](uint64_t argMapUID)
        {
            if(requestSpaceMove(argMapUID, locX, locY)){
                addCBLog(CBLOG_SYS, u8"Move request (mapName = %s, x = %d, y = %d) sent", to_cstr(DBCOM_MAPRECORD(uidf::getMapID(argMapUID)).name), locX, locY);
            }
            else{
                addCBLog(CBLOG_ERR, u8"Move request (mapName = %s, x = %d, y = %d) failed", to_cstr(DBCOM_MAPRECORD(uidf::getMapID(argMapUID)).name), locX, locY);
            }
        };

        if(argMapUID){
            fnRequestSpaceMove(argMapUID);
        }
        else if(argMapID){
            queryBaseMapUID(argMapID, fnRequestSpaceMove);
        }
        else{
            addCBLog(CBLOG_ERR, u8"Move request failed: No map provided");
        }
    });

    luaModulePtr->bindFunction("makeItem", [this](sol::variadic_args args)
    {
        size_t count = 1;
        uint32_t itemID = 0;

        const std::vector<sol::object> argList(args.begin(), args.end());
        switch(argList.size()){
            case 1:
            case 2:
                {
                    if(argList[0].is<lua_Integer>()){
                        itemID = to_u32(argList[0].as<lua_Integer>());
                    }
                    else if(argList[0].is<std::string>()){
                        itemID = DBCOM_ITEMID(argList[0].as<std::string>().c_str());
                    }
                    else{
                        throw fflpanic("invalid arguments: makeItem(itemID: [int,string])");
                    }

                    if(argList.size() == 2){
                        if(argList[1].is<lua_Integer>()){
                            count = to_uz(argList[1].as<lua_Integer>());
                        }
                        else{
                            throw fflpanic("invalid arguments: makeItem(itemID: [int,string], count: int)");
                        }
                    }
                    break;
                }
            default:
                {
                    throw fflpanic("invalid arguments: makeItem(itemID: [int,string], count: int)");
                }
        }

        if(!itemID){
            throw fflpanic("invalid itemID: {}", itemID);
        }

        if(count <= 0){
            throw fflpanic("invalid count: {}", count);
        }

        requestMakeItem(itemID, count);
    });

    // register command ``listPlayerInfo"
    // this command call to get a player info table and print to out port
    luaModulePtr->execString(R"#(
        function listPlayerInfo ()
            for k, v in ipairs(playerList())
            do
                addLog(CBLOG_SYS, "> " .. tostring(v))
            end
        end
    )#");

    // register command ``help"
    // part-1: divide into two parts, part-1 create the table for help
    luaModulePtr->execString(R"#(
        helpInfoTable = {
            wear     = "put on different dress",
            moveTo   = "move to other position on current map",
            randMove = "random move on current map"
        }
    )#");

    // part-2: make up the function to print the table entry
    luaModulePtr->execString(R"#(
        function help (queryKey)
            if helpInfoTable[queryKey]
            then
                printLine(0, "> ", helpInfoTable[queryKey])
            else
                printLine(2, "> ", "No entry find for input")
            end
        end
    )#");

    // register command ``myHero.xxx"
    // I need to insert a table to micmic a instance myHero in the future
    luaModulePtr->bindFunction("myHero_dress", [this](int nDress)
    {
        if(nDress >= 0){
            getMyHero()->setWLItem(WLG_DRESS, SDItem
            {
                .itemID = to_u32(nDress),
            });
        }
    });

    // register command ``myHero.xxx"
    // I need to insert a table to micmic a instance myHero in the future
    luaModulePtr->bindFunction("myHero_weapon", [this](int nWeapon)
    {
        if(nWeapon >= 0){
            getMyHero()->setWLItem(WLG_WEAPON, SDItem
            {
                .itemID = to_u32(nWeapon),
            });
        }
    });

    luaModulePtr->bindFunction("addExp", [this](uint64_t exp)
    {
        requestAddExp(exp);
    });
}

void ProcessRun::addCBLog(int logType, const char8_t *format, ...)
{
    std::u8string logStr;
    str_format(format, logStr);
    dynamic_cast<ControlBoard *>(getWidget("ControlBoard"))->addLog(logType, to_cstr(logStr));
}

void ProcessRun::addCBParLog(const char8_t *format, ...)
{
    std::u8string logStr;
    str_format(format, logStr);
    dynamic_cast<ControlBoard *>(getWidget("ControlBoard"))->addParLog(to_cstr(logStr));
}

ClientCreature *ProcessRun::findUID(uint64_t uid, bool checkVisible) const
{
    if(!uid){
        return nullptr;
    }

    // TODO don't remove invisible creatures, this causes too much crash
    // let ProcessRun::update() loop clean it

    if(auto p = m_coList.find(uid); p != m_coList.end()){
        if(p->second->UID() != uid){
            throw fflpanic("invalid creature: {:p}, UID = {}", to_cvptr(p->second.get()), p->second->UID());
        }

        if(!checkVisible || p->second->visible()){
            return p->second.get();
        }
    }
    return nullptr;
}

bool ProcessRun::trackAttack(bool bForce, uint64_t nUID)
{
    if(getMyHero()->onHorse()){
        if(bForce){
            addCBLog(CBLOG_ERR, u8"骑马时不能攻击");
        }
        return false;
    }

    if(findUID(nUID)){
        if(bForce || getMyHero()->stayIdle()){
            const auto [x, y, direction] = getMyHero()->actionStartGLoc();
            return getMyHero()->emplaceAction(ActionAttack
            {
                .speed = SYS_DEFSPEED,
                .x = x,
                .y = y,
                .aimUID = nUID,
                .extParam
                {
                    .magicID = [this]() -> uint32_t
                    {
                        // a switch magic strikes only when it's on and cooled down
                        // the strike starts its cooldown, a toggle stays on and waits for the next ready strike
                        const auto fnReady = [this](uint32_t magicID)
                        {
                            return getMyHero()->hasSwingMagic(magicID) && getMyHero()->getMagicCoolDownAngle(magicID) >= 360;
                        };

                        if(getMyHero()->getNextStrike()){
                            getMyHero()->setNextStrike(false);
                            return DBCOM_MAGICID(u8"攻杀剑术");
                        }
                        else if(fnReady(DBCOM_MAGICID(u8"莲月剑法"))){
                            getMyHero()->toggleSwingMagic(DBCOM_MAGICID(u8"莲月剑法"), false);
                            return DBCOM_MAGICID(u8"莲月剑法");
                        }
                        else if(fnReady(DBCOM_MAGICID(u8"翔空剑法"))){
                            getMyHero()->toggleSwingMagic(DBCOM_MAGICID(u8"翔空剑法"), false);
                            return DBCOM_MAGICID(u8"翔空剑法");
                        }
                        else if(fnReady(DBCOM_MAGICID(u8"烈火剑法"))){
                            getMyHero()->toggleSwingMagic(DBCOM_MAGICID(u8"烈火剑法"), false);
                            return DBCOM_MAGICID(u8"烈火剑法");
                        }
                        else if(fnReady(DBCOM_MAGICID(u8"十方斩"))){
                            return DBCOM_MAGICID(u8"十方斩");
                        }
                        else if(fnReady(DBCOM_MAGICID(u8"半月弯刀"))){
                            return DBCOM_MAGICID(u8"半月弯刀");
                        }
                        else{
                            return DBCOM_MAGICID(u8"物理攻击");
                        }
                    }(),
                },
            });
        }
    }
    return false;
}

bool ProcessRun::processTouchItem(const SDL_Event &event)
{
    if(!SDLDevice::touchInput() || m_touchItemClick){
        return false;
    }

    if(!getMyHero()->getInvPack().getGrabbedItem()){
        m_touchItemPress.reset();
        m_touchItemLoc  .reset();
        return false;
    }

    if(!m_touchItemLoc.has_value()){
        // fallback, every path that grabs an item sets the location when it grabs
        // here pointer may already be at the next touch point
        floatTouchItemAtPointer();
    }

    const auto fnTrack = [this](float x, float y)
    {
        auto &press = m_touchItemPress.value();
        if(!press.dragged){
            const auto slop = g_sdlDevice->dpToLogical(TouchRouter::SLOP_DP);
            press.dragged = mathf::LDistance2<float>(x, y, press.pressX, press.pressY) > slop * slop;
        }

        if(press.onItem && press.dragged){
            m_touchItemLoc = std::make_tuple(press.itemX + x - press.pressX, press.itemY + y - press.pressY);
        }
    };

    switch(event.type){
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                if(event.button.button == SDL_BUTTON_LEFT){
                    const auto [itemX, itemY] = m_touchItemLoc.value();
                    m_touchItemPress = TouchItemPress
                    {
                        .onItem = touchItemCovers(event.button.x, event.button.y),
                        .pressX = event.button.x,
                        .pressY = event.button.y,

                        .pressTime = event.button.timestamp,

                        .itemX = itemX,
                        .itemY = itemY,
                    };
                }
                return true;
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                if(!m_touchItemPress.has_value()){
                    return false; // pointer moves to the touch point before a press
                }

                fnTrack(event.motion.x, event.motion.y);
                return true;
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                if(event.button.button != SDL_BUTTON_LEFT || !m_touchItemPress.has_value()){
                    return false;
                }

                fnTrack(event.button.x, event.button.y);
                const auto press = std::exchange(m_touchItemPress, std::nullopt).value();

                if(press.pickUp){
                    return false; // gui took the button down of this press, it sees the button up
                }

                if(!press.onItem){
                    returnTouchItem();
                }
                else if(!press.dragged && event.button.timestamp < press.pressTime + TouchRouter::LONG_PRESS_TIME){
                    clickTouchItem();
                }
                return true;
            }
        default:
            {
                return false;
            }
    }
}

void ProcessRun::beginTouchItemPickUp(const SDL_Event &event)
{
    if(!SDLDevice::touchInput() || m_touchItemClick){
        return;
    }

    if(!getMyHero()->getInvPack().getGrabbedItem()){
        return;
    }

    // floats where it was picked up, the finger drags it if still down
    // inventory board picks up when the finger is past the slop, or released as a tap

    const auto fnPress = [&event, this](float x, float y, bool dragged)
    {
        m_touchItemLoc = std::make_tuple(x, y);
        m_touchItemPress = TouchItemPress
        {
            .pickUp = true,
            .onItem = true,
            .dragged = dragged,
            .pressX = x,
            .pressY = y,
            .pressTime = event.common.timestamp,
            .itemX = x,
            .itemY = y,
        };
    };

    switch(event.type){
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                if(event.button.button == SDL_BUTTON_LEFT){
                    fnPress(event.button.x, event.button.y, false);
                }
                return;
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                if(event.motion.state & SDL_BUTTON_LMASK){
                    fnPress(event.motion.x, event.motion.y, true);
                }
                return;
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                if(event.button.button == SDL_BUTTON_LEFT){
                    m_touchItemLoc = std::make_tuple(event.button.x, event.button.y); // finger is up, nothing to track
                }
                return;
            }
        default:
            {
                return;
            }
    }
}

bool ProcessRun::touchItemCovers(float x, float y) const
{
    if(!m_touchItemLoc.has_value()){
        return false;
    }

    const auto &item = getMyHero()->getInvPack().getGrabbedItem();
    if(!item){
        return false;
    }

    const auto [texW, texH] = [&item]() -> std::tuple<int, int>
    {
        if(auto texPtr = g_itemDB->retrieve(DBCOM_ITEMRECORD(item.itemID).pkgGfxID | 0X01000000)){
            return SDLDeviceHelper::getTextureSize(texPtr);
        }
        return {0, 0};
    }();

    const auto [itemX, itemY] = m_touchItemLoc.value();
    const auto minSize = g_sdlDevice->dpToLogical(48.0f); // min size to tap on the floating grabbed item on touch, in dp

    return std::fabs(x - itemX) * 2.0f <= std::max<float>(texW, minSize)
        && std::fabs(y - itemY) * 2.0f <= std::max<float>(texH, minSize);
}

void ProcessRun::clickTouchItem()
{
    const auto [x, y] = m_touchItemLoc.value();

    SDL_Event event {};
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.timestamp = SDL_GetTicksNS();
    event.button.which = SDL_TOUCH_MOUSEID;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = true;
    event.button.clicks = 1;
    event.button.x = x;
    event.button.y = y;

    // handlers also check what is under the pointer, i.e. getFocusUID(FOCUS_MOUSE)
    m_touchItemClick = true;

    g_sdlDevice->setTouchMouseState(x, y, SDL_BUTTON_LMASK);
    processEvent(event);

    event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;

    g_sdlDevice->setTouchMouseState(x, y, 0);
    processEvent(event);

    m_touchItemClick = false;
}

void ProcessRun::floatTouchItemAtPointer()
{
    if(SDLDevice::touchInput()){
        const auto [mouseX, mouseY, mouseState] = g_sdlDevice->getMouseState();
        m_touchItemLoc = std::make_tuple(to_f(mouseX), to_f(mouseY));

        // finger still down, i.e. dragged out of the slot before the server response came
        // the item follows it, gui had the button down so the button up passes through
        if(mouseState & SDL_BUTTON_LMASK){
            m_touchItemPress = TouchItemPress
            {
                .pickUp = true,
                .onItem = true,
                .dragged = true,
                .pressX = to_f(mouseX),
                .pressY = to_f(mouseY),
                .pressTime = SDL_GetTicksNS(),
                .itemX = to_f(mouseX),
                .itemY = to_f(mouseY),
            };
        }
    }
}

void ProcessRun::returnTouchItem()
{
    auto &invPack = getMyHero()->getInvPack();
    if(auto item = invPack.getGrabbedItem()){
        invPack.add(item);
        invPack.setGrabbedItem({});
    }
    m_touchItemLoc.reset();
}

void ProcessRun::cancelMouse()
{
    // the button up that follows passes through as an ordinary one
    // the floating item stays

    m_touchItemPress.reset();
    dynamic_cast<InventoryBoard   *>(getWidget("InventoryBoard"  ))->cancelTouch();
    dynamic_cast<QuickAccessBoard *>(getWidget("QuickAccessBoard"))->cancelTouch();
    dynamic_cast<SkillBoard       *>(getWidget("SkillBoard"      ))->cancelTouch();
}

bool ProcessRun::processFinger(const SDL_Event &event)
{
    if(event.type == SDL_EVENT_FINGER_DOWN && getMyHero()->dead().value_or(true)){
        return false;
    }
    return m_guiManager.processFinger(event);
}

void ProcessRun::beginHoldMove()
{
    setFocusUID(FOCUS_ATTACK, 0);
    setFocusUID(FOCUS_FOLLOW, 0);

    // first step now
    // MyHero asks for the following steps when each step is done

    if(const auto action = getHoldMoveAction()){
        getMyHero()->emplaceAction(action.value());
    }
}

std::optional<std::tuple<int, bool>> ProcessRun::getHoldMoveDir(int x, int y) const
{
    if(const auto joystickDir = dynamic_cast<const JoystickBoard *>(getWidget("JoystickBoard"))->getMoveDir()){
        return joystickDir;
    }

    if(!m_leftHoldMove || getMouseGLoc() == std::make_tuple(x, y)){
        return std::nullopt;
    }

    const auto [mouseWinPX, mouseWinPY] = g_sdlDevice->getMousePLoc();
    const auto dirIndex = pathf::getDir8(mouseWinPX + m_viewX - (x * SYS_MAPGRIDXP + SYS_MAPGRIDXP / 2),
                                         mouseWinPY + m_viewY - (y * SYS_MAPGRIDYP + SYS_MAPGRIDYP / 2));
    if(dirIndex < 0){
        return std::nullopt;
    }
    return std::make_tuple(DIR_BEGIN + dirIndex, true);
}

std::optional<ActionNode> ProcessRun::getHoldMoveAction() const
{
    const auto [x, y, direction] = getMyHero()->actionStartGLoc();

    const auto moveDir = getHoldMoveDir(x, y);
    if(!moveDir.has_value()){
        return std::nullopt;
    }

    const auto [dir, canRun] = moveDir.value();
    const auto fnCanMove = [x, y, dir, this](int length)
    {
        for(int i = 1; i <= length; ++i){
            if(const auto [stepX, stepY] = pathf::getFrontGLoc(x, y, dir, i); !canMove(true, 2, stepX, stepY)){
                return false;
            }
        }
        return true;
    };

    const auto onHorse = getMyHero()->onHorse();
    const auto runLength = onHorse ? 3 : 2;
    const auto length = (canRun && fnCanMove(runLength)) ? runLength : (fnCanMove(1) ? 1 : 0);

    // blocked
    // stand and face the direction

    if(length == 0){

        if(direction == dir){
            return std::nullopt;
        }

        return ActionNode(ActionStand
        {
            .direction = dir,
            .x = x,
            .y = y,
        });
    }

    const auto [aimX, aimY] = pathf::getFrontGLoc(x, y, dir, length);
    return ActionNode(ActionMove
    {
        .speed = SYS_DEFSPEED,
        .x = x,
        .y = y,
        .aimX = aimX,
        .aimY = aimY,
        .extParam
        {
            .onHorse = onHorse,
        },
    });
}

void ProcessRun::addAscendStr(int nType, int nValue, int nX, int nY)
{
    m_ascendStrList.push_back(std::make_unique<AscendStr>(nType, nValue, nX, nY));
}

void ProcessRun::centerMyHero()
{
    const auto [winLogicalWidth, winLogicalHeight] = g_sdlDevice->getWindowLogicalSize();

    const auto showWindowW = winLogicalWidth;
    const auto showWindowH = winLogicalHeight - dynamic_cast<ControlBoard *>(getWidget("ControlBoard"))->shiftHeight();

    // not only for moves, a motion can stand off its grid center after a hop is interrupted
    const auto [shiftX, shiftY] = getMyHero()->getShift(getMyHero()->currMotion()->frame);

    m_viewX = getMyHero()->currMotion()->x * SYS_MAPGRIDXP + shiftX - showWindowW / 2;
    m_viewY = getMyHero()->currMotion()->y * SYS_MAPGRIDYP + shiftY - showWindowH / 2;
}

std::tuple<int, int> ProcessRun::getRandLoc(uint32_t reqMapID, size_t tryCount)
{
    std::shared_ptr<Mir2xMapData> newPtr;
    const auto mapBinPtr = [reqMapID, &newPtr, this]() -> const Mir2xMapData *
    {
        if(reqMapID == 0 || reqMapID == mapID()){
            return &m_mir2xMapData;
        }

        if((newPtr = g_mapBinDB->retrieve(reqMapID))){
            return newPtr.get();
        }
        return nullptr;
    }();

    if(!mapBinPtr){
        throw fflpanic("failed to find map with mapID = {}", reqMapID);
    }

    for(size_t i = 0; (tryCount == 0) || (i < tryCount); ++i){
        const int nX = std::rand() % mapBinPtr->w();
        const int nY = std::rand() % mapBinPtr->h();

        if(mapBinPtr->groundValid(nX, nY)){
            return {nX, nY};
        }
    }

    throw fflpanic("can not find a valid location on mapID {} by {} tries", reqMapID, tryCount);
}

bool ProcessRun::requestSpaceMove(uint64_t nMapUID, int nX, int nY)
{
    const auto mapBinPtr = g_mapBinDB->retrieve(uidf::getMapID(nMapUID));
    if(!mapBinPtr){
        return false;
    }

    if(!(mapBinPtr->validC(nX, nY) && mapBinPtr->cell(nX, nY).land.canThrough())){
        return false;
    }

    CMRequestSpaceMove cmRSM;
    std::memset(&cmRSM, 0, sizeof(cmRSM));

    cmRSM.mapUID = nMapUID;
    cmRSM.X      = nX;
    cmRSM.Y      = nY;

    g_client->send({CM_REQUESTSPACEMOVE, cmRSM});
    return true;
}

void ProcessRun::requestSetMagicKey(uint32_t magicID, char key)
{
    fflassert(DBCOM_MAGICRECORD(magicID));
    fflassert(SDMagicKeyList::validKey(key), key);

    CMSetMagicKey cmSMK;
    std::memset(&cmSMK, 0, sizeof(cmSMK));

    cmSMK.magicID = magicID;
    cmSMK.key = key;

    g_client->send({CM_SETMAGICKEY, cmSMK});
}

void ProcessRun::requestRemoveSecuredItem(uint32_t itemID, uint32_t seqID)
{
    fflassert(DBCOM_ITEMRECORD(itemID));

    CMRequestRetrieveSecuredItem cmRRSI;
    std::memset(&cmRRSI, 0, sizeof(cmRRSI));

    cmRRSI.itemID = itemID;
    cmRRSI.seqID = seqID;

    g_client->send({CM_REQUESTRETRIEVESECUREDITEM, cmRRSI});
}

void ProcessRun::requestJoinTeam(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMRequestJoinTeam cmRJT;
    std::memset(&cmRJT, 0, sizeof(cmRJT));

    cmRJT.uid = uid;
    g_client->send({CM_REQUESTJOINTEAM, cmRJT});
}

void ProcessRun::requestLeaveTeam(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMRequestLeaveTeam cmRLT;
    std::memset(&cmRLT, 0, sizeof(cmRLT));

    cmRLT.uid = uid;
    g_client->send({CM_REQUESTLEAVETEAM, cmRLT});
}

void ProcessRun::requestQueryGuildInfo()
{
    g_client->send({CM_QUERYGUILDINFO});
}

void ProcessRun::requestInviteGuildMember(const std::string &charName)
{
    CMInviteGuildMember cmIGM;
    std::memset(&cmIGM, 0, sizeof(cmIGM));

    cmIGM.name.assign(charName);
    g_client->send({CM_INVITEGUILDMEMBER, cmIGM});
}

void ProcessRun::respondGuildInvite(uint32_t guildID, bool accept)
{
    CMRespondGuildInvite cmRGI;
    std::memset(&cmRGI, 0, sizeof(cmRGI));

    cmRGI.guildID = guildID;
    cmRGI.accept = to_u8(accept);
    g_client->send({CM_RESPONDGUILDINVITE, cmRGI});
}

void ProcessRun::requestLeaveGuild()
{
    g_client->send({CM_LEAVEGUILD});
}

void ProcessRun::requestKickGuildMember(uint32_t dbid)
{
    CMKickGuildMember cmKGM;
    std::memset(&cmKGM, 0, sizeof(cmKGM));

    cmKGM.dbid = dbid;
    g_client->send({CM_KICKGUILDMEMBER, cmKGM});
}

void ProcessRun::requestTransferGuildLeader(uint32_t dbid)
{
    CMTransferGuildLeader cmTGL;
    std::memset(&cmTGL, 0, sizeof(cmTGL));

    cmTGL.dbid = dbid;
    g_client->send({CM_TRANSFERGUILDLEADER, cmTGL});
}

void ProcessRun::requestDisbandGuild()
{
    g_client->send({CM_DISBANDGUILD});
}

void ProcessRun::requestSetGuildNotice(const std::string &notice)
{
    CMSetGuildNotice cmSGN;
    std::memset(&cmSGN, 0, sizeof(cmSGN));

    cmSGN.notice.assign(notice);
    g_client->send({CM_SETGUILDNOTICE, cmSGN});
}

void ProcessRun::requestSetGuildMemberTitle(uint32_t dbid, const std::string &title)
{
    CMSetGuildMemberTitle cmSGMT;
    std::memset(&cmSGMT, 0, sizeof(cmSGMT));

    cmSGMT.dbid = dbid;
    cmSGMT.title.assign(title);
    g_client->send({CM_SETGUILDMEMBERTITLE, cmSGMT});
}

void ProcessRun::requestGuildChat(const std::string &content)
{
    CMGuildChat cmGC;
    std::memset(&cmGC, 0, sizeof(cmGC));

    std::memcpy(cmGC.content, content.data(), std::min<size_t>(content.size(), sizeof(cmGC.content) - 1));
    g_client->send({CM_GUILDCHAT, cmGC});
}

void ProcessRun::requestCreateTeam(const SDTeamReq &sdTR)
{
    g_client->send({CM_CREATETEAM, cerealf::serialize(sdTR)});
}

void ProcessRun::requestSetTeamRequirement(const SDTeamReq &sdTR)
{
    g_client->send({CM_SETTEAMREQUIREMENT, cerealf::serialize(sdTR)});
}

void ProcessRun::requestQueryTeamInfo(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMQueryTeamInfo cmQTI;
    std::memset(&cmQTI, 0, sizeof(cmQTI));

    cmQTI.uid = uid;
    g_client->send({CM_QUERYTEAMINFO, cmQTI});
}

void ProcessRun::requestTransferTeamLeader(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMTransferTeamLeader cmTTL;
    std::memset(&cmTTL, 0, sizeof(cmTTL));

    cmTTL.uid = uid;
    g_client->send({CM_TRANSFERTEAMLEADER, cmTTL});
}

void ProcessRun::requestSetFollowTeamLeader(bool follow)
{
    CMSetFollowTeamLeader cmSFTL;
    std::memset(&cmSFTL, 0, sizeof(cmSFTL));

    cmSFTL.follow = follow;
    g_client->send({CM_SETFOLLOWTEAMLEADER, cmSFTL});
}

void ProcessRun::requestDirectTrade(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    if(!getRuntimeConfig<RTCFG_允许交易>()){
        addCBLog(CBLOG_ERR, u8"请先在系统设置中勾选允许交易");
        return;
    }

    CMRequestDirectTrade cmRDT;
    std::memset(&cmRDT, 0, sizeof(cmRDT));

    cmRDT.uid = uid;
    g_client->send({CM_REQUESTDIRECTTRADE, cmRDT});
}

void ProcessRun::respondDirectTrade(uint64_t uid, bool accept)
{
    fflassert(uidf::isPlayer(uid));

    CMRespondDirectTrade cmRDT;
    std::memset(&cmRDT, 0, sizeof(cmRDT));

    cmRDT.uid = uid;
    cmRDT.accept = to_u8(accept);
    g_client->send({CM_RESPONDDIRECTTRADE, cmRDT});
}

bool ProcessRun::updateDirectTradeOffer(uint64_t uid, size_t gold, bool locked, const std::vector<SDItem> &itemList)
{
    fflassert(uidf::isPlayer(uid));

    SDDirectTradeOfferRequest request
    {
        .uid = uid,
        .gold = gold,
        .locked = locked,
    };
    request.itemList.reserve(itemList.size());

    for(const auto &item: itemList){
        if(!item || item.count > std::numeric_limits<uint32_t>::max()){
            addCBLog(CBLOG_ERR, u8"交易物品数量无效");
            return false;
        }

        request.itemList.push_back(SDDirectTradeItem
        {
            .itemID = item.itemID,
            .seqID = item.seqID,
            .count = to_u32(item.count),
        });
    }

    const auto requestBuf = cerealf::serialize(request);
    g_client->send({CM_UPDATEDIRECTTRADE, requestBuf});
    return true;
}

void ProcessRun::commitDirectTrade(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMCommitDirectTrade cmCDT;
    std::memset(&cmCDT, 0, sizeof(cmCDT));

    cmCDT.uid = uid;
    g_client->send({CM_COMMITDIRECTTRADE, cmCDT});
}

void ProcessRun::cancelDirectTrade(uint64_t uid)
{
    fflassert(uidf::isPlayer(uid));

    CMCancelDirectTrade cmCDT;
    std::memset(&cmCDT, 0, sizeof(cmCDT));

    cmCDT.uid = uid;
    g_client->send({CM_CANCELDIRECTTRADE, cmCDT});
}

void ProcessRun::requestLatestChatMessage(const std::vector<uint64_t> &cpids, size_t limitCount, bool sendIncluded, bool recvIncluded)
{
    CMRequestLatestChatMessage cmRLCM;
    std::memset(&cmRLCM, 0, sizeof(cmRLCM));

    if(cpids.size() > cmRLCM.cpidList.capacity()){
        throw fflpanic("query of {} cpids exceeds capacity {}", cpids.size(), cmRLCM.cpidList.capacity());
    }

    for(const auto &cpid: cpids){
        cmRLCM.cpidList.push(cpid);
    }

    cmRLCM.limitCount  = limitCount;
    cmRLCM.includeSend = sendIncluded;
    cmRLCM.includeRecv = recvIncluded;

    g_client->send({CM_REQUESTLATESTCHATMESSAGE, cmRLCM});
}

void ProcessRun::requestDie()
{
    g_client->send(CM_REQUESTDIE);
}

void ProcessRun::requestRevive()
{
    g_client->send(CM_REQUESTREVIVE);
}

void ProcessRun::requestLogout()
{
    g_client->send(CM_REQUESTLOGOUT);
}

void ProcessRun::requestHostOffline()
{
    g_client->send(CM_REQUESTHOSTOFFLINE);
}

void ProcessRun::requestKillPets()
{
    g_client->send(CM_REQUESTKILLPETS);
}

void ProcessRun::requestStopServer()
{
    const auto adminKey = g_localServer ? g_localServer->adminKey() : g_clientArgParser->adminKey;

    CMStopServer cmSS;
    std::memset(&cmSS, 0, sizeof(cmSS));

    if(!adminKey.empty()){
        cmSS.adminKey.assign(adminKey);
    }

    g_client->send({CM_STOPSERVER, cmSS});
}

void ProcessRun::requestServerStatus()
{
    const auto adminKey = g_localServer ? g_localServer->adminKey() : g_clientArgParser->adminKey;

    CMQueryServerStatus cmQSS;
    std::memset(&cmQSS, 0, sizeof(cmQSS));

    if(!adminKey.empty()){
        cmQSS.adminKey.assign(adminKey);
    }

    g_client->send({CM_QUERYSERVERSTATUS, cmQSS});
}

void ProcessRun::requestSetLanDiscoverable(bool discoverable)
{
    const auto adminKey = g_localServer ? g_localServer->adminKey() : g_clientArgParser->adminKey;

    CMSetLanDiscoverable cmSLD;
    std::memset(&cmSLD, 0, sizeof(cmSLD));

    if(!adminKey.empty()){
        cmSLD.adminKey.assign(adminKey);
    }

    cmSLD.discoverable = discoverable ? 1 : 0;
    g_client->send({CM_SETLANDISCOVERABLE, cmSLD});
}

void ProcessRun::requestAddHealth(int hp, int mp)
{
    if(hp > 0 || mp > 0){
        CMRequestAddHealth cmRAH;
        std::memset(&cmRAH, 0, sizeof(cmRAH));

        cmRAH.addHP = std::max<int>(0, hp);
        cmRAH.addMP = std::max<int>(0, mp);
        g_client->send({CM_REQUESTADDHEALTH, cmRAH});
    }
}

void ProcessRun::requestAddExp(uint64_t exp)
{
    if(exp){
        CMRequestAddExp cmRAE;
        std::memset(&cmRAE, 0, sizeof(cmRAE));

        cmRAE.addExp = exp;
        g_client->send({CM_REQUESTADDEXP, cmRAE});
    }
}

void ProcessRun::queryCORecord(uint64_t nUID) const
{
    CMQueryCORecord cmQCOR;
    std::memset(&cmQCOR, 0, sizeof(cmQCOR));

    cmQCOR.AimUID = nUID;
    g_client->send({CM_QUERYCORECORD, cmQCOR});
}

void ProcessRun::onActionSpawn(uint64_t uid, uint64_t masterUID, const ActionNode &action)
{
    fflassert(uid);
    fflassert(action.type == ACTION_SPAWN);

    if(uidf::getUIDType(uid) != UID_MON){
        queryCORecord(uid);
        return;
    }

    switch(uidf::getMonsterID(uid)){
        case DBCOM_MONSTERID(u8"变异骷髅"):
            {
                m_actionBlocker.insert_or_assign(uid, action.loc());
                addCBLog(CBLOG_SYS, u8"使用魔法: 召唤骷髅");
                addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                {
                    u8"召唤骷髅",
                    u8"运行",
                    action.x,
                    action.y,

                }))->addTrigger([action, uid, masterUID, this](BaseMagic *magicPtr) -> bool
                {
                    if(magicPtr->frame() < 10){
                        return false;
                    }

                    // erased on every way out, a stale one keeps its grid occupied
                    m_actionBlocker.erase(uid);

                    if(!inMyHeroView(action.x, action.y) || m_coList.contains(uid)){
                        return true;
                    }

                    m_coList[uid].reset(new ClientTaoSkeleton(uid, masterUID, this, ActionStand
                    {
                        .direction = DIR_DOWNLEFT,
                        .x = action.x,
                        .y = action.y,
                    }));

                    queryUIDBuff(uid);
                    queryCORecord(uid);
                    return true;
                });
                return;
            }
        case DBCOM_MONSTERID(u8"超强骷髅"):
            {
                m_actionBlocker.insert_or_assign(uid, action.loc());
                addCBLog(CBLOG_SYS, u8"使用魔法: 超强召唤骷髅");
                addFixedLocMagic(std::unique_ptr<FixedLocMagic>(new FixedLocMagic
                {
                    u8"超强召唤骷髅",
                    u8"运行",
                    action.x,
                    action.y,

                }))->addTrigger([action, uid, masterUID, this](BaseMagic *magicPtr) -> bool
                {
                    if(magicPtr->frame() < 10){
                        return false;
                    }

                    // erased on every way out, a stale one keeps its grid occupied
                    m_actionBlocker.erase(uid);

                    if(!inMyHeroView(action.x, action.y) || m_coList.contains(uid)){
                        return true;
                    }

                    m_coList[uid].reset(new ClientTaoSkeletonExt(uid, masterUID, this, ActionStand
                    {
                        .direction = DIR_DOWNLEFT,
                        .x = action.x,
                        .y = action.y,
                    }));

                    queryUIDBuff(uid);
                    queryCORecord(uid);
                    return true;
                });
                return;
            }
        case DBCOM_MONSTERID(u8"神兽"):
            {
                addCBLog(CBLOG_SYS, u8"使用魔法: 召唤神兽");
                m_coList[uid].reset(new ClientTaoDog(uid, masterUID, this, action));

                queryUIDBuff(uid);
                queryCORecord(uid);
                return;
            }
        default:
            {
                m_coList[uid].reset(ClientMonster::create(uid, masterUID, this, action));

                queryUIDBuff(uid);
                queryCORecord(uid);
                return;
            }
    }
}

void ProcessRun::sendNPCEvent(uint64_t uid, std::string path, std::string event, std::optional<std::string> value)
{
    fflassert(uidf::getUIDType(uid) == UID_NPC);

    CMNPCEvent cmNPCE;
    std::memset(&cmNPCE, 0, sizeof(cmNPCE));

    cmNPCE.uid = uid;

    fflassert(path.size() < sizeof(cmNPCE.path));
    std::strcpy(cmNPCE.path, path.c_str());

    fflassert(!event.empty());
    fflassert(event.size() < sizeof(cmNPCE.event));
    std::strcpy(cmNPCE.event, event.c_str());

    if(value.has_value()){
        fflassert(value.value().size() < sizeof(cmNPCE.value));
        cmNPCE.valueSize = to_i16(value.value().size());
        std::strcpy(cmNPCE.value, value.value().c_str());
    }
    else{
        cmNPCE.valueSize = -1;
    }
    g_client->send({CM_NPCEVENT, cmNPCE});
}

void ProcessRun::drawGroundItem(int x0, int y0, int x1, int y1) const
{
    for(const auto &p: m_groundItemIDList){
        const auto [x, y] = p.first;
        if(!(x >= x0 && x < x1 && y >= y0 && y < y1)){
            continue;
        }

        for(const auto itemID: p.second){
            const auto rule = getRuntimeConfig<RTCFG_DROPITEMRULE>(itemID);

            if(rule & DIRF_FILTER){
                continue;
            }

            const auto &ir = DBCOM_ITEMRECORD(itemID);
            if(!ir){
                throw fflpanic("invalid itemID: {}", itemID);
            }

            if(ir.pkgGfxID < 0){
                continue;
            }

            auto texPtr = g_itemDB->retrieve(ir.pkgGfxID);
            if(!texPtr){
                continue;
            }

            const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
            const int drawPX = x * SYS_MAPGRIDXP - m_viewX + SYS_MAPGRIDXP / 2 - texW / 2;
            const int drawPY = y * SYS_MAPGRIDYP - m_viewY + SYS_MAPGRIDYP / 2 - texH / 2;

            const auto [mouseX, mouseY] = g_sdlDevice->getMousePLoc();
            const int mouseGridX = (mouseX + m_viewX) / SYS_MAPGRIDXP;
            const int mouseGridY = (mouseY + m_viewY) / SYS_MAPGRIDYP;

            const bool mouseOver = (mouseGridX == x && mouseGridY == y);
            const bool highlighted = rule & DIRF_HIGHLIGHT;
            const SDLDeviceHelper::EnableTextureBlendMode blendMode(texPtr, (mouseOver || highlighted) ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);

            // draw item shadow
            {
                const SDLDeviceHelper::EnableTextureModColor modColor(texPtr, colorf::RGBA(0, 0, 0, 128));
                g_sdlDevice->drawTexture(texPtr, drawPX + 1, drawPY - 1);
            }

            // draw item body
            {
                const SDLDeviceHelper::EnableTextureModColor modColor(texPtr, highlighted ? (colorf::YELLOW | colorf::A_SHF(255)) : (colorf::WHITE | colorf::A_SHF(255)));
                g_sdlDevice->drawTexture(texPtr, drawPX, drawPY);
            }

            if(mouseOver){
                LabelBoard itemName{{.label = ir.name, .font{.color = colorf::RGBA(0XFF, 0XFF, 0X00, 0XFF)}}};
                const int drawNameX = x * SYS_MAPGRIDXP - m_viewX + SYS_MAPGRIDXP / 2 - itemName.w() / 2;
                const int drawNameY = y * SYS_MAPGRIDYP - m_viewY + SYS_MAPGRIDYP / 2 - itemName.h() / 2 - 20;
                itemName.draw({.x=drawNameX, .y=drawNameY});
            }
        }
    }
}

void ProcessRun::drawTile(int x0, int y0, int x1, int y1) const
{
    for(int y = y0; y < y1; ++y){
        for(int x = x0; x <= x1; ++x){
            if(m_mir2xMapData.validC(x, y) && !(x % 2) && !(y % 2)){
                if(const auto &tile = m_mir2xMapData.tile(x, y); tile.valid){
                    if(auto texPtr = g_mapDB->retrieve(tile.texID)){
                        g_sdlDevice->drawTexture(texPtr, x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY);
                    }
                }
            }
        }
    }
}

void ProcessRun::drawObject(int x, int y, int objd, bool alpha) const
{
    if(!m_mir2xMapData.validC(x, y)){
        return;
    }

    for(const int i: {0, 1}){
        const auto &obj = m_mir2xMapData.cell(x, y).obj[i];
        if(!obj.valid){
            continue;
        }

        if(obj.depth != objd){
            continue;
        }

        uint32_t imageId = obj.texID;
        if(obj.animated){
            const int fileIndex = to_d(imageId >> 16);
            if(false
                    || fileIndex == 11
                    || fileIndex == 26
                    || fileIndex == 41
                    || fileIndex == 56
                    || fileIndex == 71){ // TODO remove this check
                imageId += m_aniTimer.frame(obj.tickType, obj.frameCount);
            }
        }

        if(auto texPtr = g_mapDB->retrieve(imageId)){
            const int texH = SDLDeviceHelper::getTextureHeight(texPtr);
            const auto drawAlphaObj = [&obj, alpha]() -> uint8_t
            {
                if(obj.alpha){
                    return 96;
                }

                if(alpha){
                    return 128;
                }
                return 255;
            }();

            SDLDeviceHelper::EnableTextureModColor enableColor(texPtr, colorf::RGBA(0XFF, 0XFF, 0XFF, drawAlphaObj));
            g_sdlDevice->drawTexture(texPtr, x * SYS_MAPGRIDXP - m_viewX, (y + 1) * SYS_MAPGRIDYP - m_viewY - texH);
        }
    }
}

void ProcessRun::drawRotateStar(int x0, int y0, int x1, int y1) const
{
    if(m_starRatio > 1.0){
        return;
    }

    auto texPtr = g_progUseDB->retrieve(0X00000090);
    if(!texPtr){
        return;
    }

    const auto [texW, texH] = SDLDeviceHelper::getTextureSize(texPtr);
    const auto currSize = to_d(std::lround(m_starRatio * texW / 2.50));

    for(const auto &p: m_groundItemIDList){
        const auto [x, y] = p.first;
        if(p.second.empty()){
            throw fflpanic("empty ground item list at ({}, {})", x, y);
        }

        if(!(x >= x0 && x < x1 && y >= y0 && y < y1)){
            continue;
        }

        bool hasVisibleItem = false;
        bool hasHighlightedItem = false;
        for(const auto itemID: p.second){
            const auto rule = getRuntimeConfig<RTCFG_DROPITEMRULE>(itemID);

            if(rule & DIRF_FILTER){
                continue;
            }

            hasVisibleItem = true;
            if(rule & DIRF_HIGHLIGHT){
                hasHighlightedItem = true;
            }
        }

        if(!hasVisibleItem){
            continue;
        }

        const auto drawPX = x * SYS_MAPGRIDXP - m_viewX + SYS_MAPGRIDXP / 2 - currSize / 2;
        const auto drawPY = y * SYS_MAPGRIDYP - m_viewY + SYS_MAPGRIDYP / 2 - currSize / 2;

        // TODO make this to be more informative
        // use different color of rotating star for different type

        const SDLDeviceHelper::EnableTextureModColor modColor(texPtr, hasHighlightedItem ? (colorf::YELLOW | colorf::A_SHF(220)) : (colorf::WHITE | colorf::A_SHF(128)));
        g_sdlDevice->drawTextureEx(texPtr, 0, 0, texW, texH, drawPX, drawPY, currSize, currSize, currSize / 2, currSize / 2, std::lround(m_starRatio * 360.0));
    }
}

std::tuple<int, int> ProcessRun::getACNum(const std::string &name) const
{
    if(name == "AC"){
        return {1, 2};
    }

    else if(name == "DC"){
        return {2, 3};
    }

    else if(name == "MA"){
        return {3, 4};
    }

    else if(name == "MC"){
        return {4, 5};
    }

    else{
        throw fflpanic("invalid argument: {}", name);
    }
}

void ProcessRun::drawMouseLocation() const
{
    g_sdlDevice->fillRectangle(colorf::RGBA(0, 0, 0, 230), 0, 0, 200, 60);

    const auto [mouseX, mouseY] = g_sdlDevice->getMousePLoc();
    const auto locPixel = str_printf(u8"Pixel: %d, %d", mouseX, mouseY);
    const auto locGrid  = str_printf(u8"Grid: %d, %d", (mouseX + m_viewX) / SYS_MAPGRIDXP, (mouseY + m_viewY) / SYS_MAPGRIDYP);

    LabelBoard locPixelBoard{{.x = 10, .y = 10, .label = locPixel.c_str(), .font{.color = colorf::RGBA(0XFF, 0XFF, 0X00, 0X00)}}};
    LabelBoard locGridBoard {{.x = 10, .y = 30, .label = locGrid .c_str(), .font{.color = colorf::RGBA(0XFF, 0XFF, 0X00, 0X00)}}};

    locPixelBoard.drawRoot({});
    locGridBoard .drawRoot({});
}

void ProcessRun::drawFPS() const
{
    const auto fpsStr = std::to_string(g_sdlDevice->getFPS());
    LabelBoard fpsBoard{{.label = to_u8rawstr(fpsStr).c_str(), .font{.color = colorf::RGBA(0XFF, 0XFF, 0X00, 0XFF)}}};

    const int winWidth = g_sdlDevice->getWindowLogicalWidth();
    fpsBoard.moveTo(winWidth - fpsBoard.w(), 0);

    g_sdlDevice->fillRectangle(colorf::BLACK + colorf::A_SHF(200), fpsBoard.dx() - 1, fpsBoard.dy(), fpsBoard.w() + 1, fpsBoard.h());
    g_sdlDevice->drawRectangle(colorf::BLUE  + colorf::A_SHF(255), fpsBoard.dx() - 1, fpsBoard.dy(), fpsBoard.w() + 1, fpsBoard.h());
    fpsBoard.drawRoot({});
}

void ProcessRun::drawMagicCoolDown(uint32_t magicID, int drawX, int drawY, int size, bool round) const
{
    const auto coolDownAngle = getMyHero()->getMagicCoolDownAngle(magicID);
    const auto colorRatio = [coolDownAngle]() -> float
    {
        const float r = to_f(coolDownAngle) / 360.0;
        return r * r * r * r;
    }();

    const auto coverColor = colorf::fadeRGBA(colorf::RGBA(255, 51, 51, 255), colorf::GREEN + colorf::A_SHF(80), colorRatio);
    if(round){
        auto coverTexPtr = g_sdlDevice->getCover((size + 1) / 2, coolDownAngle);
        SDLDeviceHelper::EnableTextureModColor enableModColor(coverTexPtr, coverColor);

        const auto coverTexW = SDLDeviceHelper::getTextureWidth(coverTexPtr); // size - 1 for even size
        g_sdlDevice->drawTexture(coverTexPtr, drawX, drawY, size, size, 0, 0, coverTexW, coverTexW);
    }
    else{
        const auto coverTexW = std::lround(1.41421356237309504880 * size);
        auto coverTexPtr = g_sdlDevice->getCover(coverTexW / 2, coolDownAngle);
        SDLDeviceHelper::EnableTextureModColor enableModColor(coverTexPtr, coverColor);

        const auto offCoverX = (coverTexW - size) / 2;
        g_sdlDevice->drawTexture(coverTexPtr, drawX, drawY, offCoverX, offCoverX, size, size);
    }
}

void ProcessRun::checkMagicSpell(const SDL_Event &event)
{
    const char key = SDLDeviceHelper::getKeyChar(event, false);
    if(key == '\0'){
        return;
    }

    if(const auto magicID = dynamic_cast<SkillBoard *>(getWidget("SkillBoard"))->getConfig().key2MagicID(key)){
        useMagic(magicID);
    }
}

void ProcessRun::useMagic(uint32_t magicID)
{
    // PC: always setup the target UID
    // even the magic itself is cooling down

    if(!SDLDevice::touchInput()){
        if(auto uid = getFocusUID(FOCUS_MOUSE)){
            setFocusUID(FOCUS_MAGIC, uid);
        }
        else{
            if(!findUID(getFocusUID(FOCUS_MAGIC))){
                setFocusUID(FOCUS_MAGIC, 0);
            }
        }
    }

    // switched any time, the cooldown only keeps strikes in trackAttack() from using it
    const auto castType = DBCOM_MAGICRECORD(magicID).castType;
    if(castType == MCT_TOGGLE){
        getMyHero()->toggleSwingMagic(magicID);
        return;
    }

    if(getMyHero()->getMagicCoolDownAngle(magicID) < 360){
        addCBLog(CBLOG_ERR, u8"%s尚未冷却", to_cstr(DBCOM_MAGICRECORD(magicID).name));
        return;
    }

    // armed once cooled down, the strike in trackAttack() clears it and starts the cooldown
    if(castType == MCT_ONESTRIKE){
        getMyHero()->toggleSwingMagic(magicID);
        return;
    }

    if(getMyHero()->onHorse()){
        addCBLog(CBLOG_ERR, u8"骑马时不能使用魔法");
        return;
    }

    // recorded even with repeat spell off
    // turning it on repeats this one

    if(castType == MCT_CAST && (DBCOM_MAGICRECORD(magicID).favor & FAVOR_ENEMY)){
        m_repeatMagicID = magicID;
    }

    // mobile has no pointer, only magics aimed at a creature or the ground pick their target
    const auto fnAimUID = [magicID, this]() -> uint64_t
    {
        return SDLDevice::touchInput() ? pickMagicTarget(magicID) : getFocusUID(FOCUS_MAGIC);
    };

    // a spell interrupts the current motion, built at the next frame tick from x, y where the hero stops, see MyHero::emplaceInterrupt()
    // aimX/aimY default to x/y in ActionSpell and ActionSpinKick when not given

    switch(magicID){
        case DBCOM_MAGICID(u8"空拳刀法"):
            {
                if(const auto aimUID = fnAimUID()){
                    getMyHero()->emplaceInterrupt([aimUID](int x, int y) -> ActionNode
                    {
                        return ActionSpinKick
                        {
                            .x = x,
                            .y = y,
                            .aimUID = aimUID,
                        };
                    });
                }
                else{
                    // even there is no target UID
                    // we still cast the magic to show gfx

                    const auto [aimX, aimY] = getMagicAimGLoc(aimUID);
                    getMyHero()->emplaceInterrupt([aimX, aimY](int x, int y) -> ActionNode
                    {
                        return ActionSpinKick
                        {
                            .x = x,
                            .y = y,
                            .aimX = aimX,
                            .aimY = aimY,
                        };
                    });
                }
                break;
            }
        case DBCOM_MAGICID(u8"圣言术"):
        case DBCOM_MAGICID(u8"治愈术"):
        case DBCOM_MAGICID(u8"困魔咒"):
        case DBCOM_MAGICID(u8"施毒术"):
        case DBCOM_MAGICID(u8"云寂术"):
        case DBCOM_MAGICID(u8"回生术"):
        case DBCOM_MAGICID(u8"雷电术"):
        case DBCOM_MAGICID(u8"火球术"):
        case DBCOM_MAGICID(u8"大火球"):
        case DBCOM_MAGICID(u8"冰咆哮"):
        case DBCOM_MAGICID(u8"龙卷风"):
        case DBCOM_MAGICID(u8"霹雳掌"):
        case DBCOM_MAGICID(u8"风掌"):
        case DBCOM_MAGICID(u8"击风"):
        case DBCOM_MAGICID(u8"月魂断玉"):
        case DBCOM_MAGICID(u8"月魂灵波"):
        case DBCOM_MAGICID(u8"斗转星移"):
        case DBCOM_MAGICID(u8"爆裂火焰"):
        case DBCOM_MAGICID(u8"地狱雷光"):
        case DBCOM_MAGICID(u8"怒神霹雳"):
        case DBCOM_MAGICID(u8"灵魂火符"):
        case DBCOM_MAGICID(u8"冰月神掌"):
        case DBCOM_MAGICID(u8"冰月震天"):
        case DBCOM_MAGICID(u8"乾坤大挪移"):
        case DBCOM_MAGICID(u8"群体治愈术"):
        case DBCOM_MAGICID(u8"幽灵盾"):
        case DBCOM_MAGICID(u8"神圣战甲术"):
        case DBCOM_MAGICID(u8"强魔震法"):
        case DBCOM_MAGICID(u8"猛虎强势"):
        case DBCOM_MAGICID(u8"集体隐身术"):
        case DBCOM_MAGICID(u8"移花接玉"):
        case DBCOM_MAGICID(u8"诱惑之光"):
            {
                if(const auto aimUID = fnAimUID()){
                    getMyHero()->emplaceInterrupt([aimUID, magicID](int x, int y) -> ActionNode
                    {
                        return ActionSpell
                        {
                            .x = x,
                            .y = y,
                            .aimUID = aimUID,
                            .extParam
                            {
                                .magicID = magicID,
                            },
                        };
                    });
                }
                else{
                    // even there is no target UID
                    // we still cast the magic to show gfx

                    const auto [aimX, aimY] = getMagicAimGLoc(aimUID);
                    getMyHero()->emplaceInterrupt([aimX, aimY, magicID](int x, int y) -> ActionNode
                    {
                        return ActionSpell
                        {
                            .x = x,
                            .y = y,
                            .aimX = aimX,
                            .aimY = aimY,
                            .extParam
                            {
                                .magicID = magicID,
                            },
                        };
                    });
                }
                break;
            }
        case DBCOM_MAGICID(u8"火墙"):
        case DBCOM_MAGICID(u8"风震天"):
        case DBCOM_MAGICID(u8"地狱火"):
        case DBCOM_MAGICID(u8"冰沙掌"):
        case DBCOM_MAGICID(u8"魄冰刺"):
        case DBCOM_MAGICID(u8"疾光电影"):
        case DBCOM_MAGICID(u8"焰天火雨"):
        case DBCOM_MAGICID(u8"瞬息移动"):
        case DBCOM_MAGICID(u8"异形换位"):
            {
                const auto [aimX, aimY] = getMagicAimGLoc(fnAimUID());
                getMyHero()->emplaceInterrupt([aimX, aimY, magicID](int x, int y) -> ActionNode
                {
                    return ActionSpell
                    {
                        .x = x,
                        .y = y,
                        .aimX = aimX,
                        .aimY = aimY,
                        .extParam
                        {
                            .magicID = magicID,
                        }
                    };
                });
                break;
            }
        case DBCOM_MAGICID(u8"隐身术"):
        case DBCOM_MAGICID(u8"凝血离魂"):
        case DBCOM_MAGICID(u8"妙影无踪"):
        case DBCOM_MAGICID(u8"魔法盾"):
        case DBCOM_MAGICID(u8"铁布衫"):
        case DBCOM_MAGICID(u8"阴阳法环"):
        case DBCOM_MAGICID(u8"抗拒火环"):
        case DBCOM_MAGICID(u8"破血狂杀"):
        case DBCOM_MAGICID(u8"召唤骷髅"):
        case DBCOM_MAGICID(u8"超强召唤骷髅"):
        case DBCOM_MAGICID(u8"召唤神兽"):
            {
                getMyHero()->emplaceInterrupt([uid = getMyHero()->UID(), magicID](int x, int y) -> ActionNode
                {
                    return ActionSpell
                    {
                        .x = x,
                        .y = y,
                        .aimUID = uid,
                        .extParam
                        {
                            .magicID = magicID,
                        },
                    };
                });
                break;
            }
        default:
            {
                break;
            }
    }
}

uint64_t ProcessRun::pickMagicTarget(uint32_t magicID)
{
    // FAVOR_SELF_SE_XXX is not about the target, ignored
    // a friend is never auto-picked, i.e. a magic hurts friends only goes to a selected one

    const auto &mr = DBCOM_MAGICRECORD(magicID);
    const auto focusUID = getFocusUID(FOCUS_MAGIC);

    if(((mr.favor & FAVOR_FRIEND) && isMagicFriend(focusUID)) || ((mr.favor & FAVOR_ENEMY) && isMagicEnemy(focusUID))){
        return focusUID;
    }

    if(mr.favor & FAVOR_ENEMY){
        const auto heroX = getMyHero()->currMotion()->endX;
        const auto heroY = getMyHero()->currMotion()->endY;
        const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();

        uint64_t nearestUID = 0;
        int nearestDistance2 = 0;

        for(const auto &[uid, coPtr]: m_coList){
            if(!isMagicEnemy(uid)){
                continue;
            }

            const auto x = coPtr->currMotion()->endX;
            const auto y = coPtr->currMotion()->endY;

            if(!mathf::pointInRectangle<int>(x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY, 0, 0, winW, winH)){
                continue;
            }

            if(mr.castRange && !pathf::inDCCastRange(mr.castRange, heroX, heroY, x, y)){
                continue;
            }

            if(const auto distance2 = mathf::LDistance2<int>(heroX, heroY, x, y); !nearestUID || distance2 < nearestDistance2){
                nearestUID = uid;
                nearestDistance2 = distance2;
            }
        }

        // keep the selection if no enemy around, i.e. a selected friend
        if(nearestUID){
            setFocusUID(FOCUS_MAGIC, nearestUID);
            return nearestUID;
        }
    }
    return (mr.favor & FAVOR_SELF) ? getMyHeroUID() : 0;
}

void ProcessRun::cycleMagicTarget()
{
    const auto heroX = getMyHero()->currMotion()->endX;
    const auto heroY = getMyHero()->currMotion()->endY;
    const auto [winW, winH] = g_sdlDevice->getWindowLogicalSize();

    std::vector<std::tuple<int, uint64_t>> enemyList;
    for(const auto &[uid, coPtr]: m_coList){
        if(!isMagicEnemy(uid)){
            continue;
        }

        const auto x = coPtr->currMotion()->endX;
        const auto y = coPtr->currMotion()->endY;

        if(!mathf::pointInRectangle<int>(x * SYS_MAPGRIDXP - m_viewX, y * SYS_MAPGRIDYP - m_viewY, 0, 0, winW, winH)){
            continue;
        }
        enemyList.emplace_back(mathf::LDistance2<int>(heroX, heroY, x, y), uid);
    }

    if(enemyList.empty()){
        addCBLog(CBLOG_ERR, u8"没有目标");
        return;
    }

    std::ranges::sort(enemyList);
    const auto p = std::ranges::find(enemyList, getFocusUID(FOCUS_MAGIC), [](const auto &enemy){ return std::get<1>(enemy); });
    const auto next = (p == enemyList.end() || std::next(p) == enemyList.end()) ? enemyList.begin() : std::next(p);

    setFocusUID(FOCUS_MAGIC, std::get<1>(*next));
}

void ProcessRun::flipRepeatSpell(std::optional<bool> repeatSpell)
{
    m_repeatSpell = repeatSpell.value_or(!m_repeatSpell);
}

bool ProcessRun::repeatAttack()
{
    const auto uid = getFocusUID(FOCUS_ATTACK);
    if(!uid){
        return false;
    }

    if(getMyHero()->onHorse()){
        setFocusUID(FOCUS_ATTACK, 0);
        return false;
    }

    if(!getMyHero()->stayIdle()){
        return false;
    }

    const auto coPtr = findUID(uid);
    if(!coPtr || !coPtr->alive()){
        setFocusUID(FOCUS_ATTACK, 0);
        return false;
    }

    return trackAttack(false, uid);
}

bool ProcessRun::repeatMagic()
{
    if(!m_repeatSpell || !m_repeatMagicID){
        return false;
    }

    if(getMyHero()->onHorse()){
        return false;
    }

    if(!getMyHero()->stayIdle()){
        return false;
    }

    if(getMyHero()->getMagicCoolDownAngle(m_repeatMagicID) < 360){
        return false;
    }

    if(!pickMagicTarget(m_repeatMagicID)){
        return false;
    }

    useMagic(m_repeatMagicID);
    return !getMyHero()->stayIdle();
}

bool ProcessRun::isMagicEnemy(uint64_t uid) const
{
    if(uidf::getUIDType(uid) != UID_MON){
        return false;
    }

    if(const auto coPtr = findUID(uid); coPtr && coPtr->alive()){
        return !uidf::isPlayer(dynamic_cast<const ClientMonster *>(coPtr)->masterUID());
    }
    return false;
}

bool ProcessRun::isMagicFriend(uint64_t uid) const
{
    if(const auto coPtr = findUID(uid)){
        switch(uidf::getUIDType(uid)){
            case UID_PLY: return true;
            case UID_MON: return uidf::isPlayer(dynamic_cast<const ClientMonster *>(coPtr)->masterUID());
            default     : return false;
        }
    }
    return false;
}

std::tuple<int, int> ProcessRun::getMagicAimGLoc(uint64_t aimUID) const
{
    if(!SDLDevice::touchInput()){
        return getMouseGLoc();
    }

    if(const auto coPtr = findUID(aimUID)){
        return coPtr->currMotion()->endLoc();
    }
    return pathf::getFrontGLoc(getMyHero()->currMotion()->endX, getMyHero()->currMotion()->endY, getMyHero()->currMotion()->direction, 3);
}

void ProcessRun::requestPickUp()
{
    const int x = getMyHero()->currMotion()->endX;
    const int y = getMyHero()->currMotion()->endY;
    if(getGroundItemIDList(x, y).empty()){
        return;
    }

    CMPickUp cmPU;
    std::memset(&cmPU, 0, sizeof(cmPU));

    cmPU.x = x;
    cmPU.y = y;
    cmPU.mapUID = mapUID();
    g_client->send({CM_PICKUP, cmPU});
}

void ProcessRun::requestMount(bool mount)
{
    if(getMyHero()->dead().value_or(true)){
        return;
    }

    if(mount && getMyHero()->stallSelling()){
        addCBLog(CBLOG_ERR, u8"摆摊时不能骑马");
        return;
    }

    // the server takes the mount only when it has no action pending
    if(!getMyHero()->stayIdle()){
        addCBLog(CBLOG_ERR, mount ? u8"请先停下再上马" : u8"请先停下再下马");
        return;
    }

    g_client->send({CM_MOUNT, CMMount
    {
        .mount = to_u8(mount),
    }});
}

void ProcessRun::requestMagicDamage(int magicID, uint64_t aimUID)
{
    CMRequestMagicDamage cmRMD;
    std::memset(&cmRMD, 0, sizeof(cmRMD));

    cmRMD.magicID = magicID;
    cmRMD.aimUID  = aimUID;

    g_client->send({CM_REQUESTMAGICDAMAGE, cmRMD});
}

void ProcessRun::queryUIDBuff(uint64_t uid) const
{
    switch(uidf::getUIDType(uid)){
        case UID_PLY:
        case UID_MON:
            {
                CMQueryUIDBuff cmQUIDB;
                std::memset(&cmQUIDB, 0, sizeof(cmQUIDB));

                cmQUIDB.uid = uid;
                g_client->send({CM_QUERYUIDBUFF, cmQUIDB});
                break;
            }
        default:
            {
                throw fflpanic("invalid uid: {}, type: {}", uid, uidf::getUIDTypeCStr(uid));
            }
    }
}

void ProcessRun::queryBaseMapUID(uint32_t mapID, std::function<void(uint64_t)> op) const
{
    fflassert(mapID);

    CMQueryBaseMapUID cmQMBUID;
    std::memset(&cmQMBUID, 0, sizeof(cmQMBUID));

    cmQMBUID.mapID = mapID;
    g_client->send({CM_QUERYBASEMAPUID, cmQMBUID}, [op = std::move(op)](uint8_t headCode, const uint8_t *buf, size_t bufSize)
    {
        switch(headCode){
            case SM_UID:
                {
                    const auto smUID = ServerMsg::conv<SMUID>(buf, bufSize);
                    if(op){
                        op(smUID.uid);
                    }
                    break;
                }
            default:
                {
                    if(op){
                        op(0);
                    }
                    break;
                }
        }
    });
}

void ProcessRun::queryPlayerWLDesp(uint64_t uid) const
{
    if(uidf::getUIDType(uid) != UID_PLY){
        throw fflpanic("invalid uid: {}, type: {}", uid, uidf::getUIDTypeCStr(uid));
    }

    CMQueryPlayerWLDesp cmQPWLD;
    std::memset(&cmQPWLD, 0, sizeof(cmQPWLD));

    cmQPWLD.uid = uid;
    g_client->send({CM_QUERYPLAYERWLDESP, cmQPWLD});
}

void ProcessRun::queryPlayerGuild(uint32_t dbid) const
{
    fflassert(dbid);
    g_client->send({CM_QUERYPLAYERGUILD, CMQueryPlayerGuild{.dbid = dbid}});
}

void ProcessRun::queryCOName(uint64_t uid) const
{
    switch(uidf::getUIDType(uid)){
        case UID_PLY:
        case UID_NPC:
        case UID_MON:
            {
                g_client->send({CM_QUERYCONAME, CMQueryCOName{.uid = uid}});
                break;
            }
        default:
            {
                throw fflpanic("invalid uid: {}, type: {}", uid, uidf::getUIDTypeCStr(uid));
            }
    }
}

void ProcessRun::requestBuy(uint64_t npcUID, uint32_t itemID, uint32_t seqID, size_t count)
{
    fflassert(uidf::getUIDType(npcUID) == UID_NPC);
    fflassert((SDItem
    {
        .itemID = itemID,
        .seqID = seqID,
        .count = 1, // can buy more than SYS_INVGRIDMAXHOLD
    }));

    if(count <= 0){
        throw fflpanic("invalid buy count: {}", count);
    }

    CMBuy cmB;
    std::memset(&cmB, 0, sizeof(cmB));

    cmB.npcUID = npcUID;
    cmB.itemID = itemID;
    cmB. seqID =  seqID;
    cmB. count =  count;
    g_client->send({CM_BUY, cmB});
}


void ProcessRun::requestConsumeItem(uint32_t itemID, uint32_t seqID, size_t count)
{
    CMConsumeItem cmCI;
    std::memset(&cmCI, 0, sizeof(cmCI));

    cmCI.itemID = itemID;
    cmCI.seqID  =  seqID;
    cmCI.count  =  count;
    g_client->send({CM_CONSUMEITEM, cmCI});
}

void ProcessRun::requestMakeItem(uint32_t itemID, size_t count)
{
    CMMakeItem cmMI;
    std::memset(&cmMI, 0, sizeof(cmMI));

    cmMI.itemID = itemID;
    cmMI.count  = count;
    g_client->send({CM_MAKEITEM, cmMI});
}

void ProcessRun::requestEquipWear(uint32_t itemID, uint32_t seqID, int wltype)
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);

    fflassert(ir                , itemID, seqID);
    fflassert(ir.canWear(wltype), itemID, seqID);
    fflassert(seqID             , itemID, seqID);

    fflassert(wltype >= WLG_BEGIN, wltype);
    fflassert(wltype <  WLG_END  , wltype);

    CMRequestEquipWear cmREW;
    std::memset(&cmREW, 0, sizeof(cmREW));

    cmREW.itemID = itemID;
    cmREW.seqID  =  seqID;
    cmREW.wltype = wltype;
    g_client->send({CM_REQUESTEQUIPWEAR, cmREW});
}

void ProcessRun::requestGrabWear(int wltype)
{
    if(!(wltype >= WLG_BEGIN && wltype < WLG_END)){
        throw fflpanic("invalid wltype: {}", wltype);
    }

    if(!getMyHero()->getWLItem(wltype)){
        return;
    }

    CMRequestGrabWear cmRGW;
    std::memset(&cmRGW, 0, sizeof(cmRGW));
    cmRGW.wltype = wltype;
    g_client->send({CM_REQUESTGRABWEAR, cmRGW});
}

void ProcessRun::requestEquipBelt(uint32_t itemID, uint32_t seqID, int slot)
{
    if(!(slot >= 0 && slot < 6)){
        throw fflpanic("invalid slot: {}", slot);
    }

    const auto &ir = DBCOM_ITEMRECORD(itemID);
    if(!ir){
        throw fflpanic("invalid itemID: {}", itemID);
    }

    if(!seqID){
        throw fflpanic("invalid seqID: {}", seqID);
    }

    if(!ir.canBelt()){
        throw fflpanic("can't equip {} to slot {}", to_cstr(ir.name), slot);
    }

    CMRequestEquipBelt cmREB;
    std::memset(&cmREB, 0, sizeof(cmREB));

    cmREB.itemID = itemID;
    cmREB.seqID = seqID;
    cmREB.slot = slot;
    g_client->send({CM_REQUESTEQUIPBELT, cmREB});
}

void ProcessRun::requestGrabBelt(int slot, bool toBag)
{
    if(!(slot >= 0 && slot < 6)){
        throw fflpanic("invalid slot: {}", slot);
    }

    if(!getMyHero()->getBelt(slot)){
        return;
    }

    m_grabBeltToBag.at(slot) = toBag;

    CMRequestGrabBelt cmRGB;
    std::memset(&cmRGB, 0, sizeof(cmRGB));
    cmRGB.slot = slot;
    g_client->send({CM_REQUESTGRABBELT, cmRGB});
}

void ProcessRun::requestConsumeBelt(int slot)
{
    if(!(slot >= 0 && slot < 6)){
        throw fflpanic("invalid slot: {}", slot);
    }

    if(!getMyHero()->getBelt(slot)){
        return;
    }

    CMRequestConsumeBelt cmRCB;
    std::memset(&cmRCB, 0, sizeof(cmRCB));
    cmRCB.slot = slot;
    g_client->send({CM_REQUESTCONSUMEBELT, cmRCB});
}

void ProcessRun::requestDropItem(uint32_t itemID, uint32_t seqID, size_t count)
{
    fflassert((SDItem
    {
        .itemID = itemID,
        .seqID = seqID,
        .count = count,
    }));

    CMDropItem cmDI;
    std::memset(&cmDI, 0, sizeof(cmDI));

    cmDI.itemID = itemID;
    cmDI.seqID = seqID;
    cmDI.count = count;
    g_client->send({CM_DROPITEM, cmDI});
}

bool ProcessRun::hasGroundItemID(uint32_t itemID, int x, int y) const
{
    for(const auto id: getGroundItemIDList(x, y)){
        if(id == itemID){
            return true;
        }
    }
    return false;
}

bool ProcessRun::addGroundItemID(uint32_t itemID, int x, int y)
{
    if(!m_mir2xMapData.validC(x, y)){
        return false;
    }

    if(!DBCOM_ITEMRECORD(itemID)){
        throw fflpanic("invalid itemID: {}", itemID);
    }

    m_groundItemIDList[{x, y}].push_back(itemID);
    return true;
}

bool ProcessRun::removeGroundItemID(uint32_t itemID, int x, int y)
{
    auto p = m_groundItemIDList.find({x, y});
    if(p == m_groundItemIDList.end()){
        return false;
    }

    for(auto i = to_lld(p->second.size()) - 1; i >= 0; --i){
        if(p->second[i] == itemID){
            p->second.erase(p->second.begin() + i);
            if(p->second.empty()){
                m_groundItemIDList.erase(p);
            }
            return true;
        }
    }

    return false;
}

int ProcessRun::getAimDirection(const ActionNode &action, int defDir) const
{
    fflassert(action.aimUID);
    if(const auto coPtr = findUID(action.aimUID)){
        if(const auto box = coPtr->getTargetBox()){ // just ot check if still a good target
            const auto [aimX, aimY] = coPtr->location();
            const auto dir = pathf::getDir8(aimX - action.x, aimY - action.y);
            if(dir >= 0 && pathf::dirValid(dir + DIR_BEGIN)){
                return dir + DIR_BEGIN;
            }
        }
    }
    return defDir;
}

std::shared_ptr<SDLSoundEffectChannel> ProcessRun::playSoundEffectAt(uint32_t seffID, int locGX, int locGY, size_t repeats) const
{
    if(seffID == SYS_U32NIL){
        return {};
    }

    fflassert(getMyHero());
    const auto [heroGX, heroGY] = getMyHero()->location();

    const auto dGX = locGX - heroGX;
    const auto dGY = locGY - heroGY;

    const auto [distance, angle] = [dGX, dGY]() -> std::tuple<long, long>
    {
        if(dGX == 0 && dGY == 0){
            return {0, 0};
        }

        return
        {
            std::lround(mathf::LDistance<double>(dGX, dGY, 0, 0)),
            std::lround(90.0 - 180.0 * std::atan2(-dGY, dGX) / mathf::pi),
        };
    }();

    return g_sdlDevice->playSoundEffect(g_seffDB->retrieve(seffID), distance, angle, repeats);
}

void ProcessRun::setCursor(int cursorState)
{
    switch(m_cursorState = cursorState){
        case CURSOR_NONE:
            {
                SDL_HideCursor();
                break;
            }
        case CURSOR_DEFAULT:
            {
                SDL_ShowCursor();
                break;
            }
        case CURSOR_TEAMFLAG:
            {
                SDL_HideCursor();
                break;
            }
        default:
            {
                break;
            }
    }
}

void ProcessRun::requestAddStallItem(uint32_t itemID, uint32_t seqID, size_t price)
{
    CMAddStallItem cmASI;
    std::memset(&cmASI, 0, sizeof(cmASI));

    cmASI.itemID = itemID;
    cmASI.seqID  = seqID;
    cmASI.price  = price;
    g_client->send({CM_ADDSTALLITEM, cmASI});
}

void ProcessRun::requestRemoveStallItem(uint32_t itemID, uint32_t seqID)
{
    CMRemoveStallItem cmRSI;
    std::memset(&cmRSI, 0, sizeof(cmRSI));

    cmRSI.itemID = itemID;
    cmRSI.seqID  = seqID;
    g_client->send({CM_REMOVESTALLITEM, cmRSI});
}

void ProcessRun::requestStartStall(const std::string &name)
{
    CMStartStall cmSS;
    std::memset(&cmSS, 0, sizeof(cmSS));

    fflassert(name.size() < cmSS.name.capacity(), name.size(), cmSS.name.capacity());
    cmSS.name.assign(name);
    g_client->send({CM_STARTSTALL, cmSS});
}

void ProcessRun::requestCloseStall()
{
    g_client->send(CM_CLOSESTALL);
}

void ProcessRun::requestQueryStall(uint32_t dbid) const
{
    CMQueryStall cmQS;
    std::memset(&cmQS, 0, sizeof(cmQS));

    cmQS.dbid = dbid;
    g_client->send({CM_QUERYSTALL, cmQS});
}

void ProcessRun::requestBuyStallItem(uint32_t sellerDBID, uint32_t itemID, uint32_t seqID, size_t count, size_t price)
{
    CMBuyStallItem cmBSI;
    std::memset(&cmBSI, 0, sizeof(cmBSI));

    cmBSI.sellerDBID = sellerDBID;
    cmBSI.itemID     = itemID;
    cmBSI.seqID      = seqID;
    cmBSI.count      = count;
    cmBSI.price      = price;
    g_client->send({CM_BUYSTALLITEM, cmBSI});
}

std::string ProcessRun::getStallSellerName(uint32_t dbid) const
{
    if(dbid == getMyHeroDBID()){
        return getMyHero()->getName();
    }

    if(auto heroPtr = dynamic_cast<Hero *>(findUID(uidf::getPlayerUID(dbid), false))){
        return heroPtr->getName();
    }
    return {};
}

void ProcessRun::openStallBoard(uint32_t dbid)
{
    auto stallBoard = dynamic_cast<StallBoard *>(getWidget("StallBoard"));
    fflassert(stallBoard);

    if(dbid == getMyHeroDBID()){
        auto sdS = getMyHero()->getStall();
        sdS.dbid = dbid;
        stallBoard->loadStall(std::move(sdS));

        if(!getMyHero()->stallSelling()){
            auto invBoard = dynamic_cast<InventoryBoard *>(getWidget("InventoryBoard"));
            fflassert(invBoard);

            invBoard->startInvOp({.invOp = INVOP_STALL});
            invBoard->setShow(true);
        }
    }
    else{
        // show what we already know, the query response fills the item list
        const auto stallName = [dbid, this]() -> std::string
        {
            if(auto heroPtr = dynamic_cast<Hero *>(findUID(uidf::getPlayerUID(dbid), false))){
                return heroPtr->getStallName();
            }
            return {};
        }();

        stallBoard->loadStall(SDStall
        {
            .dbid = dbid,
            .selling = true,
            .name = stallName,
        });
        requestQueryStall(dbid);
    }

    stallBoard->setShow(true);
    stallBoard->setFocus(true);
}

bool ProcessRun::processStallBarEvent(const SDL_Event &event)
{
    switch(event.type){
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                break;
            }
        default:
            {
                return false;
            }
    }

    std::vector<Hero *> heroList;
    for(const auto &[uid, coPtr]: m_coList){
        if(auto heroPtr = dynamic_cast<Hero *>(coPtr.get()); heroPtr && heroPtr->stallSelling()){
            heroList.push_back(heroPtr);
        }
    }

    // stall drawn later is on top, it takes event first
    std::sort(heroList.begin(), heroList.end(), [](const Hero *lhs, const Hero *rhs)
    {
        return std::make_tuple(lhs->y(), lhs->x()) > std::make_tuple(rhs->y(), rhs->x());
    });

    bool tookEvent = false;
    for(auto heroPtr: heroList){
        tookEvent = heroPtr->processOverHeadEvent(event, !tookEvent, m_viewX, m_viewY) || tookEvent;
    }
    return tookEvent;
}

std::optional<uint32_t> ProcessRun::getGuildWarNameColor(uint32_t guildID) const
{
    if(!guildID || m_guildWarList.warList.empty()){
        return std::nullopt;
    }

    if(std::ranges::any_of(m_guildWarList.warList, [guildID](const auto &war){ return war.guildID == guildID; })){
        return colorf::RGB(0XFF, 0X4D, 0X00); // 朱红
    }

    if(guildID == m_guildWarList.guildID){
        return colorf::RGB(0X50, 0X8C, 0XFF); // pure blue is hard to read on dark ground
    }
    return std::nullopt;
}
