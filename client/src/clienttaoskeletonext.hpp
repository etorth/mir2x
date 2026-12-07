#pragma once
#include "pathf.hpp"
#include "clientmonster.hpp"

class ClientTaoSkeletonExt: public ClientMonster
{
    public:
        ClientTaoSkeletonExt(uint64_t uid, uint64_t masterUID, ProcessRun *proc, const ActionNode &action)
            : ClientMonster(uid, masterUID, proc)
        {
            fflassert(isMonster(u8"超强骷髅"));
            m_currMotion.reset(new MotionNode
            {
                .type = MOTION_MON_STAND,
                .direction = [&action]() -> int
                {
                    if(action.type == ACTION_SPAWN){
                        return DIR_DOWNLEFT;
                    }
                    else if(pathf::dirValid(action.direction)){
                        return action.direction;
                    }
                    else{
                        return DIR_UP;
                    }
                }(),

                .x = action.x,
                .y = action.y,
            });
        }
};
