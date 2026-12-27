#include <cstdlib>
#include <algorithm>
#include "log.hpp"
#include "pathf.hpp"
#include "client.hpp"
#include "myhero.hpp"
#include "message.hpp"
#include "fflerror.hpp"
#include "mathf.hpp"
#include "pathf.hpp"
#include "clientargparser.hpp"
#include "processrun.hpp"
#include "clientpathfinder.hpp"

extern Log *g_mir2xLog;
extern Client *g_client;
extern ClientArgParser *g_clientArgParser;

MyHero::MyHero(uint64_t nUID, bool argGender, int argJob, ProcessRun *pRun, const ActionNode &action)
    : Hero(nUID, argGender, argJob, pRun, action)
{}

bool MyHero::queueActionOnIdle()
{
    // standing with the joystick or the left button held: blocked, or no direction yet
    // a blocking creature can move away any time, check on every stand frame

    if(const auto action = m_processRun->getHoldMoveAction()){
        return emplaceAction(action.value());
    }

    if(m_processRun->repeatMagic()){
        return true;
    }

    return m_processRun->repeatAttack();
}

bool MyHero::moveNextMotion()
{
    // a pending interrupt stops the current motion first and queues its action
    const auto interrupt = m_interruptReq ? applyInterrupt() : false;

    if(hopMotion(m_currMotion->type)){
        m_startShiftX = 0;
        m_startShiftY = 0;
    }

    if(!m_forcedMotionQueue.empty()){
        m_currMotion = std::move(m_forcedMotionQueue.front());
        m_forcedMotionQueue.pop_front();
        return true;
    }

    if(m_motionQueue.empty()){
        if(m_actionQueue.empty()){
            if(const auto action = m_processRun->getHoldMoveAction(); action.has_value()){
                emplaceAction(action.value());
            }
        }

        if(m_actionQueue.empty()){
            m_currMotion = makeIdleMotion();
            return true;
        }
        else{
            // there is pending action in the queue
            // try to present it and return false if failed
            return parseActionQueue(interrupt);
        }
    }

    if(motionQueueValid()){
        m_currMotion = std::move(m_motionQueue.front());
        m_motionQueue.pop_front();
        return true;
    }

    // oops we get invalid motion queue
    g_mir2xLog->addLog(LOGTYPE_INFO, "Invalid motion queue:");

    m_currMotion->print([](const std::string &s)
    {
        g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", s.c_str());
    });

    for(auto &m: m_motionQueue){
        m->print([](const std::string &s)
        {
            g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", s.c_str());
        });
    }
    throw fflpanic("Current motion is not valid");
}

bool MyHero::decompMove(bool bCheckGround, int nCheckCreature, bool bCheckMove, int nX0, int nY0, int nX1, int nY1, int *pXm, int *pYm)
{
    const auto stvPathNode = parseMovePath(nX0, nY0, nX1, nY1, bCheckGround, nCheckCreature);
    switch(stvPathNode.size()){
        case 0:
        case 1:
            {
                return false;
            }
        default:
            {
                if(bCheckMove){

                    // request to check if the first step is possible
                    // to avoid creature to move into invalid or occupied grids

                    auto nXt = stvPathNode[1].X;
                    auto nYt = stvPathNode[1].Y;

                    int nDX = (nXt > nX0) - (nXt < nX0);
                    int nDY = (nYt > nY0) - (nYt < nY0);

                    int nIndexMax = 0;
                    switch(mathf::LDistance2(nX0, nY0, nXt, nYt)){
                        case 1:
                        case 2:
                            {
                                nIndexMax = 1;
                                break;
                            }
                        case 4:
                        case 8:
                            {
                                nIndexMax = 2;
                                break;
                            }
                        case  9:
                        case 18:
                            {
                                nIndexMax = 3;
                                break;
                            }
                        default:
                            {
                                return false;
                            }
                    }

                    int nReachIndexMax = 0;
                    for(int nIndex = 1; nIndex <= nIndexMax; ++nIndex){
                        if(m_processRun->canMove(true, 2, nX0 + nDX * nIndex, nY0 + nDY * nIndex)){
                            nReachIndexMax = nIndex;
                        }else{ break; }
                    }

                    switch(nReachIndexMax){
                        case 0:
                            {
                                // we find an impossible step
                                // need to reject and report failure
                                return false;
                            }
                        default:
                            {
                                // we allow step size as 1, 2, 3
                                // every creature has two possible step size 1, MaxStep

                                // so if it failed to reach grid with MaxStep size
                                // it should use sizeStep as 1 only

                                // like if human on horse failed for a MOTION_HORSERUN
                                // then it should only use MOTION_HORSEWALK, rather than MOTION_RUN

                                if(pXm){
                                    *pXm = (nReachIndexMax == nIndexMax) ? nXt : (nX0 + nDX);
                                }

                                if(pYm){
                                    *pYm = (nReachIndexMax == nIndexMax) ? nYt : (nY0 + nDY);
                                }

                                return true;
                            }
                    }

                }else{

                    // won't check if srcLoc -> midLoc is possible
                    // 1. could contain invalid grids if not set bCheckGround
                    // 2. could contain occuped grids if not set nCheckCreature

                    if(pXm){
                        *pXm = stvPathNode[1].X;
                    }

                    if(pYm){
                        *pYm = stvPathNode[1].Y;
                    }

                    return true;
                }
            }
    }
}

