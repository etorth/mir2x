#include <cinttypes>
#include <vector>
#include "uidf.hpp"
#include "inplacevector.hpp"
#include "totype.hpp"
#include "mathf.hpp"
#include "vrf.hpp"
#include "uidsf.hpp"
#include "mapbindb.hpp"
#include "fflerror.hpp"
#include "raiitimer.hpp"
#include "servermap.hpp"
#include "server.hpp"
#include "charobject.hpp"
#include "battleobject.hpp"
#include "actormsgpack.hpp"
#include "protocoldef.hpp"

extern MapBinDB *g_mapBinDB;
extern Server *g_server;

CharObject::LuaThreadRunner::LuaThreadRunner(CharObject *charObjectPtr)
    : ServerObject::LuaThreadRunner(charObjectPtr)
{
    auto classTable = createClassTable("charobject", "serverobject");

    bindFunction(classTable, "getMap", [this]()
    {
        return getCO()->mapID();
    });

    // the map actor this object stands on, which getMap can not give: a map id names the base
    // copy, so an NPC inside an instance map needs the uid to reach the map it is actually on
    bindFunction(classTable, "getMapUID", [this]() -> uint64_t
    {
        return getCO()->mapUID();
    });

    bindFunction(classTable, "getMapLoc", [this]()
    {
        return std::make_tuple(getCO()->X(), getCO()->Y());
    });

    constexpr static unsigned char luaScript []
    {
        #embed "charobject.lua" suffix(,)
        '\0'
    };
    pfrCheck(execRawString(to_rawcstr(luaScript)));
}

CharObject::CharObject(
        uint64_t uid,
        uint64_t argMapUID,
        int      mapX,
        int      mapY,
        int      direction)
    : ServerObject(uid)
    , m_mapUID(argMapUID)
    , m_mapBinPtr(g_mapBinDB->retrieve(mapID()))
    , m_X(mapX)
    , m_Y(mapY)
    , m_direction(direction)
{
    fflassert(mapBin()->validC(X(), Y()), X(), Y());
    fflassert(pathf::dirValid(Direction()), Direction()); // for NPC direction is gfxDir + DIR_BEGIN
}

corof::awaitable<std::optional<COLocation>> CharObject::getCOLocation(uint64_t uid)
{
    fflassert(uid);
    fflassert(uid != UID());

    // CO dispatches location changes automatically
    // always trust the InViewCOList, can even skip the expiration now

    if(auto p = getInViewCOPtr(uid)){
        co_return *p;
    }

    // can't find uid or expired
    // query the location and put to InViewCOList if applicable

    AMQueryLocation amQL;
    std::memset(&amQL, 0, sizeof(amQL));

    amQL.UID = UID();
    amQL.mapUID = mapUID();

    switch(const auto rmpk = co_await m_actorPod->send(uid, {AM_QUERYLOCATION, amQL}); rmpk.type()){
        case AM_LOCATION:
            {
                // TODO when we get this response
                // it's possible that the co has switched map or dead

                const auto amL = rmpk.conv<AMLocation>();
                const COLocation coLoc
                {
                    .uid       = amL.UID,
                    .mapUID    = amL.mapUID,
                    .x         = amL.X,
                    .y         = amL.Y,
                    .direction = amL.Direction
                };

                if(updateInViewCO(coLoc) > 0){
                    dispatchAction(coLoc.uid, makeActionStand());
                }

                co_return coLoc;
            }
        default:
            {
                m_inViewCOList.erase(uid);
                co_return std::nullopt;
            }
    }
}

int CharObject::viewRange() const
{
    switch(uidf::getUIDType(UID())){
        case UID_MON:
            {
                if(const auto r = DBCOM_MONSTERRECORD(uidf::getMonsterID(UID()))){
                    return r.view;
                }
                return SYS_MON_VIEWR;
            }
        case UID_NPC:
            {
                return SYS_NPC_VIEWR;
            }
        default:
            {
                throw fflvalue(uidf::getUIDString(UID()));
            }
    }
}

bool CharObject::inView(uint64_t argMapUID, int argX, int argY) const
{
    if(argMapUID != mapUID()){
        return false;
    }

    if(!mapBin()->validC(argX, argY)){
        return false;
    }
    return vrf::inView(X(), Y(), argX, argY, viewRange());
}

void CharObject::trimInViewCO()
{
    stdf::inplace_vector<uint64_t, 128> sbuf;
    std::vector<uint64_t> dbuf;

    for(auto p = m_inViewCOList.begin(); p != m_inViewCOList.end();){
        if(inView(p->second.mapUID, p->second.x, p->second.y)){
            ++p;
        }
        else{
            if(sbuf.size() < sbuf.capacity()){
                sbuf.push_back(p->first);
            }
            else{
                dbuf.push_back(p->first);
            }
            p = m_inViewCOList.erase(p);
        }
    }

    for(const auto uid: sbuf){
        onInViewCODisappear(uid);
    }

    for(const auto uid: dbuf){
        onInViewCODisappear(uid);
    }
}

void CharObject::foreachInViewCO(std::function<void(const COLocation &)> fnOnLoc)
{
    // updateInViewCO() may get called in fnOnLoc
    // it may change m_inViewCOList

    stdf::inplace_vector<COLocation, 128> sbuf;
    std::vector<COLocation> dbuf;

    for(const auto &[_, coLoc]: m_inViewCOList){
        if(sbuf.size() < sbuf.capacity()){
            sbuf.push_back(coLoc);
        }
        else{
            dbuf.push_back(coLoc);
        }
    }

    for(const auto &coLoc: sbuf){
        fnOnLoc(coLoc);
    }

    for(const auto &coLoc: dbuf){
        fnOnLoc(coLoc);
    }
}

