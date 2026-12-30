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
#include "processconnectioncenter.hpp"
#include "processlogin.hpp"
#include "lanbrowser.hpp"

#include "serverapi.hpp"
#include "localserver.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;
extern std::unique_ptr<LocalServer> g_localServer;

// the local server takes a few seconds to load, connections fail till it listens
// has to outlive ProcessConnectionCenter since each failure creates a new ProcessConnectionCenter, they retry till this SDL_GetTicks(), 0 if not waiting
static class LocalServerRetryTimer
{
    private:
        uint64_t m_deadline = 0;

    public:
        bool isStarted()
        {
            return m_deadline > 0;
        }

        bool isExpired()
        {
            return m_deadline > 0 && SDL_GetTicks() >= m_deadline;
        }

        void beginRetry()
        {
            m_deadline = SDL_GetTicks() + 30000;
        }

        void clearRetry()
        {
            m_deadline = 0;
        }
}
s_localServerTimer {};

namespace
{
    std::u8string escapeXML(const std::u8string_view &text)
    {
        std::u8string result;
        for(const char8_t ch: text){
            switch(ch){
                case u8'&': result += u8"&amp;";  break;
                case u8'<': result += u8"&lt;";   break;
                case u8'>': result += u8"&gt;";   break;
                case u8'"': result += u8"&quot;"; break;
                case u8'\'': result += u8"&apos;"; break;
                default: result.push_back(ch);    break;
            }
        }
        return result;
    }

    std::u8string optionXML(const std::u8string &label)
    {
        std::u8string result = u8"<layout><par>";
        result += escapeXML(label);
        result += u8"</par></layout>";
        return result;
    }

    bool validServerAddressInput(const std::string &input)
    {
        return std::ranges::all_of(input, [](char ch)
        {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch == '.') || (ch == '-') || (ch == ':');
        });
    }
}

ProcessConnectionCenter::ProcessConnectionCenter(InitArgs initArgs)
    : m_board
      {{
          .dir = DIR_NONE,

          .x = []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
          .y = []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; },
      }}
{
    if(s_localServerTimer.isStarted()){
        if(!s_localServerTimer.isExpired()){
            setState(StateLocalServer{.retryTime = SDL_GetTicks() + 500});
            return;
        }

        // tried but gave up
        // StateChoose says 127.0.0.1 can't be connected
        s_localServerTimer.clearRetry();
    }

    setState(StateChoose
    {
        .noServer = initArgs.noServer,
        .localServerFailed = initArgs.localServerFailed,
        .errorMessage = std::move(initArgs.initialMessage),
    });
}

void ProcessConnectionCenter::setState(State state)
{
    m_state = std::move(state);
    std::visit([this](const auto &state){ enterState(state); }, m_state);
}

void ProcessConnectionCenter::enterState(const StateInput &inputState)
{
    m_lanBrowser.reset();
    m_board.waitInput(
    {
        .layoutString = to_u8rawstr(buildInputPrompt(inputState)),
        .ime = IME_SYSTEM,

        .onAccept = [this](std::u8string input)
        {
            submitServerAddress(std::string(input.begin(), input.end()));
        },

        .onReject = []{ g_client->requestExit(); },
        .validate = [](std::string, std::string input)
        {
            return validServerAddressInput(input);
        },
    });
}

void ProcessConnectionCenter::enterState(const StateConnecting &connectingState)
{
    m_lanBrowser.reset();
    m_board.waitChoice(
    {
        .layoutString = to_u8rawstr(buildConnectingPrompt(connectingState)),
        .onReject = []{ g_client->requestExit(); },
    });

    connectToServer(connectingState.host, connectingState.port);
}

void ProcessConnectionCenter::enterState(const StateChoose &chooseState)
{
    ensureLanBrowser();
    m_chooseOptions = buildChooseOptions();

    m_board.waitChoice(
    {
        .layoutString = to_u8rawstr(buildChoosePrompt(chooseState)),
        .choiceList = buildChoiceXML(),

        .onAccept = [this](size_t choice)
        {
            chooseOption(choice);
        },

        .onReject = []{ g_client->requestExit(); },
    });
}

void ProcessConnectionCenter::enterState(const StateLocalServer &chooseLocalServer)
{
    m_lanBrowser.reset();
    m_board.waitChoice(
    {
        .layoutString = to_u8rawstr(buildLocalServerPrompt(chooseLocalServer)),
        .onReject = []{ g_client->requestExit(); },
    });
}