bool MyHero::decompActionMove(bool interrupt)
{
    fflassert(!m_actionQueue.empty());
    fflassert(m_actionQueue.front().type == ACTION_MOVE);

    const ActionMove move = m_actionQueue.front();
    m_actionQueue.pop_front();

    int nX0 = move.x;
    int nY0 = move.y;
    int nX1 = move.aimX;
    int nY1 = move.aimY;

    if(!m_processRun->canMove(true, 0, nX0, nY0)){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Motion start from invalid grid (%d, %d)", nX0, nY0);
        m_actionQueue.clear();
        return false;
    }

    // an interrupting move walks one grid first, the turn costs a walk, the server refuses a longer one
    // the rest follows as a plain move

    if(interrupt && mathf::CDistance<int>(nX0, nY0, nX1, nY1) > 1){
        if(int nXm = -1, nYm = -1; decompMove(m_processRun->canMove(true, 0, nX1, nY1), 1, true, nX0, nY0, nX1, nY1, &nXm, &nYm)){
            const auto [walkX, walkY] = pathf::getFrontGLoc(nX0, nY0, pathf::getOffDir(nX0, nY0, nXm, nYm), 1);
            m_actionQueue.emplace_front(ActionMove
            {
                .speed = move.speed,
                .x = walkX,
                .y = walkY,
                .aimX = nX1,
                .aimY = nY1,
                .extParam = move.extParam,
            });

            m_actionQueue.emplace_front(ActionMove
            {
                .speed = move.speed,
                .x = nX0,
                .y = nY0,
                .aimX = walkX,
                .aimY = walkY,
                .extParam = move.extParam,
            });
            return true;
        }
    }

    const auto fnOneStep = [nX0, nY0, nX1, nY1, this]() -> bool
    {
        const auto dx = nX1 - nX0;
        const auto dy = nY1 - nY0;
        const auto length = std::max<int>(std::abs(dx), std::abs(dy));

        if(!(length == 1 || length == (onHorse() ? 3 : 2))){
            return false;
        }

        if((dx != 0 && std::abs(dx) != length) || (dy != 0 && std::abs(dy) != length)){
            return false;
        }

        const auto dir = pathf::getOffDir(nX0, nY0, nX1, nY1);
        for(int i = 1; i <= length; ++i){
            if(const auto [stepX, stepY] = pathf::getFrontGLoc(nX0, nY0, dir, i); !m_processRun->canMove(true, 2, stepX, stepY)){
                return false;
            }
        }
        return true;
    };

    if(fnOneStep()){
        m_actionQueue.emplace_front(move);
        return true;
    }

    switch(mathf::LDistance2(nX0, nY0, nX1, nY1)){
        case 0:
            {
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Motion invalid (%d, %d) -> (%d, %d)", nX0, nY0, nX1, nY1);

                // I have to clear all pending actions
                // because if I return true the next step treats the front action as basic one

                m_actionQueue.clear();
                return false;
            }
        default:
            {
                const auto fnaddHop = [move, this](int nXm, int nYm) -> bool
                {
                    switch(mathf::LDistance2<int>(nXm, nYm, move.aimX, move.aimY)){
                        case 0:
                            {
                                m_actionQueue.emplace_front(move);
                                return true;
                            }
                        default:
                            {
                                m_actionQueue.emplace_front(ActionMove
                                {
                                    .speed = move.speed,
                                    .x = nXm,
                                    .y = nYm,
                                    .aimX = move.aimX,
                                    .aimY = move.aimY,
                                    .extParam = move.extParam,
                                });

                                m_actionQueue.emplace_front(ActionMove
                                {
                                    .speed = move.speed,
                                    .x = move.x,
                                    .y = move.y,
                                    .aimX = nXm,
                                    .aimY = nYm,
                                    .extParam = move.extParam,
                                });
                                return true;
                            }
                    }
                };

                int nXm = -1;
                int nYm = -1;

                bool bCheckGround = m_processRun->canMove(true, 0, nX1, nY1);
                if(decompMove(bCheckGround, 1, true, nX0, nY0, nX1, nY1, &nXm, &nYm)){
                    return fnaddHop(nXm, nYm);
                }
                else{
                    if(bCheckGround){
                        // means there is no such way to there
                        // move as much as possible
                        if(decompMove(false, 1, true, nX0, nY0, nX1, nY1, &nXm, &nYm)){
                            return fnaddHop(nXm, nYm);
                        }
                        else{
                            // won't check the ground but failed
                            // only one possibility: the first step is not legal
                            return false;
                        }
                    }
                    else{
                        return false;
                    }
                }
            }
            break;
    }
}

