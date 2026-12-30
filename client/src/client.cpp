#include <set>
#include <future>
#include <thread>
#include <vector>
#include <cstring>
#include <utility>
#include <variant>
#include <algorithm>
#include <cinttypes>

#include "log.hpp"
#include "totype.hpp"
#include "client.hpp"
#include "initview.hpp"
#include "sysconst.hpp"
#include "pngtexdb.hpp"
#include "fontexdb.hpp"
#include "sdldevice.hpp"
#include "servermsg.hpp"
#include "processrun.hpp"
#include "processlogo.hpp"
#include "processsync.hpp"
#include "processselectchar.hpp"
#include "processcreatechar.hpp"
#include "processcreateaccount.hpp"
#include "processchangepassword.hpp"
#include "processconnectioncenter.hpp"
#include "pngtexoffdb.hpp"
#include "messagestackboard.hpp"
#include "imeboard.hpp"
#include "buildconfig.hpp"
#include "processlogin.hpp"
#include "clientargparser.hpp"
#include "localserver.hpp"

extern Log *g_mir2xLog;
extern SDLDevice *g_sdlDevice;
extern IMEBoard *g_imeBoard;
extern MessageStackBoard *g_notifyBoard;
extern ClientArgParser *g_clientArgParser;
extern std::unique_ptr<LocalServer> g_localServer;

Client::Client()
    : m_clientMonitor()
    , m_serverDelay( 0.00)
    , m_netPackTick(-1.00)
    , m_touchRouter
      {
          [this](const SDL_Event &event)
          {
              if(!m_initView && m_currentProcess){
                  return m_currentProcess->processFinger(event);
              }
              return false;
          },

          [this](const SDL_Event &event)
          {
              dispatchEvent(event);
          },

          [this]
          {
              if(!m_initView && m_currentProcess){
                  m_currentProcess->cancelMouse();
              }
          },
      }
{
    coroSpawn(startup());
}

Client::~Client()
{
    // before any member dies
    // so the frame locals can use them without dangling references
    m_coroList.clear();
}

corof::awaitable<> Client::startup()
{
    // one window for the whole run, InitView shapes it as a small borderless board first
    // loaders run on a thread pool

    g_sdlDevice->createWindow();
    m_initView = std::make_unique<InitView>(10);
    while(!m_initView->done()){
        m_initView->checkError();
        m_initView->draw();
        co_await m_scheduler.yield();
    }

    m_initView->finish();
    m_initView.reset();

    g_sdlDevice->setupMainWindow();

    g_imeBoard = new IMEBoard{{}};
    g_notifyBoard = new MessageStackBoard
    {{
        .dir = DIR_UPLEFT,
        .x = 0,
        .y = 0,
        .width = 400,
        .font
        {
            .color = colorf::RED_A255,
        },
        .showTime = 0,
        .entryLimit = 5,
    }};

    if(g_clientArgParser->localServer){
        const bool localServerStarted = ProcessConnectionCenter::requestLocalServer();
        switchProcess(PROCESSID_NONE, PROCESSID_CONNECTIONCENTER, [localServerStarted]
        {
            return std::make_unique<ProcessConnectionCenter>(ProcessConnectionCenter::InitArgs
            {
                .localServerFailed = !localServerStarted,
            });
        });
    }
    else if(!g_clientArgParser->serverIP.empty()){
        switchProcess(PROCESSID_LOGO);

        g_localServer.reset();
        connectServer(g_clientArgParser->serverIP, g_clientArgParser->serverPort.first);
    }
    else{
        g_localServer.reset();
        switchProcess(PROCESSID_NONE, PROCESSID_CONNECTIONCENTER, []
        {
            return std::make_unique<ProcessConnectionCenter>(ProcessConnectionCenter::InitArgs
            {
                .noServer = true,
            });
        });
    }

    m_started = true;
    updateTickRate();

    coroSpawn(updateLoop());
    coroSpawn(  drawLoop());
}

corof::awaitable<> Client::updateLoop()
{
    auto lastUpdate = Scheduler::now();
    while(true){
        co_await m_scheduler.delay(1000000000ULL / to_u64(getDrawFPS()) / 4);

        const auto currUpdate = Scheduler::now();
        update((currUpdate - lastUpdate) / 1000000.0); // update() takes ms
        lastUpdate = currUpdate;
    }
}

