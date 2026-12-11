#include <vector>
#include <cstdlib>
#include <algorithm>
#include "log.hpp"
#include "pathf.hpp"
#include "mathf.hpp"
#include "totype.hpp"
#include "processrun.hpp"
#include "creaturemovable.hpp"

extern Log *g_mir2xLog;
std::vector<pathf::PathNode> CreatureMovable::parseMovePath(int x0, int y0, int x1, int y1, bool checkGround, int checkCreature)
{
    if(!m_processRun->canMove(true, 0, x0, y0)){
        return {};
    }

    auto nMaxStep = maxStep();
    switch(auto nLDistance2 = mathf::LDistance2(x0, y0, x1, y1)){
        case 0:
            {
                return {{x0, y0}};
            }
        case 1:
        case 2:
            {
                // dst is at one-hop distance
                // so there couldn't be any middle grids blocking

                if(checkGround){
                    if(m_processRun->canMove(true, 0, x1, y1)){
                        // we ignore checkCreature
                        // because this always gives the best path
                        return {{x0, y0}, {x1, y1}};
                    }else{
                        // can't find a path to dst
                        // return the starting node, return empty means errors
                        return {{x0, y0}};
                    }
                }else{
                    // won't check ground
                    // then directly return the unique path
                    return {{x0, y0}, {x1, y1}};
                }
            }
        default:
            {
                // 1. one hop distance
                // 2. more complex distance

                if(false
                        || nLDistance2 == nMaxStep * nMaxStep
                        || nLDistance2 == nMaxStep * nMaxStep * 2){

                    // one hop distance
                    // but not with distance = 1 or 2
                    // there could be middle grid blocking this hop

                    if(m_processRun->canMove(true, 0, x0, y0, x1, y1)){
                        switch(checkCreature){
                            case 0:
                            case 1:
                                {
                                    // not check creatures
                                    // and we can reach dst in one-hop
                                    return {{x0, y0}, {x1, y1}};
                                }
                            case 2:
                                {
                                    int nDX = (x1 > x0) - (x1 < x0);
                                    int nDY = (y1 > y0) - (y1 < y0);

                                    // we need to avoid check the first node
                                    // since it will fail by occupation of itself

                                    if(m_processRun->canMove(true, 2, x0 + nDX, y0 + nDY, x1, y1)){
                                        // we are checking the creatures
                                        // and no creaturs standing on the one-hop path
                                        return {{x0, y0}, {x1, y1}};
                                    }

                                    // can reach in one hop but there is creatures on the path
                                    // and we can't ignore the creatures
                                    // leave it to the complex path solver
                                    break;
                                }
                            default:
                                {
                                    throw fflpanic("invalid CheckCreature provided: {}, should be (0, 1, 2)", checkCreature);
                                }
                        }

                    }else{
                        // can't reach in one hop
                        // means there is middle grids blocking this path
                        // leave it to the complex path solver
                    }

                }else{

                    // not one-hop distance
                    // leave it to the complex path solver
                }

                // the complex path solver
                // we can always use this solver only

                ClientPathFinder stPathFinder(m_processRun, checkGround, checkCreature, nMaxStep);
                if(stPathFinder.search(x0, y0, currMotion()->direction, x1, y1).hasPath()){
                    return stPathFinder.getPathNode();
                }
                else{
                    // we can't find a path
                    // return the starting point only
                    return {{x0, y0}};
                }
            }
    }
}