bool MyHero::decompActionMine()
{
    fflassert(!m_actionQueue.empty());
    fflassert(m_actionQueue.front().type == ACTION_MINE);

    const ActionMine mine = m_actionQueue.front();
    m_actionQueue.pop_front();

    const auto nX0 = m_currMotion->endX;
    const auto nY0 = m_currMotion->endY;
    const auto nX1 = mine.x;
    const auto nY1 = mine.y;

    switch(mathf::LDistance2<int>(nX0, nY0, nX1, nY1)){
        case 0:
            {
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Invalid mine location (%d, %d) -> (%d, %d)", nX0, nY0, nX1, nY1);
                m_actionQueue.clear();
                return false;
            }
        case 1:
        case 2:
            {
                m_actionQueue.emplace_front(mine);
                return true;
            }
        default:
            {
                int nXt = -1;
                int nYt = -1;

                if(decompMove(true, 1, true, nX0, nY0, nX1, nY1, &nXt, &nYt)){

                    // decompse the move
                    // but need to check if it's one step distance

                    switch(mathf::LDistance2<int>(nXt, nYt, nX1, nY1)){
                        case 0:
                            {
                                // one hop we can reach the mine location
                                // but we know step size between (nX0, nY0) and (nX1, nY1) > 1

                                std::tie(nXt, nYt) = pathf::getFrontGLoc(nX0, nY0, pathf::getOffDir(nX0, nY0, nX1, nY1), 1);
                                break;
                            }
                        default:
                            {
                                break;
                            }
                    }

                    m_actionQueue.emplace_front(mine);
                    m_actionQueue.emplace_front(ActionMove
                    {
                        .speed = SYS_DEFSPEED,
                        .x = nX0,
                        .y = nY0,
                        .aimX = nXt,
                        .aimY = nYt,
                        .extParam
                        {
                            .onHorse = onHorse(),
                        },
                    });
                    return true;
                }
                else{

                    // decompse failed, why it failed?
                    // if can't reach we need to reject current action
                    // if caused by occupied grids of creatures, we need to keep it

                    if(decompMove(true, 0, false, nX0, nY0, nX1, nY1, nullptr, nullptr)){
                        // keep it
                        // can reach but not now
                        m_actionQueue.emplace_front(mine);
                    }
                    else{
                        m_actionQueue.clear();
                    }

                    // decompse failed
                    // the head of the action queue is not simple
                    return false;
                }
            }
    }

    // we can't get the UID
    // remove the mine node and return false
    return false;
}