corof::awaitable<> Client::drawLoop()
{
    auto nextDraw = Scheduler::now();
    while(true){
        const auto drawPeriod = 1000000000ULL / to_u64(getDrawFPS());
        nextDraw += drawPeriod;

        co_await DrawFrameAwaiter(*this, nextDraw);

        if(const auto currTime = Scheduler::now(); currTime > nextDraw + drawPeriod){
            nextDraw = currTime; // fell behind, don't draw extra frames to catch up
        }
        draw();
    }
}

void Client::updateTickRate()
{
    if(const auto tickRate = getDrawFPS() * 8; tickRate != m_tickRate){
        m_tickRate = tickRate;
        if(!SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, std::to_string(tickRate).c_str())){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to set %s: %s", SDL_HINT_MAIN_CALLBACK_RATE, SDL_GetError());
        }
    }
}

SDL_AppResult Client::iterate()
{
    if(g_clientArgParser->enableClientMonitor){
        PrintMonitor();
    }

    if(m_initView && m_requestProcess == PROCESSID_EXIT){
        return SDL_APP_SUCCESS;
    }

    if(m_started){
        if(!m_currentProcess || m_currentProcess->id() == PROCESSID_EXIT){
            return SDL_APP_SUCCESS;
        }

        if(m_netPackTick > 0.0){
            if(SDL_GetTicks() * 1.0 - m_netPackTick > 15.0 * 1000){
                // std::exit(0);
            }
        }

        updateTickRate();

        // not before connectServer()
        // polling an io_context without work stops it

        if(m_netIO){
            m_netIO->poll();
        }
    }

    m_scheduler.runDue(Scheduler::now());

    if(m_drawWaiter && Scheduler::now() >= m_drawDue){
        std::exchange(m_drawWaiter, nullptr).resume(); // always last in the tick
    }
    return SDL_APP_CONTINUE;
}

void Client::processEvent(const SDL_Event &event)
{
    if(!m_initView && m_currentProcess && g_clientArgParser->debugSDLEvent){
        char buf[256];
        SDL_GetEventDescription(&event, buf, sizeof(buf));
        g_mir2xLog->addLog(LOGTYPE_INFO, "[%s] %s", str_localtime().c_str(), buf);
    }

    SDL_Event scaledEvent = event;
    g_sdlDevice->scaleEvent(scaledEvent);

    if(SDLDevice::touchInput()){
        if(event.type == SDL_EVENT_WINDOW_FOCUS_LOST){
            m_touchRouter.cancelAll(event.common.timestamp);
        }

        if(m_touchRouter.processEvent(scaledEvent)){
            return;
        }
    }
    dispatchEvent(scaledEvent);
}

void Client::dispatchEvent(const SDL_Event &event)
{
    if(m_initView){
        m_initView->processEvent(event);
        return;
    }

    if(m_currentProcess){
        m_currentProcess->processEvent(event);
        checkProcessSwitch();
    }
}

int Client::getDrawFPS() const
{
    if(m_currentProcess && m_currentProcess->id() == PROCESSID_RUN){
        return static_cast<ProcessRun *>(m_currentProcess.get())->getDrawFPS();
    }
    else{
        return std::max<int>(1, SYS_DEFFPS);
    }
}

void Client::failPendingReplies()
{
    // one at a time: a resumed coroutine can destroy another one that is still waiting
    while(true){
        auto p = std::find_if(m_respHandlers.begin(), m_respHandlers.end(), [](const auto &kv)
        {
            return std::holds_alternative<ReplyAwaiter *>(kv.second);
        });

        if(p == m_respHandlers.end()){
            return;
        }

        auto awaiter = std::get<ReplyAwaiter *>(p->second);
        m_respHandlers.erase(p);
        awaiter->complete(ServerReply
        {
            .disconnected = true,
        });
    }
}

