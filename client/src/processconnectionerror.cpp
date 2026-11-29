#include <utility>
#include <optional>
#include <algorithm>
#include "strf.hpp"
#include "client.hpp"
#include "sdldevice.hpp"
#include "clientargparser.hpp"
#include "processconnectionerror.hpp"

extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

ProcessConnectionError::ProcessConnectionError()
    : m_board(
            DIR_NONE,
            []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
            []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; },
            false)
{
    const auto [host, port] = g_client->serverAddress();
    m_promptXMLStr = str_printf
    (
        R"###( <layout>                                                                             )###""\n"
        R"###(     <par align="center">无法连接到服务器<t color="red">%s:%d</t></par>               )###""\n"
        R"###(     <par align="center">请输入服务器<t color="red">地址:端口</t>，默认端口为%d</par> )###""\n"
        R"###(     <par align="center">留空则重试此服务器，按NO退出游戏</par>                       )###""\n"
        R"###( </layout>                                                                            )###""\n",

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
                    R"###( <layout>                                                                             )###""\n"
                    R"###(     <par align="center">无效的输入<t color="red">%s</t></par>                        )###""\n"
                    R"###(     <par align="center">请输入服务器<t color="red">地址:端口</t>，默认端口为%d</par> )###""\n"
                    R"###(     <par align="center">留空则重试服务器<t color="red">%s:%d</t>，按NO退出游戏</par> )###""\n"
                    R"###( </layout>                                                                            )###""\n",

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
        R"###( <layout>                                                             )###""\n"
        R"###(     <par align="center">正在连接服务器<t color="red">%s:%d</t></par> )###""\n"
        R"###(     <par align="center">按NO退出游戏</par>                           )###""\n"
        R"###( </layout>                                                            )###""\n",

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
    if(!m_board.show()){
        prompt();
    }
    m_board.update(elapsed);
}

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