bool MyHero::decompActionAttack()
{
    fflassert(!m_actionQueue.empty());
    fflassert(m_actionQueue.front().type == ACTION_ATTACK);

    const ActionAttack attack = m_actionQueue.front();
    m_actionQueue.pop_front();

    auto nX0 = m_currMotion->endX;
    auto nY0 = m_currMotion->endY;

    if(auto coPtr = m_processRun->findUID(attack.aimUID)){
        const auto nX1 = coPtr->x();
        const auto nY1 = coPtr->y();

        switch(mathf::LDistance2(nX0, nY0, nX1, nY1)){
            case 0:
                {
                    g_mir2xLog->addLog(LOGTYPE_WARNING, "Invalid attack location (%d, %d) -> (%d, %d)", nX0, nY0, nX1, nY1);
                    m_actionQueue.clear();
                    return false;
                }
            case 1:
            case 2:
                {
                    m_actionQueue.emplace_front(attack);
                    return true;
                }
            default:
                {
                    // not close enough for the PLAIN_PHY_ATTACK
                    // need to schedule a path to move closer and then attack

                    int nXt = -1;
                    int nYt = -1;

                    if(decompMove(true, 1, true, nX0, nY0, nX1, nY1, &nXt, &nYt)){

                        // decompse the move
                        // but need to check if it's one step distance

                        switch(mathf::LDistance2(nXt, nYt, nX1, nY1)){
                            case 0:
                                {
                                    // one hop we can reach the attack location
                                    // but we know step size between (nX0, nY0) and (nX1, nY1) > 1

                                    std::tie(nXt, nYt) = pathf::getFrontGLoc(nX0, nY0, pathf::getOffDir(nX0, nY0, nX1, nY1), 1);
                                    break;
                                }
                            default:
                                {
                                    break;
                                }
                        }

                        m_actionQueue.emplace_front(ActionAttack
                        {
                            .speed = attack.speed,
                            .x = nXt,
                            .y = nYt,
                            .aimUID = attack.aimUID,
                            .extParam = attack.extParam,
                        });

                        m_actionQueue.emplace_front(ActionMove
                        {
                            .speed = SYS_DEFSPEED,
                            .x = nX0,
                            .y = nY0,
                            .aimX = nXt,
                            .aimY = nYt,
                            .extParam
                            {
                                .onHorse = onHorse(),
                            },
                        });
                        return true;
                    }
                    else{

                        // decompse failed, why it failed?
                        // if can't reach we need to reject current action
                        // if caused by occupied grids of creatures, we need to keep it

                        if(decompMove(true, 0, false, nX0, nY0, nX1, nY1, nullptr, nullptr)){
                            // keep it
                            // can reach but not now
                            m_actionQueue.emplace_front(attack);
                        }
                        else{
                            m_actionQueue.clear();
                        }

                        // decompse failed
                        // the head of the action queue is not simple
                        return false;
                    }
                }
        }
    }

    // we can't get the UID
    // remove the attack node and return false
    return false;
}

bool MyHero::decompActionPickUp()
{
    fflassert(!m_actionQueue.empty());
    fflassert(m_actionQueue.front().type == ACTION_PICKUP);

    const ActionPickUp pickUp = m_actionQueue.front();
    m_actionQueue.pop_front();

    const auto nX0 = m_currMotion->endX;
    const auto nY0 = m_currMotion->endY;
    const auto nX1 = pickUp.x;
    const auto nY1 = pickUp.y;

    switch(mathf::LDistance2(nX0, nY0, nX1, nY1)){
        case 0:
            {
                m_actionQueue.emplace_front(pickUp);
                return true;
            }
        default:
            {
                int nXm = -1;
                int nYm = -1;

                bool bCheckGround = m_processRun->canMove(true, 0, nX1, nY1);
                if(decompMove(bCheckGround, 1, true, nX0, nY0, nX1, nY1, &nXm, &nYm)){
                    m_actionQueue.emplace_front(pickUp);
                    m_actionQueue.emplace_front(ActionMove
                    {
                        .speed = SYS_DEFSPEED,
                        .x = nX0,
                        .y = nY0,
                        .aimX = nXm,
                        .aimY = nYm,
                        .extParam
                        {
                            .onHorse = onHorse(),
                        },
                    });
                    return true;
                }
                else{
                    if(bCheckGround){
                        // means there is no such way to there
                        // move as much as possible
                        if(decompMove(false, 1, true, nX0, nY0, nX1, nY1, &nXm, &nYm)){
                            m_actionQueue.emplace_front(pickUp);
                            m_actionQueue.emplace_front(ActionMove
                            {
                                .speed = SYS_DEFSPEED,
                                .x = nX0,
                                .y = nY0,
                                .aimX = nXm,
                                .aimY = nYm,
                                .extParam
                                {
                                    .onHorse = onHorse(),
                                },
                            });
                            return true;
                        }
                        else{
                            // won't check the ground but failed
                            // only one possibility: the first step is not legal
                            return false;
                        }
                    }
                    else{
                        return false;
                    }
                }
            }
            break;
    }
}