void Client::connectServer(std::string host, int port, std::function<void()> onConnectionDone)
{
    fflassert(str_haschar(host));
    fflassert(port >      0, port);
    fflassert(port <= 65535, port);

    m_serverHost = std::move(host);
    m_serverPort = port;
    m_serverStopping = false;

    // create a new NetIO for each connection
    // destroying the old one drops its pending handlers without calling them

    m_netIO = std::make_unique<NetIO>(to_u64(g_clientArgParser->simulateNetworkDelay), to_u64(g_clientArgParser->simulateNetworkJitter));
    m_netIO->start(m_serverHost, std::to_string(m_serverPort), [onConnectionDone = std::move(onConnectionDone), this]
    {
        g_mir2xLog->addLog(LOGTYPE_INFO, "Connected to server %s:%d", m_serverHost.c_str(), m_serverPort);
        if(onConnectionDone){
            onConnectionDone();
        }
        checkProcessSwitch();
    },

    [this](std::error_code ec)
    {
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Connection error: %s (%s:%d)", ec.message().c_str(), ec.category().name(), ec.value());
        failPendingReplies();
        requestProcess<ProcessConnectionCenter>(ProcessConnectionCenter::InitArgs
        {
            .initialMessage = ec.message(),
        });
        checkProcessSwitch();
    },

    [this](uint8_t headCode, const uint8_t *pData, size_t nDataLen, uint64_t respID)
    {
        // core should handle on fully recieved message from the serer
        // previously there are two steps (HC, Body) seperately handled, error-prone

        if(respID){
            if(auto p = m_respHandlers.find(respID); p != m_respHandlers.end()){
                std::visit(stdf::VarDispatcher
                {
                    [headCode, pData, nDataLen](ResponseHandler &handler)
                    {
                        handler.handler(headCode, pData, nDataLen);
                    },

                    [headCode, pData, nDataLen](ReplyAwaiter *awaiter)
                    {
                        awaiter->complete(ServerReply
                        {
                            .headCode = headCode,
                            .data = std::vector<uint8_t>(pData, pData + nDataLen),
                        });
                    },
                },
                m_respHandlers.extract(p).mapped());
            }
            else{
                throw fflpanic("no handler found for response id {}", respID);
            }
        }
        else{
            onServerMessage(headCode, pData, nDataLen);
        }
        checkProcessSwitch();
    });
}

void Client::onServerMessage(uint8_t headCode, const uint8_t *buf, size_t bufSize)
{
    m_netPackTick = SDL_GetTicks() * 1.0;
    if(headCode != SM_PING){
        sendSMsgLog(headCode);
    }

    m_clientMonitor.SMProcMonitorList[headCode].recvCount++;
    raii_timer stTimer(&(m_clientMonitor.SMProcMonitorList[headCode].procTick));

    switch(headCode){
        case SM_BUILDVERSION:
            {
                if(!g_clientArgParser->disableVersionCheck){
                    if(const auto smBV = ServerMsg::conv<SMBuildVersion>(buf); smBV.version.as_sv() != getBuildSignature()){
                        throw fflpanic("client/server version mismatches, client: {}, server: {}", getBuildSignature(), smBV.version.as_sv().data());
                    }
                }
                break;
            }
        case SM_SERVERSTOPPING:
            {
                m_serverStopping = true;
                if(auto proc = getProcess<ProcessRun>()){
                    proc->addCBLog(CBLOG_SYS, u8"服务器正在关闭");
                }
                break;
            }

#define _INSTALL_SM_HANDLER(ProcessType, smType) case smType: {if(auto proc = getProcess<ProcessType>()){ proc->on_##smType(buf, bufSize); } break; }

        _INSTALL_SM_HANDLER(ProcessLogin, SM_LOGINERROR)
        _INSTALL_SM_HANDLER(ProcessLogin, SM_LOGINOK)

        _INSTALL_SM_HANDLER(ProcessCreateChar, SM_CREATECHARERROR)
        _INSTALL_SM_HANDLER(ProcessCreateChar, SM_CREATECHAROK)

        _INSTALL_SM_HANDLER(ProcessCreateAccount, SM_CREATEACCOUNTOK)
        _INSTALL_SM_HANDLER(ProcessCreateAccount, SM_CREATEACCOUNTERROR)

        _INSTALL_SM_HANDLER(ProcessChangePassword, SM_CHANGEPASSWORDERROR)
        _INSTALL_SM_HANDLER(ProcessChangePassword, SM_CHANGEPASSWORDOK)

        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_DELETECHARERROR)
        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_DELETECHAROK)
        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_ONLINEERROR)
        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_ONLINEOK)
        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_QUERYCHARERROR)
        _INSTALL_SM_HANDLER(ProcessSelectChar, SM_QUERYCHAROK)

        _INSTALL_SM_HANDLER(ProcessRun, SM_ACTION)
        _INSTALL_SM_HANDLER(ProcessRun, SM_BELT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_BUFF)
        _INSTALL_SM_HANDLER(ProcessRun, SM_BUFFIDLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_BUYERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_BUYSUCCEED)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CASTMAGIC)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CORECORD)
        _INSTALL_SM_HANDLER(ProcessRun, SM_DEADFADEOUT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_EQUIPBELT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_EQUIPBELTERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_EQUIPWEAR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_EQUIPWEARERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_EXP)
        _INSTALL_SM_HANDLER(ProcessRun, SM_FRIENDLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CHATMESSAGELIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GOLD)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GRABBELT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GRABBELTERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GRABWEAR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GRABWEARERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GROUNDFIREWALLLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GROUNDITEMIDLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_SAFEZONELIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_HEALTH)
        _INSTALL_SM_HANDLER(ProcessRun, SM_INVENTORY)
        _INSTALL_SM_HANDLER(ProcessRun, SM_INVOPCOST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_LEARNEDMAGICLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_MISS)
        _INSTALL_SM_HANDLER(ProcessRun, SM_NEXTSTRIKE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_NOTIFYDEAD)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CONAME)
        _INSTALL_SM_HANDLER(ProcessRun, SM_NPCSELL)
        _INSTALL_SM_HANDLER(ProcessRun, SM_NPCXMLLAYOUT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_NPCERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_OFFLINE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_LOGOUTOK)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CODISAPPEAR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_REVIVE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_VIEWRANGE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PICKUPERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PING)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERCONFIG)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERTEAMLEADER)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERSAY)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERBROADCAST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERWLDESP)
        _INSTALL_SM_HANDLER(ProcessRun, SM_QUESTDESPLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_QUESTDESPUPDATE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_REMOVEITEM)
        _INSTALL_SM_HANDLER(ProcessRun, SM_REMOVESECUREDITEM)
        _INSTALL_SM_HANDLER(ProcessRun, SM_SELLITEMLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_SHOWSECUREDITEMLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STARTGAMESCENE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STARTINPUT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STARTINVOP)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STRIKEGRID)
        _INSTALL_SM_HANDLER(ProcessRun, SM_TEAMCANDIDATE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_TEAMMEMBERLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_TEAMERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_TEAMINFO)
        _INSTALL_SM_HANDLER(ProcessRun, SM_TEXT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PARTEXT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_UPDATEITEM)
        _INSTALL_SM_HANDLER(ProcessRun, SM_WEARITEMDURATION)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CREATECHATGROUP)
        _INSTALL_SM_HANDLER(ProcessRun, SM_ADDFRIENDACCEPTED)
        _INSTALL_SM_HANDLER(ProcessRun, SM_ADDFRIENDREJECTED)
        _INSTALL_SM_HANDLER(ProcessRun, SM_RANKINGLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_AUCTIONITEMLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STALL)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STALLERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERSTALL)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERHORSE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_MOUNTERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STOPSERVERERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_SERVERSTATUS)
        _INSTALL_SM_HANDLER(ProcessRun, SM_SERVERSTATUSERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_QUERYSTALLOK)
        _INSTALL_SM_HANDLER(ProcessRun, SM_PLAYERGUILD)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GUILDERROR)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GUILDINFO)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GUILDCHAT)
        _INSTALL_SM_HANDLER(ProcessRun, SM_GUILDWARLIST)
        _INSTALL_SM_HANDLER(ProcessRun, SM_REQUESTDIRECTTRADE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_STARTDIRECTTRADE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_UPDATEDIRECTTRADE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_COMPLETEDIRECTTRADE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_CLOSEDIRECTTRADE)
        _INSTALL_SM_HANDLER(ProcessRun, SM_DIRECTTRADEERROR)