bool CharObject::removeInViewCO(uint64_t uid)
{
    if(auto p = m_inViewCOList.find(uid); p != m_inViewCOList.end()){
        m_inViewCOList.erase(p);
        return true;
    }
    return false;
}

int CharObject::updateInViewCO(const COLocation &coLoc, bool forceDelete)
{
    if(!forceDelete && inView(coLoc.mapUID, coLoc.x, coLoc.y)){
        return m_inViewCOList.insert_or_assign(coLoc.uid, COLocation
        {
            .uid    = coLoc.uid,
            .mapUID = coLoc.mapUID,

            .x = coLoc.x,
            .y = coLoc.y,

            // for CO mov: 1. send ACTION_MOVE to map, map then does boardcasts for the ACTION_MOVE
            //             2. send ACTION_STAND to all its cached neighbors

            // this makes the possibility:
            //
            //     1. neighbor firstly received ACTION_STAND, which has a valid direction
            //     2. neighbor then received ACTION_MOVE from map, which doesn't have an direction
            //
            // if 2) overwrites 1), neighbor has no valid direction for the moving CO
            // current solution is always reusing last direction if new coming action doesn't have one

            // if this is the first action, and without a valid direction
            // then we keep the cached direction as DIR_NONE
            .direction = pathf::dirValid(coLoc.direction) ? coLoc.direction : [&coLoc, this]() -> int
            {
                if(const auto p = getInViewCOPtr(coLoc.uid)){
                    return p->direction;
                }
                return DIR_NONE;
            }(),

            // now if it moved to another grid
            // just came into view: the caller's, now if its action put it there, 0 if it may have stood there for long, see actionEnterTime()
            .enterTime = [&coLoc, this]() -> uint64_t
            {
                if(const auto p = getInViewCOPtr(coLoc.uid)){
                    if(p->mapUID == coLoc.mapUID && p->x == coLoc.x && p->y == coLoc.y){
                        return p->enterTime;
                    }
                    return hres_tstamp().to_msec();
                }
                return coLoc.enterTime;
            }(),
        }).second ? 1 : 0;
    }
    else{
        return m_inViewCOList.erase(coLoc.uid) ? -1 : 0;
    }
}

uint64_t CharObject::actionEnterTime(const ActionNode &action)
{
    switch(action.type){
        case ACTION_SPAWN:
        case ACTION_MOVE:
        case ACTION_JUMP:
        case ACTION_SPACEMOVE:
            {
                return hres_tstamp().to_msec();
            }
        default:
            {
                return 0;
            }
    }
}

ActionNode CharObject::makeActionStand() const
{
    ActionNode stand = ActionStand
    {
        .direction = Direction(),
        .x = X(),
        .y = Y(),
    };

    switch(uidf::getUIDType(UID())){
        case UID_MON:
            {
                break;
            }
        case UID_NPC:
            {
                // x: stand
                // 1: act
                // 2: actEx
                stand.extParam.stand.npc.act = 0;
                break;
            }
        default:
            {
                break;
            }
    }
    return stand;
}

void CharObject::dispatchAction(const ActionNode &action, bool interrupt)
{
    fflassert(hasActorPod());
    AMAction amA;
    std::memset(&amA, 0, sizeof(amA));

    amA.UID = UID();
    amA.masterUID = masterUID();
    amA.mapUID = mapUID();
    amA.viewRange = viewRange();
    amA.flags = actionFlags(interrupt);
    amA.action = action;

    if(auto boPtr = dynamic_cast<BattleObject *>(this)){
        boPtr->setLastAction(amA.action.type);
    }

    m_actorPod->post(mapUID(), {AM_ACTION, amA});
}

void CharObject::dispatchObserverNetPackage(uint8_t type, const void *buf, size_t bufLen)
{
    fflassert(hasActorPod());
    if(hidden()){
        return;
    }

    const auto data = static_cast<const uint8_t *>(buf);

    m_actorPod->post(mapUID(), {AM_OBSERVERNETPACKAGE, cerealf::serialize(SDObserverNetPackage
    {
        .uid = UID(),

        .x = X(),
        .y = Y(),

        .package
        {
            .type = type,
            .buf {data, data + bufLen},
        },
    })});
}

void CharObject::dispatchAction(uint64_t uid, const ActionNode &action)
{
    fflassert(hasActorPod());
    if(hidden()){
        return;
    }

    AMAction amA;
    std::memset(&amA, 0, sizeof(amA));

    amA.UID = UID();
    amA.masterUID = masterUID();
    amA.mapUID = mapUID();
    amA.viewRange = viewRange();
    amA.flags = actionFlags();
    amA.action = action;
    m_actorPod->post(uid, {AM_ACTION, amA});
}

void CharObject::setHidden(bool hidden)
{
    fflassert(hasActorPod());
    if(m_hidden == hidden){
        return;
    }

    m_hidden = hidden;

    AMCOHidden amCOH;
    std::memset(&amCOH, 0, sizeof(amCOH));

    amCOH.X = X();
    amCOH.Y = Y();
    amCOH.hidden = hidden;
    m_actorPod->post(mapUID(), {AM_COHIDDEN, amCOH});

    // the map takes AM_COHIDDEN first, then forwards this stand to observers
    if(!hidden){
        dispatchAction(makeActionStand());
    }
}