bool MyHero::decompActionSpell()
{
    fflassert(!m_actionQueue.empty());
    fflassert(m_actionQueue.front().type == ACTION_SPELL);

    const ActionSpell spell = m_actionQueue.front();
    m_actionQueue.pop_front();

    const auto fnGetSpellDir = [this](int nX0, int nY0, int nX1, int nY1) -> int
    {
        switch(mathf::LDistance2<int>(nX0, nY0, nX1, nY1)){
            case 0:
                {
                    return m_currMotion->direction;
                }
            default:
                {
                    return pathf::getOffDir(nX0, nY0, nX1, nY1);
                }
        }
    };

    const auto standDir = [&fnGetSpellDir, &spell, this]() -> int
    {
        if(spell.aimUID){
            if(auto coPtr = m_processRun->findUID(spell.aimUID)){
                return fnGetSpellDir(spell.x, spell.y, coPtr->x(), coPtr->y());
            }
        }
        else if(m_processRun->canMove(true, 0, spell.aimX, spell.aimY)){
            return fnGetSpellDir(spell.x, spell.y, spell.aimX, spell.aimY);
        }
        return DIR_NONE;
    }();

    // the spell carries the turn, the server turns first then casts
    // otherwise the server doesn't know the client has turned, e.g. a summon appears at the wrong place, not in front
    // not a stand before it: the server answers a stand, and the answer drops the spell still queued

    // TODO like dual axe
    // some magic it has a attack distance

    m_actionQueue.emplace_front(ActionSpell
    {
        .speed = spell.speed,
        .direction = (pathf::dirValid(standDir) && m_currMotion->direction != standDir) ? standDir : DIR_NONE,
        .x = spell.x,
        .y = spell.y,
        .aimX = spell.aimX,
        .aimY = spell.aimY,
        .aimUID = spell.aimUID,
        .extParam = spell.extParam,
    });
    return true;
}

bool MyHero::parseActionQueue(bool interrupt)
{
    if(m_actionQueue.empty()){
        return true;
    }

    // trace message
    // trace move action before parsing
    if(g_clientArgParser->traceMove){
        if((!m_actionQueue.empty()) && (m_actionQueue.front().type == ACTION_MOVE)){
            const int motionX0 = m_currMotion->x;
            const int motionY0 = m_currMotion->y;
            const int motionX1 = m_currMotion->endX;
            const int motionY1 = m_currMotion->endY;

            const int actionX0 = m_actionQueue.front().x;
            const int actionY0 = m_actionQueue.front().y;
            const int actionX1 = m_actionQueue.front().aimX;
            const int actionY1 = m_actionQueue.front().aimY;

            g_mir2xLog->addLog(LOGTYPE_INFO, "BF: CurrMotion: (%d, %d) -> (%d, %d)", motionX0, motionY0, motionX1, motionY1);
            g_mir2xLog->addLog(LOGTYPE_INFO, "BF: CurrAction: (%d, %d) -> (%d, %d)", actionX0, actionY0, actionX1, actionY1);
        }
    }

    // parsing action
    // means pending motion queue must be empty
    fflassert(m_motionQueue.empty());

    // all actions in action queue is local and not verfified
    // present the action list immediately and sent it to server for verification
    // the server will keep silent if permitted, or send pull-back message if rejected

    // 1. decompose action into simple action if needed
    // 2. send the simple action to server for verification
    // 3. present the action simultaneously

    switch(m_actionQueue.front().type){
        case ACTION_MOVE:
            {
                if(!decompActionMove(interrupt)){
                    return false;
                }
                break;
            }
        case ACTION_ATTACK:
            {
                if(!decompActionAttack()){
                    return false;
                }
                break;
            }
        case ACTION_MINE:
            {
                if(!decompActionMine()){
                    return false;
                }
                break;
            }
        case ACTION_SPELL:
            {
                if(!decompActionSpell()){
                    return false;
                }
                break;
            }
        case ACTION_PICKUP:
            {
                if(!decompActionPickUp()){
                    return false;
                }
                break;
            }
        default:
            {
                break;
            }
    }

    const auto currAction = m_actionQueue.front();
    m_actionQueue.pop_front();

    // present current *local* action without verification
    // later if server refused current action we'll do correction by pullback

    reportAction(interrupt, currAction);
    if(parseAction(currAction)){
        // trace message
        // trace move action after parsing
        if(g_clientArgParser->traceMove){
            std::ranges::for_each(m_motionQueue, [](const auto &node)
            {
                const int motionX0 = node->x;
                const int motionY0 = node->y;
                const int motionX1 = node->endX;
                const int motionY1 = node->endY;
                g_mir2xLog->addLog(LOGTYPE_INFO, "AF: CurrMotion: (%d, %d) -> (%d, %d)", motionX0, motionY0, motionX1, motionY1);
            });

            if(m_actionQueue.empty()){
                g_mir2xLog->addLog(LOGTYPE_INFO, "AF: CurrAction: NONE");
            }
            else{
                std::ranges::for_each(m_actionQueue, [](const auto &node)
                {
                    const int actionX0 = node.x;
                    const int actionY0 = node.y;
                    const int actionX1 = node.aimX;
                    const int actionY1 = node.aimY;
                    g_mir2xLog->addLog(LOGTYPE_INFO, "AF: CurrAction: (%d, %d) -> (%d, %d)", actionX0, actionY0, actionX1, actionY1);
                });
            }
        }

        // ParseAction() can make m_motionQueue empty
        // Like for ACTION_PICKUP
        // a walk to the action's grid is forced and goes first, see Hero::parseAction()

        if(!m_forcedMotionQueue.empty()){
            m_currMotion = std::move(m_forcedMotionQueue.front());
            m_forcedMotionQueue.pop_front();
        }
        else if(!m_motionQueue.empty()){
            m_currMotion = std::move(m_motionQueue.front());
            m_motionQueue.pop_front();
        }
        return true;
    }
    return false;
}