#undef _INSTALL_SM_HANDLER

        default:
            {
                throw fflpanic("no handler registered for server message {}", headCode);
            }
    }
}

void Client::checkProcessSwitch()
{
    if(m_requestProcess >= PROCESSID_BEGIN && m_requestProcess < PROCESSID_END){
        const int oldID = m_currentProcess ? m_currentProcess->id() : PROCESSID_NONE;
        const int newID = std::exchange(m_requestProcess, PROCESSID_NONE);
        switchProcess(oldID, newID, std::exchange(m_requestProcessFunc, nullptr));
    }
    else{
        m_requestProcess = PROCESSID_NONE;
        m_requestProcessFunc = nullptr;
    }
}

void Client::switchProcess(int newID)
{
    switchProcess((m_currentProcess ? m_currentProcess->id() : PROCESSID_NONE), newID, nullptr);
}

void Client::switchProcess(int oldID, int newID, std::move_only_function<std::unique_ptr<Process>()> fnCreateFunc)
{
    // Drop pending server-response callbacks -- they capture widget pointers
    // into m_currentProcess and would UAF on late replies.
    // Waiting coroutines stay: their owner's corof::registry destroys them, which unregisters the ReplyAwaiter.
    std::erase_if(m_respHandlers, [](const auto &kv)
    {
        return std::holds_alternative<ResponseHandler>(kv.second);
    });

    m_currentProcess.reset();

    // android and iOS: without scale the boards are drawn in screen pixels, too small to read and touch
    // ProcessRun sets its own by RTCFG_WINDOWRESOLUTION and RTCFG_WINDOWSCALE

    if(SDLDevice::onlyFullscreen() && newID != PROCESSID_RUN){
        const auto [pixelW, pixelH] = g_sdlDevice->getWindowSize();
        g_sdlDevice->scaleFullscreen(std::min<float>(to_f(pixelW) / SDLDevice::WINDOW_INIT_W, to_f(pixelH) / SDLDevice::WINDOW_INIT_H));
    }

    const auto fnCreateProcess = [&fnCreateFunc]<typename P>() -> std::unique_ptr<Process>
    {
        if(fnCreateFunc){
            auto newProc = fnCreateFunc();

            fflassert(newProc);
            fflassert(newProc && newProc->id() == P::processID);

            return newProc;
        }
        return std::make_unique<P>(typename P::InitArgs{});
    };

    switch(oldID){
        case PROCESSID_NONE:
            {
                switch(newID)
                {
                    case PROCESSID_LOGO:
                        {
                            // on initialization
                            m_currentProcess = fnCreateProcess.operator()<ProcessLogo>();
                            SDL_HideCursor();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    case PROCESSID_EXIT:
                        {
                            // exit immediately when logo shows
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_LOGO:
            {
                switch(newID)
                {
                    case PROCESSID_SYRC:
                        {
                            // on initialization
                            m_currentProcess = fnCreateProcess.operator()<ProcessSync>();
                            SDL_ShowCursor();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    case PROCESSID_EXIT:
                        {
                            // exit immediately when logo shows
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_SYRC:
            {
                switch(newID)
                {
                    case PROCESSID_LOGIN:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessLogin>();
                            SDL_ShowCursor();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }

                }
                break;
            }
        case PROCESSID_LOGIN:
            {
                switch(newID){
                    case PROCESSID_SELECTCHAR:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessSelectChar>();
                            break;
                        }
                    case PROCESSID_CREATEACCOUNT:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessCreateAccount>();
                            break;
                        }
                    case PROCESSID_CHANGEPASSWORD:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessChangePassword>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_CREATEACCOUNT:
            {
                switch(newID){
                    case PROCESSID_LOGIN:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessLogin>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_CHANGEPASSWORD:
            {
                switch(newID){
                    case PROCESSID_LOGIN:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessLogin>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_SELECTCHAR:
            {
                switch(newID){
                    case PROCESSID_RUN:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessRun>();
                            break;
                        }
                    case PROCESSID_CREATECHAR:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessCreateChar>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_CREATECHAR:
            {
                switch(newID){
                    case PROCESSID_SELECTCHAR:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessSelectChar>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_RUN:
            {
                switch(newID){
                    case PROCESSID_SELECTCHAR:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessSelectChar>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            SDL_ShowCursor();
                            break;
                        }
                    default:
                        {
                            break;
                        }
                }
                break;
            }
        case PROCESSID_CONNECTIONCENTER:
            {
                switch(newID){
                    case PROCESSID_LOGIN:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessLogin>();
                            break;
                        }
                    case PROCESSID_CONNECTIONCENTER:
                        {
                            m_currentProcess = fnCreateProcess.operator()<ProcessConnectionCenter>();
                            break;
                        }
                    default:
                        {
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

void Client::sendCMsgLog(uint8_t headCode)
{
    g_notifyBoard->addMessage(str_printf(u8"[%08.3f] ← %s", (float)(SDL_GetTicks()) / 1000.0f, ClientMsg(headCode).name().c_str()));
}

void Client::sendSMsgLog(uint8_t headCode)
{
    g_notifyBoard->addMessage(str_printf(u8"[%08.3f] → %s", (float)(SDL_GetTicks()) / 1000.0f, ServerMsg(headCode).name().c_str()));
}

void Client::PrintMonitor() const
{
    g_mir2xLog->addLog(LOGTYPE_INFO, "Client runs %llu msec", to_llu(m_clientTimer.diff_msec()));
    for(size_t nIndex = 0; nIndex < SM_END; ++nIndex){
        uint64_t nProcTick  = m_clientMonitor.SMProcMonitorList[nIndex].procTick / 1000000;
        uint64_t nRecvCount = m_clientMonitor.SMProcMonitorList[nIndex].recvCount;
        if(nRecvCount > 0){
            g_mir2xLog->addLog(LOGTYPE_INFO, "%s: recvCount = %llu, procTick = %llumsec", ServerMsg(nIndex).name().c_str(), to_llu(nRecvCount), to_llu(nProcTick));
        }
    }
}
