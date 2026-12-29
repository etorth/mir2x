#include <utility>
#include <variant>
#include <optional>
#include <memory>
#include <algorithm>
#include "log.hpp"
#include "strf.hpp"
#include "stdf.hpp"
#include "client.hpp"
#include "sdldevice.hpp"
#include "clientargparser.hpp"
#include "processconnectionerror.hpp"
#include "processlogin.hpp"

#include "serverapi.hpp"
#include "localserver.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;
extern std::unique_ptr<LocalServer> g_localServer;

// the local server takes a few seconds to load, connections fail till it listens
// has to outlive ProcessConnectionError since each failure creates a new ProcessConnectionError, they retry till this SDL_GetTicks(), 0 if not waiting
static uint64_t s_localServerDeadline = 0;

static int localServerPort()
{
    return g_clientArgParser->serverPort.first;
}

ProcessConnectionError::ProcessConnectionError(InitArgs initArgs)
    : m_board
      {{
          .dir = DIR_NONE,

          .x = []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
          .y = []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; },
      }}
{
    if(s_localServerDeadline > 0){
        if(SDL_GetTicks() < s_localServerDeadline){
            setState(StateLocalServer{.retryTime = SDL_GetTicks() + 500});
            return;
        }

        // tried but gave up
        // StateChoose says 127.0.0.1 can't be connected
        s_localServerDeadline = 0;
    }
    setState(StateChoose
    {
        .noServer = initArgs.noServer,
        .localServerFailed = initArgs.localServerFailed,
        .errorMessage = std::move(initArgs.initialMessage),
    });
}