void MyHero::clearActionQueue()
{
    m_actionQueue.clear();
    m_interruptReq = nullptr;
    m_reportedHop.reset();
}

bool MyHero::canInterruptHop() const
{
    return true
        && m_forcedMotionQueue.empty()
        && hopMotion(m_currMotion->type)
        && m_reportedHop == std::tuple_cat(m_currMotion->loc(), m_currMotion->endLoc());
}

bool MyHero::canStopAt(int x, int y) const
{
    // taken: another creature's move ends there, e.g. a pet following into the grid the hero just left
    // a creature only drawn there but moving away isn't in the way, like the hero itself
    // one stepped in just now and this client doesn't know yet doesn't refuse it on the server, see SYS_ENTERGRACETIME

    return m_currMotion->endLoc() == std::make_tuple(x, y) || m_processRun->checkPathGrid(x, y) != PF_OCCUPIED;
}

bool MyHero::applyInterrupt()
{
    // taken out first, flushForcedMotion() clears it
    // the server has the player at the hop end, it moves the player from there only if the hero stops short of it

    const auto interruptReq = std::move(m_interruptReq);
    m_interruptReq = nullptr;

    bool interrupt = false;
    if(canInterruptHop()){
        const auto hopEnd = m_currMotion->endLoc();
        interruptHop();
        interrupt = m_currMotion->loc() != hopEnd; // has switched to stand
    }
    else if(!m_forcedMotionQueue.empty() || (m_currMotion->type != MOTION_STAND && m_currMotion->type != MOTION_ONHORSESTAND)){
        // a stand has nothing to interrupt
        // anything else is flushed as before, e.g. an attack or a hop from the server
        flushForcedMotion();
    }

    // a pending interrupt dropped the queue
    // see emplaceInterrupt()

    fflassert(m_actionQueue.empty());
    m_actionQueue.push_back(interruptReq(m_currMotion->endX, m_currMotion->endY));
    return interrupt;
}