std::string ProcessConnectionCenter::buildInputPrompt(const StateInput &inputState) const
{
    const auto [host, port] = g_client->serverAddress();
    const bool hasServer = !host.empty();
    const int defaultPort = g_clientArgParser->serverPort.first;

    if(inputState.badInput.empty()){
        if(hasServer){
            if(g_client->serverStopping()){
                return str_printf
                (
                    R"###( <layout>                                                                                                      )###""\n"
                    R"###(     <par align="center">服务器<t color="red">%s</t>:<t color="red">%d</t>已关闭</par>                         )###""\n"
                    R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>       )###""\n"
                    R"###(     <par align="center">留空并选择<t color="red">YES</t>重试此服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
                    R"###( </layout>                                                                                                     )###""\n",

                    host.c_str(),
                    port,
                    defaultPort
                );
            }
            else{
                return str_printf
                (
                    R"###( <layout>                                                                                                      )###""\n"
                    R"###(     <par align="center">无法连接到服务器<t color="red">%s</t>:<t color="red">%d</t></par>                     )###""\n"
                    R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par>       )###""\n"
                    R"###(     <par align="center">留空并选择<t color="red">YES</t>重试此服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
                    R"###( </layout>                                                                                                     )###""\n",

                    host.c_str(),
                    port,
                    defaultPort
                );
            }
        }

        return str_printf
        (
            R"###( <layout>                                                                                                )###""\n"
            R"###(     <par align="center">请输入服务器<t color="red">地址</t>:<t color="red">端口</t>，默认端口为%d</par> )###""\n"
            R"###(     <par align="center">选择<t color="red">YES</t>连接，选择<t color="red">NO</t>退出游戏</par>         )###""\n"
            R"###( </layout>                                                                                               )###""\n",

            defaultPort
        );
    }

    if(hasServer){
        return str_printf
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

    return str_printf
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

std::string ProcessConnectionCenter::buildConnectingPrompt(const StateConnecting &connectingState) const
{
    return str_printf
    (
        R"###( <layout>                                                                                )###""\n"
        R"###(     <par align="center">正在连接服务器<t color="red">%s</t>:<t color="red">%d</t></par> )###""\n"
        R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>                         )###""\n"
        R"###( </layout>                                                                               )###""\n",

        connectingState.host.c_str(),
        connectingState.port
    );
}

std::string ProcessConnectionCenter::buildChoosePrompt(const StateChoose &chooseState) const
{
    if(chooseState.localServerFailed){
        return
            R"###( <layout>                                                                                                  )###""\n"
            R"###(     <par align="center">本地服务器启动失败，详见日志</par>                                                )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n";
    }

    if(chooseState.noServer){
        return
            R"###( <layout>                                                                                                  )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n";
    }

    const auto [host, port] = g_client->serverAddress();
    if(g_client->serverStopping()){
        return str_printf
        (
            R"###( <layout>                                                                                                  )###""\n"
            R"###(     <par align="center">服务器<t color="red">%s</t>:<t color="red">%d</t>已关闭</par>                     )###""\n"
            R"###(     <par align="center">%s</par>                                                                          )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n",

            host.c_str(),
            port,
            chooseState.errorMessage.c_str()
        );
    }
    else{
        return str_printf
        (
            R"###( <layout>                                                                                                  )###""\n"
            R"###(     <par align="center">无法连接到服务器<t color="red">%s</t>:<t color="red">%d</t></par>                 )###""\n"
            R"###(     <par align="center">%s</par>                                                                          )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n",

            host.c_str(),
            port,
            chooseState.errorMessage.c_str()
        );
    }
}

std::string ProcessConnectionCenter::buildLocalServerPrompt(const StateLocalServer &) const
{
    return
        R"###( <layout>                                                        )###""\n"
        R"###(     <par align="center">正在启动本地服务器</par>                )###""\n"
        R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par> )###""\n"
        R"###( </layout>                                                       )###""\n";
}

std::vector<std::u8string> ProcessConnectionCenter::buildChoiceXML() const
{
    std::vector<std::u8string> choiceXMLList;
    choiceXMLList.reserve(m_chooseOptions.size());
    for(const auto &option: m_chooseOptions){
        choiceXMLList.push_back(optionXML(option.label));
    }
    return choiceXMLList;
}

void ProcessConnectionCenter::submitServerAddress(std::string addr)
{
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
}

void ProcessConnectionCenter::connectToServer(std::string host, int port)
{
    // the callback must not capture this
    // switching to PROCESSID_LOGIN destroys this process

    g_localServer.reset();
    g_client->connectServer(std::move(host), port, []
    {
        g_client->requestProcess<ProcessLogin>();
    });
}

void ProcessConnectionCenter::chooseOption(size_t choice)
{
    if(choice >= m_chooseOptions.size()){
        return;
    }

    const auto option = m_chooseOptions[choice];
    switch(option.type){
        case ChooseOption::Type::lan:
            setState(StateConnecting{.host = option.host, .port = option.port});
            break;
        case ChooseOption::Type::createLocal:
            startLocalServer();
            break;
        case ChooseOption::Type::input:
            setState(StateInput{});
            break;
    }
}

