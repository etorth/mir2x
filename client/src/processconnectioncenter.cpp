#include <utility>
#include <variant>
#include <optional>
#include <memory>
#include <algorithm>
#include "log.hpp"
#include "stdf.hpp"
#include "strf.hpp"
#include "xmlf.hpp"
#include "utf8f.hpp"
#include "totype.hpp"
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
        bool m_discover = true;

    public:
        bool isStarted()
        {
            return m_deadline > 0;
        }

        bool isExpired()
        {
            return m_deadline > 0 && SDL_GetTicks() >= m_deadline;
        }

        bool discover() const
        {
            return m_discover;
        }

        void beginRetry(bool discover)
        {
            m_deadline = SDL_GetTicks() + 30000;
            m_discover = discover;
        }

        void clearRetry()
        {
            m_deadline = 0;
        }
}
s_localServerTimer {};

ProcessConnectionCenter::ProcessConnectionCenter(InitArgs initArgs)
    : Process(SDLDevice::onlyFullscreen() ? std::make_tuple(640, 480)
                                          : std::make_tuple(SDLDevice::WINDOW_INIT_W, SDLDevice::WINDOW_INIT_H))
    , m_board
      {{
          .dir = DIR_NONE,

          .x = []{ return std::get<0>(g_sdlDevice->getWindowLogicalSize()) / 2; },
          .y = []{ return std::get<1>(g_sdlDevice->getWindowLogicalSize()) / 2; },
      }}
{
    if(s_localServerTimer.isStarted()){
        if(!s_localServerTimer.isExpired()){
            setState(StateLocalServer
            {
                .retryTime = SDL_GetTicks() + 500,
                .discover = s_localServerTimer.discover(),
            });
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
            return std::ranges::all_of(input, [](char ch)
            {
                return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch == '.') || (ch == '-') || (ch == ':');
            });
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
        .onChoiceChange = [this](size_t index){ changeChoice(index); },
    });

    connectToServer(connectingState.host, connectingState.port);
}

void ProcessConnectionCenter::enterState(const StateChoose &chooseState)
{
    if(!m_lanBrowser){
        m_lanBrowser = std::make_unique<LanBrowser>();
    }

    m_choiceList = buildChoiceList();
    if(!m_choiceList.empty()){
        changeChoice(0);
    }

    m_board.waitChoice(
    {
        .layoutString = to_u8rawstr(buildChoosePrompt(chooseState)),
        .choiceList = buildChoiceXML(),

        .onAccept = [this](size_t choice)
        {
            chooseOption(choice);
        },

        .onReject = []{ g_client->requestExit(); },
        .onChoiceChange = [this](size_t index){ changeChoice(index); },
    });
}

void ProcessConnectionCenter::enterState(const StateLocalServer &chooseLocalServer)
{
    m_lanBrowser.reset();
    m_board.waitChoice(
    {
        .layoutString = to_u8rawstr(buildLocalServerPrompt(chooseLocalServer)),
        .onReject = []{ g_client->requestExit(); },
        .onChoiceChange = [this](size_t index){ changeChoice(index); },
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
            R"###(     %s                                                                                                    )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n",

            host.c_str(),
            port,
            xmlf::buildXMLString("par", chooseState.errorMessage, {{"align", "center"}}).c_str()
        );
    }
    else{
        return str_printf
        (
            R"###( <layout>                                                                                                  )###""\n"
            R"###(     <par align="center">无法连接到服务器<t color="red">%s</t>:<t color="red">%d</t></par>                 )###""\n"
            R"###(     %s                                                                                                    )###""\n"
            R"###(     <par align="center">选择加入局域网服务器，或者创建本地服务器，选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                                                                 )###""\n",

            host.c_str(),
            port,
            xmlf::buildXMLString("par", chooseState.errorMessage, {{"align", "center"}}).c_str()
        );
    }
}

std::string ProcessConnectionCenter::buildLocalServerPrompt(const StateLocalServer &localServer) const
{
    if(localServer.discover){
        return
            R"###( <layout>                                                        )###""\n"
            R"###(     <par align="center">正在启动本地服务器</par>                )###""\n"
            R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par> )###""\n"
            R"###( </layout>                                                       )###""\n";
    }

    return
        R"###( <layout>                                                                    )###""\n"
        R"###(     <par align="center">正在启动本地服务器（不在局域网中显示）</par>        )###""\n"
        R"###(     <par align="center">选择<t color="red">NO</t>退出游戏</par>             )###""\n"
        R"###( </layout>                                                                   )###""\n";
}

std::vector<std::u8string> ProcessConnectionCenter::buildChoiceXML() const
{
    std::vector<std::u8string> result;
    result.reserve(m_choiceList.size());

    for(const auto &option: m_choiceList){
        result.push_back(std::visit(stdf::VarDispatcher{[](const auto &choice){ return choice.label; }}, option));
    }
    return result;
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
    if(choice >= m_choiceList.size()){
        return;
    }

    std::visit(stdf::VarDispatcher
    {
        [this](const ChoiceLanServer &choice)
        {
            setState(StateConnecting
            {
                .host = choice.ip,
                .port = choice.port,
            });
        },

        [this](const ChoiceCreateLocalServer &choice)
        {
            startLocalServer(choice.discover);
        },

        [this](const ChoiceInputServerAddress &)
        {
            setState(StateInput{});
        }
    },

    m_choiceList[choice]);
}

