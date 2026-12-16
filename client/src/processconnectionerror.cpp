#include <utility>
#include <optional>
#include <algorithm>
#include "log.hpp"
#include "strf.hpp"
#include "client.hpp"
#include "sdldevice.hpp"
#include "clientargparser.hpp"
#include "processconnectionerror.hpp"

#if MIR2X_PLATFORM_ANDROID
#include <jni.h>
#include <SDL3/SDL_system.h>
#endif

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

#if MIR2X_PLATFORM_ANDROID
// the local server takes a few seconds to load, connections fail till it listens
// each failure creates a new ProcessConnectionError, they retry till this SDL_GetTicks(), 0 if not waiting
static uint64_t s_localServerDeadline = 0;

static const char *s_localServerXMLStr =
    R"###( <layout>                                                      )###""\n"
    R"###(     <par align="center">正在启动本地服务器</par>              )###""\n"
    R"###(     <par align="center">按<t color="red">NO</t>退出游戏</par> )###""\n"
    R"###( </layout>                                                     )###""\n";
#endif

ProcessConnectionError::ProcessConnectionError()
    : m_board(
            DIR_NONE,
            []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
            []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; },
            false)
{
#if MIR2X_PLATFORM_ANDROID
    if(s_localServerDeadline){
        if(SDL_GetTicks() < s_localServerDeadline){
            m_connecting = true;
            m_retryTime = SDL_GetTicks() + 500;
            m_promptXMLStr = s_localServerXMLStr;

            prompt();
            return;
        }

        // gave up, the prompt below says 127.0.0.1 can't be connected
        s_localServerDeadline = 0;
    }
#endif

    const auto [host, port] = g_client->serverAddress();
    m_promptXMLStr = str_printf
    (
        R"###( <layout>                                                                                                )###""\n"
        R"###(     <par align="center">无法连接到服务器<t color="red">%s</t>:<t color="red">%d</t></par>               )###""\n"
        R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par> )###""\n"
        R"###(     <par align="center">留空则重试此服务器，按<t color="red">NO</t>退出游戏</par>                       )###""\n"
        R"###( </layout>                                                                                               )###""\n",

        host.c_str(), port,
        g_clientArgParser->serverPort.first
    );

    prompt();
}

void ProcessConnectionError::prompt()
{
    if(m_connecting){
        m_board.waitChoice(to_u8rawstr(m_promptXMLStr), {}, false, nullptr, []
        {
            g_client->requestProcess(PROCESSID_EXIT);
        });
        return;
    }

#if MIR2X_PLATFORM_ANDROID
    if(!m_addressInput){
        // type a server address, or run the server on this phone, LocalServerService
        const auto [host, port] = g_client->serverAddress();
        m_board.waitChoice(to_u8rawstr(str_printf
        (
            R"###( <layout>                                                                                  )###""\n"
            R"###(     <par align="center">无法连接到服务器<t color="red">%s</t>:<t color="red">%d</t></par> )###""\n"
            R"###(     <par align="center">按<t color="red">NO</t>退出游戏</par>                             )###""\n"
            R"###( </layout>                                                                                 )###""\n",

            host.c_str(), port
        )),

        {
            u8R"###(<layout><par>输入服务器地址</par></layout>)###",
            u8R"###(<layout><par>使用本地服务器</par></layout>)###",
        },

        false, [this](size_t choice)
        {
            if(choice == 0){
                m_addressInput = true;
            }
            else{
                startLocalServer();
            }
        },

        []
        {
            g_client->requestProcess(PROCESSID_EXIT);
        });
        return;
    }
#endif

    m_board.waitInput(
    {
        .layoutString = to_u8rawstr(m_promptXMLStr),
        .ime = IME_SYSTEM, // shows the on-screen keyboard on Android

        .onAccept = [this](std::u8string input)
        {
            const std::string addr(input.begin(), input.end());
            if(addr.empty()){
                const auto [lastHost, lastPort] = g_client->serverAddress();
                connectServer(lastHost, lastPort); // copies lastHost before g_client->connectServer() overwrites it
            }
            else if(auto parsed = parseServerAddress(addr)){
                connectServer(std::move(parsed->first), parsed->second >= 0 ? parsed->second : g_clientArgParser->serverPort.first);
            }
            else{
                const auto [lastHost, lastPort] = g_client->serverAddress();
                m_promptXMLStr = str_printf
                (
                    R"###( <layout>                                                                                                                   )###""\n"
                    R"###(     <par align="center">无效的输入<t color="red">%s</t></par>                                                              )###""\n"
                    R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>                    )###""\n"
                    R"###(     <par align="center">留空则重试服务器<t color="red">%s</t>:<t color="red">%d</t>，按<t color="red">NO</t>退出游戏</par> )###""\n"
                    R"###( </layout>                                                                                                                  )###""\n",

                    addr.c_str(),
                    g_clientArgParser->serverPort.first,
                    lastHost.c_str(), lastPort
                );
            }
        },

        .onReject = []
        {
            g_client->requestProcess(PROCESSID_EXIT);
        },

        .validate = [](std::string, std::string input)
        {
            return std::ranges::all_of(input, [](char ch)
            {
                return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch == '.') || (ch == '-') || (ch == ':');
            });
        },
    });
}

void ProcessConnectionError::draw() const
{
    const SDLDeviceHelper::RenderNewFrame newFrame;
    m_board.drawRoot({});
}

void ProcessConnectionError::connectServer(std::string host, int port)
{
    // stay here until connected
    // a failure creates a new ProcessConnectionError for this address

    m_connecting = true;
    m_promptXMLStr = str_printf
    (
        R"###( <layout>                                                                                )###""\n"
        R"###(     <par align="center">正在连接服务器<t color="red">%s</t>:<t color="red">%d</t></par> )###""\n"
        R"###(     <par align="center">按<t color="red">NO</t>退出游戏</par>                           )###""\n"
        R"###( </layout>                                                                               )###""\n",

        host.c_str(), port
    );

    // the callback must not capture this
    // switching to PROCESSID_LOGIN destroys this process

    g_client->connectServer(std::move(host), port, []
    {
        g_client->requestProcess(PROCESSID_LOGIN);
    });
}

void ProcessConnectionError::update(double elapsed)
{
#if MIR2X_PLATFORM_ANDROID
    if(m_retryTime && SDL_GetTicks() >= m_retryTime){
        m_retryTime = 0;
        connectLocalServer();
    }
#endif

    if(!m_board.show()){
        prompt();
    }
    m_board.update(elapsed);
}

#if MIR2X_PLATFORM_ANDROID
void ProcessConnectionError::startLocalServer()
{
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
        return;
    }

    s_localServerDeadline = SDL_GetTicks() + 30000;
    m_connecting = true;
    m_promptXMLStr = s_localServerXMLStr;
    connectLocalServer();
}

void ProcessConnectionError::connectLocalServer()
{
    // LocalServerService doesn't set --client-port, the server listens on its default port
    g_client->connectServer("127.0.0.1", argf::defVal::clientPort, []
    {
        s_localServerDeadline = 0;
        g_client->requestProcess(PROCESSID_LOGIN);
    });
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