std::deque<std::unique_ptr<MotionNode>> CreatureMovable::makeWalkMotionQueue(int startX, int startY, int endX, int endY, int speed)
{
    if(mathf::LDistance2(startX, startY, endX, endY) == 0){
        return {};
    }

    const auto pathNodes = parseMovePath(startX, startY, endX, endY, true, 1);
    switch(pathNodes.size()){
        case 0:
        case 1:
            {
                // 0 means error
                // 1 means can't find a path here since we know LDistance2 != 0
                throw fflpanic("Can't find a path: ({}, {}) -> ({}, {}): uid = {}", startX, startY, endX, endY, to_cstr(uidf::getUIDString(UID())));
            }
        default:
            {
                // we get a path
                // make a motion list for the path

                std::deque<std::unique_ptr<MotionNode>> motionQueue;
                for(size_t nIndex = 1; nIndex < pathNodes.size(); ++nIndex){
                    const auto x0 = pathNodes[nIndex - 1].X;
                    const auto y0 = pathNodes[nIndex - 1].Y;
                    const auto x1 = pathNodes[nIndex    ].X;
                    const auto y1 = pathNodes[nIndex    ].Y;

                    if(auto motionNode = makeWalkMotion(x0, y0, x1, y1, speed)){
                        motionQueue.push_back(std::move(motionNode));
                    }
                    else{
                        throw fflpanic("Can't make a motioni node: ({}, {}) -> ({}, {})", x0, y0, x1, y1);
                    }
                }
                return motionQueue;
            }
    }
}

bool CreatureMovable::motionQueueValid() const
{
    if(m_motionQueue.empty()){
        return true;
    }

    const MotionNode *lastMotionPtr = m_currMotion.get();
    for(const auto &motion: m_motionQueue){
        if(motionValid(motion)
                && (lastMotionPtr->endX == motion->x)
                && (lastMotionPtr->endY == motion->y)){
            lastMotionPtr = motion.get();
        }
        else{
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Invalid motion queue:");
            m_currMotion->print([](const std::string &s)
            {
                g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", s.c_str());
            });

            for(auto &node: m_motionQueue){
                node->print([](const std::string &s)
                {
                    g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", s.c_str());
                });
            }
            return false;
        }
    }
    return true;
}

bool CreatureMovable::moveNextMotion()
{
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
        m_currMotion = makeIdleMotion();
        return true;
    }

    if(motionQueueValid()){
        m_currMotion = std::move(m_motionQueue.front());
        m_motionQueue.pop_front();
        return true;
    }

    g_mir2xLog->addLog(LOGTYPE_WARNING, "Motion queue invalid, reset idle state");
    m_motionQueue.clear();
    m_currMotion = makeIdleMotion();
    return false;
}

std::tuple<int, int> CreatureMovable::getShift(int frame) const
{
    if(!hopMotion(m_currMotion->type)){
        return {m_startShiftX, m_startShiftY};
    }

    const auto currStepCount = currStep();
    switch(currStepCount){
        case 1:
        case 2:
        case 3:
            {
                break;
            }
        default:
            {
                throw fflpanic("invalid step count: {}", currStepCount);
            }
    }

    const auto frameCount = getFrameCountEx(m_currMotion.get());

    // linearly from the start shift to the end grid center
    const float shiftDX = 1.0f * ((m_currMotion->endX - m_currMotion->x) * SYS_MAPGRIDXP - m_startShiftX) / to_f(frameCount);
    const float shiftDY = 1.0f * ((m_currMotion->endY - m_currMotion->y) * SYS_MAPGRIDYP - m_startShiftY) / to_f(frameCount);

    // stepped: frame k shows shift (k + 1), the first frame already has offset, the last frame is on target
    // glide  : shift by elapsed time of the whole motion, starts at start point when motion begins, reaches target when motion ends
    const double framePos = [frame, this]() -> double
    {
        if(frame == m_currMotion->frame && glideMove()){
            return frame + std::clamp<double>((m_processRun->getAccuUpdateTime() - m_lastUpdateTime) / m_currMotion->frameDelay(), 0.0, 1.0);
        }
        return frame + 1;
    }();

    return
    {
        m_startShiftX + to_d(std::lround(shiftDX * framePos)),
        m_startShiftY + to_d(std::lround(shiftDY * framePos)),
    };
}

bool CreatureMovable::glideMove() const
{
    return m_processRun->getRuntimeConfig<RTCFG_平滑移动>();
}