void ProcessConnectionCenter::changeChoice(size_t choice)
{
    if(choice >= m_choiceList.size()){
        return;
    }

    std::visit(stdf::VarDispatcher{[this](const auto &choice){ m_choiceTag = choice.tag(); }}, m_choiceList[choice]);
}

bool ProcessConnectionCenter::advanceLocalServer(StateLocalServer &localServer)
{
    if(!localServer.retryTime || localServer.retryTime > SDL_GetTicks()){
        return true;
    }

    // the run may have ended while waiting, e.g. a stop by a GM before the player picked the local server
    // a stopped server starts again, a failed one doesn't
    if(!g_localServer || (!g_localServer->running() && (g_localServer->failed() || !g_localServer->start(g_clientArgParser->serverPort.first, localServer.discover)))){
        s_localServerTimer.clearRetry();
        setState(StateChoose{.localServerFailed = true});
        return false;
    }

    // loading takes long in a debug build, it doesn't count for the deadline
    if(g_localServer->status() != SVRSTAT_RUNNING){
        localServer.retryTime = SDL_GetTicks() + 500;
        s_localServerTimer.beginRetry(localServer.discover);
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

std::vector<ProcessConnectionCenter::ChoiceVar> ProcessConnectionCenter::buildChoiceList() const
{
    std::vector<ChoiceVar> result;
    if(m_lanBrowser){
        for(const auto &server: m_lanBrowser->servers()){
            const auto &reply = server.reply;

            // show the ip if it's not utf8
            // a windows server gives its host name in the system code page, e.g. GBK
            const auto &hname = (reply.hostName.empty() || !utf8f::valid(reply.hostName) || reply.hostName == "localhost" || reply.hostName == "localhost.localdomain") ? reply.ip : reply.hostName;
            result.push_back(ChoiceLanServer
            {
                .ip = reply.ip,
                .port = reply.port,
                .label = std::u8string(u8"<layout><par>局域网 ")
                       + to_u8str(xmlf::buildXMLString("t", hname, {{"color","green"}}))
                       + u8" 在线人数 "
                       + to_u8str(xmlf::buildXMLString("t", std::to_string(reply.playerCount), {{"color","green"}}))
                       + u8"</par></layout>",
            });
        }
    }

    result.push_back(ChoiceCreateLocalServer
    {
        .discover = true,
        .label = u8"<layout><par>创建本地服务器</par></layout>",
    });

    result.push_back(ChoiceCreateLocalServer
    {
        .discover = false,
        .label = u8"<layout><par>创建本地服务器并隐藏</par></layout>",
    });

    result.push_back(ChoiceInputServerAddress
    {
        .label = u8"<layout><par>输入服务器地址</par></layout>",
    });

    return result;
}

void ProcessConnectionCenter::refreshChooseOptions()
{
    if(!m_lanBrowser || !std::holds_alternative<StateChoose>(m_state)){
        return;
    }

    const auto fnGetChoiceTag = [](const ChoiceVar &choice)
    {
        return std::visit(stdf::VarDispatcher{[](const auto &choice){ return choice.tag(); }}, choice);
    };

    const auto fnGetChoiceLabel = [](const ChoiceVar &choice)
    {
        return std::visit(stdf::VarDispatcher{[](const auto &choice){ return choice.label; }}, choice);
    };

    // the label has the player count
    // it can change while the tag doesn't, which refreshes the choices
    auto newChoiceList = buildChoiceList();
    if(std::ranges::equal(m_choiceList, newChoiceList, [&fnGetChoiceTag, &fnGetChoiceLabel](const ChoiceVar &x, const ChoiceVar &y)
    {
        return fnGetChoiceTag(x) == fnGetChoiceTag(y) && fnGetChoiceLabel(x) == fnGetChoiceLabel(y);
    })){
        return;
    }

    std::string oldTag = m_choiceTag;
    if(oldTag.empty()){
        if(const auto oldSelected = m_board.selectedIndex(); oldSelected.has_value() && oldSelected.value() < m_choiceList.size()){
            oldTag = fnGetChoiceTag(m_choiceList[oldSelected.value()]);
        }
    }

    m_choiceList = std::move(newChoiceList);

    std::optional<size_t> newSelected;
    if(!oldTag.empty()){
        for(size_t i = 0; i < m_choiceList.size(); ++i){
            if(fnGetChoiceTag(m_choiceList[i]) == oldTag){
                newSelected = i;
                break;
            }
        }
    }

    if(!newSelected && !m_choiceList.empty()){
        newSelected = 0;
    }

    if(newSelected.has_value()){
        m_choiceTag = fnGetChoiceTag(m_choiceList[newSelected.value()]);
    }
    else{
        m_choiceTag.clear();
    }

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

bool ProcessConnectionCenter::requestLocalServer(bool discover)
{
    if(!g_localServer){
        g_localServer = std::make_unique<LocalServer>();
    }

    // a run still on, e.g. stopping, is waited for, update() starts it again when it ends
    // start() logs why it fails
    if(!g_localServer->running() && !g_localServer->start(g_clientArgParser->serverPort.first, discover)){
        return false;
    }

    s_localServerTimer.beginRetry(discover);
    return true;
}

void ProcessConnectionCenter::startLocalServer(bool discover)
{
    if(requestLocalServer(discover)){
        setState(StateLocalServer
        {
            .retryTime = SDL_GetTicks(), // connects at the next update()
            .discover = discover,
        });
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