bool MyHero::queueInterrupt()
{
    if(canInterruptHop()){
        const auto [x, y] = location();

        // hold-move turned, on every frame but the last, the hop is done there and the next one starts from its end
        // a turn costs a walk of one grid from where the hero is drawn, or a stand facing the new direction if the grid is taken
        // the stand stays at (x, y), if another creature's move ends there too the hop goes on and the turn is decided again at the next tick
        // releasing it finishes the hop, an interrupt already pending, e.g. a spell, goes first

        if((m_currMotion->frame + 1 < getFrameCountEx(m_currMotion.get())) && !m_interruptReq){
            if(const auto moveDir = m_processRun->getHoldMoveDir(x, y); moveDir.has_value() && std::get<0>(moveDir.value()) != m_currMotion->direction){
                const auto dir = std::get<0>(moveDir.value());

                // the hero stops at (x, y) in this tick, the walk is aimed from there
                if(const auto [walkX, walkY] = pathf::getFrontGLoc(x, y, dir); m_processRun->canMove(true, 2, walkX, walkY)){
                    emplaceInterrupt([walkX, walkY, horse = onHorse()](int stopX, int stopY) -> ActionNode
                    {
                        return ActionMove
                        {
                            .speed = SYS_DEFSPEED,
                            .x = stopX,
                            .y = stopY,
                            .aimX = walkX,
                            .aimY = walkY,
                            .extParam
                            {
                                .onHorse = horse,
                            },
                        };
                    });
                }
                else if(canStopAt(x, y)){
                    emplaceInterrupt([dir](int stopX, int stopY) -> ActionNode
                    {
                        return ActionStand
                        {
                            .direction = dir,
                            .x = stopX,
                            .y = stopY,
                        };
                    });
                }
            }
        }

        // a pending move is decided again from where the hero is now, it moved on since the input
        // no turn if the way now goes the hop's own direction, or there is no way, then it follows the hop from its end

        if(m_interruptReq){
            if(const auto action = m_interruptReq(x, y); action.type == ACTION_MOVE){
                if(int nextX = -1, nextY = -1; !decompMove(true, 1, true, x, y, action.aimX, action.aimY, &nextX, &nextY) || pathf::getOffDir(x, y, nextX, nextY) == m_currMotion->direction){
                    emplaceAction(ActionMove
                    {
                        .speed = action.speed,
                        .x = m_currMotion->endX,
                        .y = m_currMotion->endY,
                        .aimX = action.aimX,
                        .aimY = action.aimY,
                        .extParam = action.extParam.move,
                    });
                }
            }
        }

        // a stand or spell stays where the hero stops, it waits while another creature's move ends there
        // the hop goes on meanwhile, it's decided again at the next tick, at the hop end at the latest
        // a walk doesn't wait, it only needs its end free

        if(m_interruptReq && m_interruptReq(x, y).type != ACTION_MOVE && !canStopAt(x, y)){
            return false;
        }
    }

    // a stand moves on to the action by itself
    return true
        && m_interruptReq
        && m_currMotion->type != MOTION_STAND
        && m_currMotion->type != MOTION_ONHORSESTAND;
}

void MyHero::moveTo(int aimX, int aimY)
{
    // the interrupt happens at the next frame tick
    // queueInterrupt() decides the turn again from where it is then

    if(canInterruptHop()){
        const auto [x, y] = location();
        if(std::make_tuple(x, y) == std::make_tuple(aimX, aimY)){
            emplaceInterrupt([dir = m_currMotion->direction](int stopX, int stopY) -> ActionNode
            {
                return ActionStand
                {
                    .direction = dir,
                    .x = stopX,
                    .y = stopY,
                };
            });
            return;
        }

        if(int nextX = -1, nextY = -1; decompMove(true, 1, true, x, y, aimX, aimY, &nextX, &nextY) && pathf::getOffDir(x, y, nextX, nextY) != m_currMotion->direction){
            emplaceInterrupt([aimX, aimY, horse = onHorse()](int stopX, int stopY) -> ActionNode
            {
                return ActionMove
                {
                    .speed = SYS_DEFSPEED,
                    .x = stopX,
                    .y = stopY,
                    .aimX = aimX,
                    .aimY = aimY,
                    .extParam
                    {
                        .onHorse = horse,
                    },
                };
            });
            return;
        }
    }

    // when post move action don't use X() and Y()
    // since if clicks during hero moving then X() may not equal to EndX

    const auto [x, y, direction] = actionStartGLoc();
    emplaceAction(ActionMove
    {
        .speed = SYS_DEFSPEED,
        .x = x,
        .y = y,
        .aimX = aimX,
        .aimY = aimY,
        .extParam
        {
            .onHorse = onHorse(),
        },
    });
}

bool MyHero::emplaceAction(const ActionNode &action)
{
    // always clear motionQueue if new action provided
    // for urgent motion must play, push them into forcedMotionQueue

    if(stallSelling()){
        return false;
    }

    if(onHorse()){
        switch(action.type){
            case ACTION_MOVE:
            case ACTION_STAND:
                {
                    break;
                }
            default:
                {
                    return false;
                }
        }
    }

    if(action.type != ACTION_ATTACK){
        m_processRun->setFocusUID(FOCUS_ATTACK, 0);
    }

    m_motionQueue.clear();
    m_actionQueue.clear();
    m_actionQueue.push_back(action);
    m_interruptReq = nullptr;
    return true;
}