void ProcessConnectionError::setState(State state)
{
    m_state = std::move(state);
    const auto fnExit = []
    {
        g_client->requestExit();
    };

    std::visit(stdf::VarDispatcher
    {
        [&fnExit, this](const StateInput &inputState)
        {
            const auto [host, port] = g_client->serverAddress();
            const bool hasServer = !host.empty();
            const int defaultPort = g_clientArgParser->serverPort.first;
            std::string promptXMLStr;

            if(inputState.badInput.empty()){
                if(hasServer){
                    const bool stopped = g_client->serverStopping();
                    promptXMLStr = str_printf
                    (
                        R"###( <layout>                                                                                                      )###""\n"
                        R"###(     <par align="center">%s<t color="red">%s</t>:<t color="red">%d</t>%s</par>                                 )###""\n"
                        R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>       )###""\n"
                        R"###(     <par align="center">留空并选择<t color="red">YES</t>重试此服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
                        R"###( </layout>                                                                                                     )###""\n",

                        stopped ? "服务器" : "无法连接到服务器",
                        host.c_str(),
                        port,
                        stopped ? "已关闭" : "",
                        defaultPort
                    );
                }
                else{
                    promptXMLStr = str_printf
                    (
                        R"###( <layout>                                                                                                )###""\n"
                        R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par> )###""\n"
                        R"###(     <par align="center">选择<t color="red">YES</t>连接，选择<t color="red">NO</t>退出游戏</par>         )###""\n"
                        R"###( </layout>                                                                                               )###""\n",

                        defaultPort
                    );
                }
            }
            else{
                if(hasServer){
                    promptXMLStr = str_printf
                    (
                        R"###( <layout>                                                                                                                                               )###""\n"
                        R"###(     <par align="center">无效的输入<t color="red">%s</t></par>                                                                                          )###""\n"
                        R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>                                                )###""\n"
                        R"###(     <par align="center">留空并选择<t color="red">YES</t>重试服务器<t color="red">%s</t>:<t color="red">%d</t>，选择<t color="red">NO</t>退出游戏</par> )###""\n"
                        R"###( </layout>                                                                                                                                              )###""\n",

                        inputState.badInput.c_str(),
                        defaultPort,
                        host.c_str(), port
                    );
                }
                else{
                    promptXMLStr = str_printf
                    (
                        R"###( <layout>                                                                                                )###""\n"
                        R"###(     <par align="center">无效的输入<t color="red">%s</t></par>                                           )###""\n"
                        R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par> )###""\n"
                        R"###(     <par align="center">选择<t color="red">YES</t>连接，选择<t color="red">NO</t>退出游戏</par>         )###""\n"
                        R"###( </layout>                                                                                               )###""\n",

                        inputState.badInput.c_str(),
                        defaultPort
                    );
                }
            }

            m_board.waitInput(
            {
                .layoutString = to_u8rawstr(promptXMLStr),
                .ime = IME_SYSTEM, // shows the on-screen keyboard on Android

                .onAccept = [this](std::u8string input)
                {
                    const std::string addr(input.begin(), input.end());
                    if(addr.empty()){
                        const auto [lastHost, lastPort] = g_client->serverAddress();
                        if(!lastHost.empty()){
                            setState(StateConnecting{.host = lastHost, .port = lastPort});
                        }
                        else{
                            setState(StateInput{});
                        }
                    }
                    else if(auto parsed = parseServerAddress(addr)){
                        setState(StateConnecting{.host = std::move(parsed->first), .port = parsed->second >= 0 ? parsed->second : g_clientArgParser->serverPort.first});
                    }
                    else{
                        setState(StateInput{.badInput = addr});
                    }
                },

                .onReject = fnExit,
                .validate = [](std::string, std::string input)
                {
                    return std::ranges::all_of(input, [](char ch)
                    {
                        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch == '.') || (ch == '-') || (ch == ':');
                    });
                },
            });
        },

        [&fnExit, this](const StateConnecting &connectingState)
        {
            m_board.waitChoice(to_u8rawstr(str_printf
            (
                R"###( <layout>                                                                                )###""\n"
                R"###(     <par align="center">正在连接服务器<t color="red">%s</t>:<t color="red">%d</t></par> )###""\n"
                R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>                         )###""\n"
                R"###( </layout>                                                                               )###""\n",

                connectingState.host.c_str(),
                connectingState.port
            )),

            {}, false, nullptr, fnExit);

            // the callback must not capture this
            // switching to PROCESSID_LOGIN destroys this process

            g_localServer.reset();
            g_client->connectServer(connectingState.host, connectingState.port, []
            {
                g_client->requestProcess<ProcessLogin>();
            });
        },

        [&fnExit, this](const StateChoose &chooseState)
        {
            std::string promptXMLStr;
            if(chooseState.localServerFailed){
                promptXMLStr =
                    R"###( <layout>                                                                                  )###""\n"
                    R"###(     <par align="center">本地服务器启动失败，详见日志</par>                                )###""\n"
                    R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>                           )###""\n"
                    R"###( </layout>                                                                                 )###""\n";
            }
            else if(chooseState.noServer){
                promptXMLStr =
                    R"###( <layout>                                                        )###""\n"
                    R"###(     <par align="center">请选择服务器</par>                      )###""\n"
                    R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par> )###""\n"
                    R"###( </layout>                                                       )###""\n";
            }
            else{
                const auto [host, port] = g_client->serverAddress();
                const bool stopped = g_client->serverStopping();
                promptXMLStr = str_printf
                (
                    R"###( <layout>                                                                                  )###""\n"
                    R"###(     <par align="center">%s<t color="red">%s</t>:<t color="red">%d</t>%s</par>             )###""\n"
                    R"###(     <par align="center">%s</par>                                                          )###""\n"
                    R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>                           )###""\n"
                    R"###( </layout>                                                                                 )###""\n",

                    stopped ? "服务器" : "无法连接到服务器",
                    host.c_str(),
                    port,
                    stopped ? "已关闭" : "",
                    chooseState.errorMessage.c_str()
                );
            }

            m_board.waitChoice(to_u8rawstr(promptXMLStr),

            {
                u8R"###(<layout><par>输入服务器地址</par></layout>)###",
                u8R"###(<layout><par>使用本地服务器</par></layout>)###",
            },

            false, [this](size_t choice)
            {
                if(choice == 0){
                    setState(StateInput{});
                }
                else{
                    startLocalServer();
                }
            },

            fnExit);
        },

        [&fnExit, this](const StateLocalServer &)
        {
            m_board.waitChoice(to_u8rawstr
            (
                R"###( <layout>                                                        )###""\n"
                R"###(     <par align="center">正在启动本地服务器</par>                )###""\n"
                R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par> )###""\n"
                R"###( </layout>                                                       )###""\n"
            ),

            {}, false, nullptr, fnExit);
        },
    },

    m_state);
}