bool ProcessConnectionCenter::advanceLocalServer(StateLocalServer &localServer)
{
    if(!localServer.retryTime || localServer.retryTime > SDL_GetTicks()){
        return true;
    }

    // the run may have ended while waiting, e.g. a stop by a GM before the player picked the local server
    // a stopped server starts again, a failed one doesn't
    if(!g_localServer || (!g_localServer->running() && (g_localServer->failed() || !g_localServer->start(g_clientArgParser->serverPort.first)))){
        s_localServerTimer.clearRetry();
        setState(StateChoose{.localServerFailed = true});
        return false;
    }

    // loading takes long in a debug build, it doesn't count for the deadline
    if(g_localServer->status() != SVRSTAT_RUNNING){
        localServer.retryTime = SDL_GetTicks() + 500;
        s_localServerTimer.beginRetry();
        return true;
    }

    // there is a connection attempt in progress
    // don't retry again
    localServer.retryTime = 0;

    // connectServer() only has callback when it succeeds
    // when failed we recreate a new ProcessConnectionCenter and retry till s_localServerTimer
    g_client->connectServer("127.0.0.1", g_clientArgParser->serverPort.first, []
    {
        s_localServerTimer.clearRetry();
        g_client->requestProcess<ProcessLogin>();
    });
    return true;
}

void ProcessConnectionCenter::ensureLanBrowser()
{
    if(!m_lanBrowser){
        m_lanBrowser = std::make_unique<LanBrowser>();
    }
}

std::vector<ProcessConnectionCenter::ChooseOption> ProcessConnectionCenter::buildChooseOptions() const
{
    std::vector<ChooseOption> optionList;

    if(m_lanBrowser){
        for(const auto &server: m_lanBrowser->servers()){
            const auto &reply = server.reply;
            const auto &hname = reply.hostName.empty() ? reply.ip : reply.hostName;
            const auto &label = str_printf(u8"局域网 %s 在线人数 %d", to_cstr(hname), to_d(reply.playerCount));
            optionList.push_back(ChooseOption
            {
                .type = ChooseOption::Type::lan,
                .key = "lan:" + reply.ip + ":" + std::to_string(reply.port),
                .host = reply.ip,
                .port = reply.port,
                .label = std::move(label),
            });
        }
    }

    optionList.push_back(ChooseOption
    {
        .type = ChooseOption::Type::createLocal,
        .key = "create-local",
        .label = u8"创建本地服务器",
    });

    optionList.push_back(ChooseOption
    {
        .type = ChooseOption::Type::input,
        .key = "input",
        .label = u8"输入服务器地址",
    });

    return optionList;
}

void ProcessConnectionCenter::refreshChooseOptions()
{
    if(!m_lanBrowser || !std::holds_alternative<StateChoose>(m_state)){
        return;
    }

    auto newOptions = buildChooseOptions();
    bool unchanged = (newOptions.size() == m_chooseOptions.size());
    for(size_t i = 0; unchanged && i < newOptions.size(); ++i){
        unchanged = (newOptions[i].key == m_chooseOptions[i].key) && (newOptions[i].label == m_chooseOptions[i].label);
    }
    if(unchanged){
        return;
    }

    const auto oldSelected = m_board.selectedIndex();
    std::optional<size_t> newSelected;

    if(oldSelected){
        newSelected = 0;

        std::string oldKey;
        if(*oldSelected < m_chooseOptions.size()){
            oldKey = m_chooseOptions[*oldSelected].key;
        }

        for(size_t i = 0; i < newOptions.size(); ++i){
            if(newOptions[i].key == oldKey){
                newSelected = i;
                break;
            }
        }
    }

    m_chooseOptions = std::move(newOptions);
    m_board.updateChoices(buildChoiceXML(), newSelected);
}

void ProcessConnectionCenter::draw() const
{
    const SDLDeviceHelper::RenderNewFrame newFrame;
    m_board.drawRoot({});
}

void ProcessConnectionCenter::update(double elapsed)
{
    if(std::holds_alternative<StateChoose>(m_state) && m_lanBrowser){
        m_lanBrowser->poll();
        refreshChooseOptions();
    }

    if(auto localServer = std::get_if<StateLocalServer>(&m_state); localServer){
        if(!advanceLocalServer(*localServer)){
            return;
        }
    }
    m_board.update(elapsed);
}

bool ProcessConnectionCenter::requestLocalServer()
{
    if(!g_localServer){
        g_localServer = std::make_unique<LocalServer>();
    }

    // a run still on, e.g. stopping, is waited for, update() starts it again when it ends
    // start() logs why it fails
    if(!g_localServer->running() && !g_localServer->start(g_clientArgParser->serverPort.first)){
        return false;
    }

    s_localServerTimer.beginRetry();
    return true;
}

void ProcessConnectionCenter::startLocalServer()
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

void ProcessConnectionCenter::processEvent(const SDL_Event &event)
{
    if(event.type == SDL_EVENT_QUIT){
        g_client->requestExit();
        return;
    }
    m_board.processEventRoot(event, true, {});
}

std::optional<std::pair<std::string, int>> ProcessConnectionCenter::parseServerAddress(const std::string &addr)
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
