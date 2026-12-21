#pragma once
#include "dbcomid.hpp"
#include "monster.hpp"

// master is optional, i.e. spawned by 怪物召唤商人, then it acts as a normal monster with no master SC bonus
class ServerTaoSummon: public Monster
{
    protected:
        int m_masterSC[2] = {0, 0};

    public:
        ServerTaoSummon(uint32_t argMonID, uint64_t argMapUID, int argX, int argY, int argDir, uint64_t masterUID)
            : Monster(argMonID, argMapUID, argX, argY, argDir, masterUID)
        {}

    public:
        corof::awaitable<> onActivate() override
        {
            co_await BattleObject::onActivate();
            if(masterUID()){
                switch(const auto mpk = co_await m_actorPod->send(masterUID(), AM_CHECKMASTER); mpk.type()){
                    case AM_CHECKMASTEROK:
                        {
                            const auto amCMOK = mpk.conv<AMCheckMasterOK>();

                            m_masterSC[0] = amCMOK.sc[0];
                            m_masterSC[1] = amCMOK.sc[1];
                            break;
                        }
                    default:
                        {
                            goDie();
                            co_return;
                        }
                }
            }
            co_await runAICoro();
        }
};