bool MyHero::emplaceInterrupt(std::function<ActionNode(int, int)> interruptReq)
{
    if(stallSelling()){
        return false;
    }

    m_processRun->setFocusUID(FOCUS_ATTACK, 0);
    m_motionQueue.clear();
    m_actionQueue.clear();
    m_interruptReq = std::move(interruptReq);
    return true;
}

void MyHero::reportAction(bool interrupt, const ActionNode &action)
{
    fflassert(action.x >= 0 && action.y >= 0, to_d(action.x), to_d(action.y));

    CMAction cmA;
    std::memset(&cmA, 0, sizeof(cmA));

    cmA.flags = interrupt ? ACTF_INTERRUPT : 0;
    cmA.pbc = m_pullbackCount;
    cmA.UID = UID();
    cmA.mapUID = m_processRun->mapUID();
    cmA.action = action;

    if(action.type == ACTION_MOVE){
        m_reportedHop = std::tuple_cat(action.loc(), action.aimLoc());
    }

    g_client->send({CM_ACTION, cmA});
}

void MyHero::pullGold()
{
    g_client->send(CM_QUERYGOLD);
}

void MyHero::flushForcedMotion()
{
    Hero::flushForcedMotion();
    m_actionQueue.clear();
    m_interruptReq = nullptr;
}

void MyHero::setBelt(SDBelt belt)
{
    m_sdBelt = std::move(belt);
}

void MyHero::setBelt(int slot, SDItem item, bool playSound)
{
    if(item && playSound){
        InvPack::playItemSoundEffect(item.itemID);
    }
    m_sdBelt.list.at(slot) = std::move(item);
}

bool MyHero::checkEquip(const SDItem &item, int wltype, bool verbose) const
{
    fflassert(wltype >= WLG_BEGIN, wltype);
    fflassert(wltype <  WLG_END  , wltype);

    const auto &ir = DBCOM_ITEMRECORD(item.itemID);
    fflassert(ir);

    if(!ir.canWear(wltype)){
        if(verbose){
            m_processRun->addCBLog(CBLOG_ERR, u8"无法放置：%s", to_cstr(ir.name));
        }
        return false;
    }

    if(wltype == WLG_DRESS){
        if(!ir.clothGender().has_value()){
            if(verbose){
                m_processRun->addCBLog(CBLOG_ERR, u8"不是服装");
            }
            return false;
        }

        if(ir.clothGender().value() != gender()){
            if(verbose){
                m_processRun->addCBLog(CBLOG_ERR, u8"性别不符");
            }
            return false;
        }
    }

    switch(getCombatNode().checkEquip(item, job(), to_d(getLevel()))){
        case EQWERR_NONE:
            {
                return true;
            }
        case EQWERR_JOB:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"职业不符");
                }
                return false;
            }
        case EQWERR_LEVEL:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"等级不足");
                }
                return false;
            }
        case EQWERR_DC:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"攻击力不足");
                }
                return false;
            }
        case EQWERR_MC:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"魔法力不足");
                }
                return false;
            }
        case EQWERR_SC:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"精神力不足");
                }
                return false;
            }
        default:
            {
                if(verbose){
                    m_processRun->addCBLog(CBLOG_ERR, u8"未知错误");
                }
                return false;
            }
    }
}

void MyHero::setMagicCastTime(uint32_t magicID)
{
    fflassert(DBCOM_MAGICRECORD(magicID));
    m_lastCastTime[magicID] = hres_tstamp().to_msec();
}

int MyHero::getMagicCoolDownAngle(uint32_t magicID) const
{
    const auto coolDown = DBCOM_MAGICRECORD(magicID).coolDown;
    if(coolDown <= 0){
        return 360;
    }

    auto p = m_lastCastTime.find(magicID);
    if(p == m_lastCastTime.end()){
        return 360;
    }

    const auto castTimeDiff = hres_tstamp().to_msec() - p->second;
    if(castTimeDiff >= to_u64(coolDown)){
        return 360;
    }
    return mathf::bound<int>(std::lround(360.0 * to_df(castTimeDiff) / coolDown), 0, 360);
}

bool MyHero::hasTeam() const
{
    const auto &memberList = dynamic_cast<TeamStateBoard *>(m_processRun->getWidget("TeamStateBoard"))->getTeamMemberList().memberList;
    return std::find_if(memberList.begin(), memberList.end(), [this](const auto &member) -> bool
    {
        return member.uid == UID();
    }) != memberList.end();
}

