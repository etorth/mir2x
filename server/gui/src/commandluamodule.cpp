#include "luaf.hpp"
#include "actorpool.hpp"
#include "serdesmsg.hpp"
#include "server.hpp"
#include "servergui.hpp"
#include "syncdriver.hpp"
#include "serverluamodule.hpp"
#include "serverluaobject.hpp"
#include "commandluamodule.hpp"

extern ServerGUI *g_gui;
extern std::unique_ptr<Server> g_server;

CommandLuaModule::CommandLuaModule(uint32_t cwid)
    : ServerLuaModule()
    , m_CWID(cwid)
{
    bindFunction("asyncEval", [this](std::string code, sol::this_state s)
    {
        std::vector<sol::object> resList;
        try{
            if(!g_server->actorPool->running()){
                throw fflpanic("actor pool is not running");
            }

            // created at the first eval of each run
            // a server stop removes it

            if(!g_server->actorPool->checkUIDValid(uidf::getServerLuaObjectUID(CWID()))){
                if(g_server->gameFrozen()){
                    throw fflpanic("server is stopping");
                }

                auto p = new ServerLuaObject(CWID());
                p->activate();
            }

            switch(const auto rmpk = SyncDriver().forward(uidf::getServerLuaObjectUID(CWID()), {AM_REMOTECALL, cerealf::serialize(SDRemoteCall
            {
                .code = code,
                .args = luaf::luaNil(),
            })});

            rmpk.type()){
                case AM_SDBUFFER:
                    {
                        sol::state_view sv(s);
			auto sdRCR = rmpk.deserialize<SDRemoteCallResult>();

                        if(sdRCR.error.empty()){
                            for(auto & var: sdRCR.varList){
                                resList.emplace_back(luaf::buildLuaObj(sv, std::move(var)));
                            }
                        }
                        else{
                            fflassert(sdRCR.varList.empty(), sdRCR.error, sdRCR.varList);
                            for(const auto &line: sdRCR.error){
                                g_gui->addCWLogString(CWID(), 2, ">>>", line.c_str());
                            }
                        }
                        return sol::as_returns(resList);
                    }
                case AM_BADACTORPOD:
                    {
                        throw fflpanic("can not reach SLO");
                    }
                default:
                    {
                        throw fflpanic("invalid message type: {}", mpkName(rmpk.type()));
                    }
            }
        }
        catch(const std::exception &e){
            g_gui->addCWLogString(CWID(), 2, ">>>", e.what());
        }
        catch(...){
            g_gui->addCWLogString(CWID(), 2, ">>>", "unknown error");
        }

        return sol::as_returns(resList);
    });

    g_gui->regLuaExport(this, cwid);
}
