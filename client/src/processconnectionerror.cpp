#include <utility>
#include <variant>
#include <optional>
#include <algorithm>
#include "log.hpp"
#include "strf.hpp"
#include "stdf.hpp"
#include "client.hpp"
#include "sdldevice.hpp"
#include "clientargparser.hpp"
#include "processconnectionerror.hpp"

#if MIR2X_PLATFORM_ANDROID
#include <jni.h>
#include <SDL3/SDL_system.h>
#elif !MIR2X_PLATFORM_IOS
#include "servermain.hpp"
#include "localserver.hpp"
#endif

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

#if !MIR2X_PLATFORM_MOBILE
extern LocalServer *g_localServer;
#endif

#if !MIR2X_PLATFORM_IOS
// the local server takes a few seconds to load, connections fail till it listens
// has to outlive ProcessConnectionError since each failure creates a new ProcessConnectionError, they retry till this SDL_GetTicks(), 0 if not waiting
static uint64_t s_localServerDeadline = 0;

// requestLocalServer() failed, the next ProcessConnectionError shows it
static bool s_localServerFailed = false;

static int localServerPort()
{
#if MIR2X_PLATFORM_ANDROID
    return argf::defVal::clientPort; // LocalServerService doesn't set --client-port
#else
    return g_clientArgParser->serverPort.first;
#endif
}
#endif

ProcessConnectionError::ProcessConnectionError()
    : m_board(DIR_NONE,
            []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
            []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; }, false)
{
#if !MIR2X_PLATFORM_IOS
    if(s_localServerDeadline > 0){
        if(SDL_GetTicks() < s_localServerDeadline){
            setState(StateLocalServer{.retryTime = SDL_GetTicks() + 500});
            return;
        }

        // tried but gave up
        // StateChoose says 127.0.0.1 can't be connected
        s_localServerDeadline = 0;
    }
    setState(StateChoose{.localServerFailed = std::exchange(s_localServerFailed, false)});
#else
    setState(StateInput{});
#endif
}

void ProcessConnectionError::setState(State state)
{
    m_state = std::move(state);
    const auto fnExit = []
    {
        g_client->requestProcess(PROCESSID_EXIT);
    };

    std::visit(stdf::VarDispatcher
    {
        [&fnExit, this](const StateInput &inputState)
        {
            const auto [host, port] = g_client->serverAddress();
            std::string promptXMLStr;

            if(inputState.badInput.empty()){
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
                    g_clientArgParser->serverPort.first
                );
            }
            else{
                promptXMLStr = str_printf
                (
                    R"###( <layout>                                                                                                                                               )###""\n"
                    R"###(     <par align="center">无效的输入<t color="red">%s</t></par>                                                                                          )###""\n"
                    R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>                                                )###""\n"
                    R"###(     <par align="center">留空并选择<t color="red">YES</t>重试服务器<t color="red">%s</t>:<t color="red">%d</t>，选择<t color="red">NO</t>退出游戏</par> )###""\n"
                    R"###( </layout>                                                                                                                                              )###""\n",

                    inputState.badInput.c_str(),
                    g_clientArgParser->serverPort.first,
                    host.c_str(), port
                );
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
                        setState(StateConnecting{.host = lastHost, .port = lastPort});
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

            g_client->connectServer(connectingState.host, connectingState.port, []
            {
                g_client->requestProcess(PROCESSID_LOGIN);
            });
        },

#if !MIR2X_PLATFORM_IOS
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
            else{
                const auto [host, port] = g_client->serverAddress();
                const bool stopped = g_client->serverStopping();
                promptXMLStr = str_printf
                (
                    R"###( <layout>                                                                                  )###""\n"
                    R"###(     <par align="center">%s<t color="red">%s</t>:<t color="red">%d</t>%s</par>             )###""\n"
                    R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>                           )###""\n"
                    R"###( </layout>                                                                                 )###""\n",

                    stopped ? "服务器" : "无法连接到服务器",
                    host.c_str(),
                    port,
                    stopped ? "已关闭" : ""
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
#endif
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
#if !MIR2X_PLATFORM_IOS
    if(auto localServer = std::get_if<StateLocalServer>(&m_state);
            localServer &&
            localServer->retryTime &&
            localServer->retryTime <= SDL_GetTicks()){

#if !MIR2X_PLATFORM_MOBILE
        // the run may have ended while waiting, e.g. a stop by a GM before the player picked the local server
        // a stopped server starts again, a failed one doesn't
        if(!g_localServer->running() && (g_localServer->failed() || !g_localServer->start(localServerPort()))){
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
#endif

        // there is a connection attempt in progress
        // don't retry again
        localServer->retryTime = 0;

        // connectServer() only has callback when it succeeds
        // when failed we recreate a new ProcessConnectionError and retry till s_localServerDeadline

        g_client->connectServer("127.0.0.1", localServerPort(), []
        {
            s_localServerDeadline = 0;
            g_client->requestProcess(PROCESSID_LOGIN);
        });
    }
#endif
    m_board.update(elapsed);
}

#if !MIR2X_PLATFORM_IOS
bool ProcessConnectionError::requestLocalServer()
{
#if MIR2X_PLATFORM_ANDROID
    // MainActivity.startLocalServer() binds LocalServerService
    // it runs the server in its own process

    auto env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());

    const auto activityClass = env->GetObjectClass(activity);
    if(const auto method = env->GetMethodID(activityClass, "startLocalServer", "()V")){
        env->CallVoidMethod(activity, method);
    }

    env->DeleteLocalRef(activityClass);
    env->DeleteLocalRef(activity);

    if(env->ExceptionCheck()){
        env->ExceptionClear();
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to call MainActivity.startLocalServer()");
        s_localServerFailed = true;
        return false;
    }
#else
    // a run still on, e.g. stopping, is waited for, update() starts it again when it ends
    if(!g_localServer->running() && !g_localServer->start(localServerPort())){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Local server can't start again after it aborted");
        s_localServerFailed = true;
        return false;
    }
#endif

    s_localServerFailed = false;
    s_localServerDeadline = SDL_GetTicks() + 30000;
    return true;
}

void ProcessConnectionError::startLocalServer()
{
    if(requestLocalServer()){
        setState(StateLocalServer{.retryTime = SDL_GetTicks()}); // connects at the next update()
    }
    else{
        setState(StateChoose{.localServerFailed = std::exchange(s_localServerFailed, false)});
    }
}
#endif

void ProcessConnectionError::processEvent(const SDL_Event &event)
{
    if(event.type == SDL_EVENT_QUIT){
        g_client->requestProcess(PROCESSID_EXIT);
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