std::array<std::tuple<int, int, int>, 3> CreatureMovable::motionEndGLoc() const
{
    std::array<std::tuple<int, int, int>, 3> endGLocList;
    endGLocList[0] = std::make_tuple(m_currMotion->endX, m_currMotion->endY, m_currMotion->direction);

    if(m_forcedMotionQueue.empty()){
        endGLocList[1] = endGLocList[0];
    }
    else{
        endGLocList[1] = std::make_tuple(m_forcedMotionQueue.back()->endX, m_forcedMotionQueue.back()->endY, m_forcedMotionQueue.back()->direction);
    }

    if(m_motionQueue.empty()){
        endGLocList[2] = endGLocList[1];
    }
    else{
        endGLocList[2] = std::make_tuple(m_motionQueue.back()->endX, m_motionQueue.back()->endY, m_motionQueue.back()->direction);
    }
    return endGLocList;
}

void CreatureMovable::flushForcedMotion()
{
    // TODO
    // helper function to handle space move, I don't have a good idea to handle it for now
    // current solution is just flush (but not clean) all forced motions including currMotion, then it's ready to do space move

    const auto fnFlushMotion = [this](std::unique_ptr<MotionNode> &motionPtr)
    {
        switch(motionPtr->type){
            case MOTION_DIE:
            case MOTION_MON_DIE:
                {
                    throw fflpanic("can't flush dying CO: {}", UID());
                }
            default:
                {
                    break;
                }
        }

        while(motionPtr->frame < getFrameCount(motionPtr.get())){
            motionPtr->runTrigger();
            motionPtr->frame++;
        }

        // a move ends at its end grid center, anything else stays where it was, e.g. off its grid center after a hop is interrupted
        if(hopMotion(motionPtr->type)){
            m_startShiftX = 0;
            m_startShiftY = 0;
        }
    };

    fnFlushMotion(m_currMotion);
    std::ranges::for_each(m_forcedMotionQueue, fnFlushMotion);

    // setup the final motion
    // makeIdleMotion needs it for final location

    if(!m_forcedMotionQueue.empty()){
        m_currMotion = std::move(m_forcedMotionQueue.back());
        m_forcedMotionQueue.clear();
    }

    m_motionQueue.clear();
    m_currMotion = makeIdleMotion();
}

std::tuple<int, int> CreatureMovable::location() const
{
    // nearest grid to where it's drawn
    // a creature crossing grids, or standing off its grid center, belongs to the grid it's closer to
    // round the shift, not the absolute location, a move half way switches to the next grid whichever direction it goes

    const auto [shiftX, shiftY] = getShift(currMotion()->frame);
    return
    {
        currMotion()->x + to_d(std::lround(to_df(shiftX) / SYS_MAPGRIDXP)),
        currMotion()->y + to_d(std::lround(to_df(shiftY) / SYS_MAPGRIDYP)),
    };
}

std::tuple<int, int> CreatureMovable::locationHop() const
{
    // a hop: the grid of its path nearest to where it's drawn, on a tie the one nearer the end
    // location() rounds x and y one by one, a hop starting off its grid center reaches half a grid on x and y on different frames
    // it gives a grid beside a diagonal path there, an interrupt must stop on the path, the server moves the player back along it
    // anything else: its grid

    const auto motion = currMotion();
    if(!hopMotion(motion->type)){
        return {motion->x, motion->y};
    }

    const auto dx = (motion->endX > motion->x) - (motion->endX < motion->x);
    const auto dy = (motion->endY > motion->y) - (motion->endY < motion->y);
    const auto hopSize = std::max<int>(std::abs(motion->endX - motion->x), std::abs(motion->endY - motion->y));

    const auto [shiftX, shiftY] = getShift(motion->frame);
    const auto fnDistance2 = [shiftX, shiftY, dx, dy](int step)
    {
        const auto offX = shiftX - step * dx * SYS_MAPGRIDXP;
        const auto offY = shiftY - step * dy * SYS_MAPGRIDYP;
        return offX * offX + offY * offY;
    };

    int nearest = 0;
    for(int step = 1; step <= hopSize; ++step){
        if(fnDistance2(step) <= fnDistance2(nearest)){
            nearest = step;
        }
    }
    return {motion->x + nearest * dx, motion->y + nearest * dy};
}
