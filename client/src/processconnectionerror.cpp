#include <utility>
#include <optional>
#include <algorithm>
#include "strf.hpp"
#include "xmlf.hpp"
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
    prompt();
}

void ProcessConnectionError::prompt()
{
    // no command line on Android, the server address can only be given here
    const auto [host, port] = g_client->serverAddress();

    std::string layout = "<layout>";
    layout += xmlf::toParString("无法连接到服务器%s:%d", host.c_str(), port);

    if(!m_error.empty()){
        layout += xmlf::toParString("无效的服务器地址：%s", m_error.c_str());
    }

    layout += xmlf::toParString("请输入服务器地址，格式为：域名[:端口]或IP[:端口]，默认端口为%d", g_clientArgParser->serverPort.first);
    layout += "<par>留空则重新连接此服务器</par>";
    layout += "</layout>";

    m_board.waitInput(
    {
        .layoutString = to_u8rawstr(layout),
        .ime = IME_SYSTEM, // shows the on-screen keyboard on Android

        .onAccept = [this](std::u8string input)
        {
            const std::string addr(input.begin(), input.end());
            if(addr.empty()){
                const auto [lastHost, lastPort] = g_client->serverAddress();
                g_client->connectServer(lastHost, lastPort); // copies lastHost before connectServer() overwrites it
                g_client->requestProcess(PROCESSID_LOGIN);
            }
            else if(auto parsed = parseServerAddress(addr)){
                g_client->connectServer(std::move(parsed->first), parsed->second >= 0 ? parsed->second : g_clientArgParser->serverPort.first);
                g_client->requestProcess(PROCESSID_LOGIN);
            }
            else{
                m_error = addr; // the board hides itself after onAccept returns, update() asks again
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