void ProcessConnectionError::draw() const
{
    const SDLDeviceHelper::RenderNewFrame newFrame;
    m_board.drawRoot({});
}

void ProcessConnectionError::update(double elapsed)
{
    if(auto localServer = std::get_if<StateLocalServer>(&m_state);
            localServer &&
            localServer->retryTime &&
            localServer->retryTime <= SDL_GetTicks()){

        // the run may have ended while waiting, e.g. a stop by a GM before the player picked the local server
        // a stopped server starts again, a failed one doesn't
        if(!g_localServer || (!g_localServer->running() && (g_localServer->failed() || !g_localServer->start(localServerPort())))){
            s_localServerDeadline = 0;
            setState(StateChoose{.localServerFailed = true});
            return;
        }

        // loading takes long in a debug build, it doesn't count for the deadline
        if(g_localServer->status() != SVRSTAT_RUNNING){
            localServer->retryTime = SDL_GetTicks() + 500;
            s_localServerDeadline = SDL_GetTicks() + 30000;
            m_board.update(elapsed);
            return;
        }

        // there is a connection attempt in progress
        // don't retry again
        localServer->retryTime = 0;

        // connectServer() only has callback when it succeeds
        // when failed we recreate a new ProcessConnectionError and retry till s_localServerDeadline

        g_client->connectServer("127.0.0.1", localServerPort(), []
        {
            s_localServerDeadline = 0;
            g_client->requestProcess<ProcessLogin>();
        });
    }
    m_board.update(elapsed);
}

bool ProcessConnectionError::requestLocalServer()
{
    if(!g_localServer){
        g_localServer = std::make_unique<LocalServer>();
    }

    // a run still on, e.g. stopping, is waited for, update() starts it again when it ends
    // start() logs why it fails
    if(!g_localServer->running() && !g_localServer->start(localServerPort())){
        return false;
    }

    s_localServerDeadline = SDL_GetTicks() + 30000;
    return true;
}

void ProcessConnectionError::startLocalServer()
{
    if(requestLocalServer()){
        setState(StateLocalServer{.retryTime = SDL_GetTicks()}); // connects at the next update()
    }
    else{
        setState(StateChoose
        {
            .localServerFailed = true,
        });
    }
}

void ProcessConnectionError::processEvent(const SDL_Event &event)
{
    if(event.type == SDL_EVENT_QUIT){
        g_client->requestExit();
        return;
    }
    m_board.processEventRoot(event, true, {});
}

std::optional<std::pair<std::string, int>> ProcessConnectionError::parseServerAddress(const std::string &addr)
{
    if(addr.empty() || addr.starts_with(':')){
        return std::nullopt; // no host
    }

    if(const auto colon = addr.find(':'); colon == std::string::npos){
        return std::make_pair(addr, -1);
    }

    else{
        long port = 0;
        auto portStr = addr.substr(colon + 1);

        try{
            port = std::stol(portStr);
        }
        catch(...){
            return std::nullopt;
        }

        if((port <= 0) || (port > 65535)){
            return std::nullopt;
        }

        if(std::to_string(port) != portStr){
            return std::nullopt;
        }

        return std::make_pair(addr.substr(0, colon), static_cast<int>(port));
    }
}
