#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <iostream>
#include <sstream>
#include <string>
#include <sol/sol.hpp>
#include "argf.hpp"
#include "corof.hpp"
#include "log.hpp"
#include "server.hpp"
#include "serverargparser.hpp"
#include "serverobject.hpp"
#include "serverluacoroutinerunner.hpp"
#include "totype.hpp"
#include "uidf.hpp"

class PeerConfig;
class ActorPool;
class DBPod;
class MapBinDB;
class ScriptWindow;
class ProfilerWindow;
class MainWindow;
class ServerPasswordWindow;
class ServerConfigureWindow;
class ServerConfigHolder;
class PodMonitorWindow;
class ActorMonitorWindow;

ServerArgParser       *g_serverArgParser = nullptr;
PeerConfig            *g_peerConfig = nullptr;
Log                   *g_mir2xLog = nullptr;
ActorPool             *g_actorPool = nullptr;
DBPod                 *g_dbPod = nullptr;
MapBinDB              *g_mapBinDB = nullptr;
ScriptWindow          *g_scriptWindow = nullptr;
ProfilerWindow        *g_profilerWindow = nullptr;
MainWindow            *g_mainWindow = nullptr;
Server                *g_server = nullptr;
ServerPasswordWindow  *g_serverPasswordWindow = nullptr;
ServerConfigureWindow *g_serverConfigureWindow = nullptr;
ServerConfigHolder    *g_serverConfigHolder = nullptr;
PodMonitorWindow      *g_podMonitorWindow = nullptr;
ActorMonitorWindow    *g_actorMonitorWindow = nullptr;

namespace
{
    void require(bool condition, const char *message)
    {
        INFO(message);
        REQUIRE(condition);
    }

    class TestMapObject final: public ServerObject
    {
        public:
            TestMapObject()
                : ServerObject(uidf::getBaseMapUID(1, 0))
            {}

        public:
            corof::awaitable<> onActorMsg(const ActorMsgPack &) override
            {
                return {};
            }
    };

    constexpr static unsigned char mapScript []
    {
        #embed "../../src/servermap.lua" suffix(,)
        '\0'
    };

    // stands for the C++ bindings of ServerMap::LuaThreadRunner that the grid triggers use
    // TEST.grids['x,y'] holds the trigger ids of a grid in install order, as MapGrid::triggerList does
    constexpr const char *mapBindings = R"###(
        TEST = {grids = {}, rects = {}, ran = {}, switched = {}, notices = {}}

        local lastKey = 5000
        function servermap.rollKey()
            lastKey = lastKey + 1
            return lastKey
        end

        -- a retire notice to a quest, recorded instead of sent
        function uidRemoteCall(uid, ...)
            table.insert(TEST.notices, {uid = uid, args = table.pack(...)})
        end

        local lastID = 0
        local function eachGrid(rectList, func)
            for _, rect in ipairs(rectList) do
                for dx = 0, rect.w - 1 do
                    for dy = 0, rect.h - 1 do
                        func((rect.x + dx) .. ',' .. (rect.y + dy))
                    end
                end
            end
        end

        function _RSVD_NAME_allocateGridTriggerId(rectList)
            lastID = lastID + 1
            TEST.rects[lastID] = rectList
            eachGrid(rectList, function(grid)
                TEST.grids[grid] = TEST.grids[grid] or {}
                table.insert(TEST.grids[grid], lastID)
            end)
            return lastID
        end

        function _RSVD_NAME_removeGridTriggerId(id)
            local rectList = TEST.rects[id]
            if not rectList then
                return
            end

            TEST.rects[id] = nil
            eachGrid(rectList, function(grid)
                for i, gridID in ipairs(TEST.grids[grid]) do
                    if gridID == id then
                        table.remove(TEST.grids[grid], i)
                        break
                    end
                end
            end)
        end

        function _RSVD_NAME_getGridTriggerIDList(x, y)
            local idList = {}
            for i, id in ipairs(TEST.grids[x .. ',' .. y] or {}) do
                idList[i] = id
            end
            return idList
        end

        -- safe zone bindings: TEST.zones[id] holds {rects = ..., circles = ...} of a live zone, TEST.zoneCalls logs every call
        TEST.zones, TEST.zoneCalls = {}, {}
        local lastZoneID = 0

        function _RSVD_NAME_allocateSafeZoneId(rectList, circleList)
            lastZoneID = lastZoneID + 1
            TEST.zones[lastZoneID] = {rects = rectList, circles = circleList}
            table.insert(TEST.zoneCalls, 'add' .. lastZoneID)
            return lastZoneID
        end

        function _RSVD_NAME_updateSafeZoneId(id, rectList, circleList)
            table.insert(TEST.zoneCalls, 'update' .. id)
            if not TEST.zones[id] then
                return false
            end
            TEST.zones[id] = {rects = rectList, circles = circleList}
            return true
        end

        function servermap.getMapSize()
            return 400, 300
        end

        -- whether a zone has exactly these shapes, each shape given as {x, y, w, h} or {x, y, r}
        function TEST.zoneIs(id, rects, circles)
            local zone = TEST.zones[id]
            if not zone or #zone.rects ~= #rects or #zone.circles ~= #circles then
                return false
            end

            for i, rect in ipairs(rects) do
                local z = zone.rects[i]
                if z.x ~= rect[1] or z.y ~= rect[2] or z.w ~= rect[3] or z.h ~= rect[4] then
                    return false
                end
            end

            for i, circle in ipairs(circles) do
                local z = zone.circles[i]
                if z.x ~= circle[1] or z.y ~= circle[2] or z.r ~= circle[3] then
                    return false
                end
            end
            return true
        end

        function _RSVD_NAME_removeSafeZoneId(id)
            table.insert(TEST.zoneCalls, 'remove' .. id)
            TEST.zones[id] = nil
        end

        function servermap.uidGridMapSwitch(uid, x, y)
            table.insert(TEST.switched, uid)
            return true
        end

        -- the addNPChar coop: TEST.npcCalls logs every spawn request, a taken name is a script bug, x < 0 can't be spawned
        TEST.npcs, TEST.npcCalls = {}, {}
        local lastNPCUID = 9000

        _G['_RSVD_NAME_addNPChar' .. SYS_COOP] = function(name, look, x, y, dir, strictLoc, code, onDone)
            table.insert(TEST.npcCalls, {name = name, look = look, x = x, y = y, dir = dir, strictLoc = strictLoc, code = code})
            if TEST.npcs[name] then
                onDone(nil, 'taken')
            elseif x < 0 then
                onDone()
            else
                lastNPCUID = lastNPCUID + 1
                TEST.npcs[name] = lastNPCUID
                onDone(lastNPCUID)
            end
        end

        -- a handler that records its name when it runs
        function TEST.handler(name, result)
            return function(uid, x, y)
                table.insert(TEST.ran, name)
                return result
            end
        end

        function TEST.same(a, b)
            if #a ~= #b then
                return false
            end

            for i = 1, #a do
                if a[i] ~= b[i] then
                    return false
                end
            end
            return true
        end
    )###";

    struct MapFixture
    {
        TestMapObject so;

        // the pod is never attached to an actor pool, and ~ActorPod() detaches from g_actorPool, which this test doesn't have
        // so the pod is left alive on purpose
        ServerLuaCoroutineRunner runner{new ActorPod(&so)};

        MapFixture()
        {
            runner.createClassTable("serverobject", nullptr);
            runner.createClassTable("servermap", "serverobject");

            require(runner.execRawString(mapBindings).valid(), "failed to setup map bindings");
            require(runner.execRawString(to_rawcstr(mapScript)).valid(), "failed to load servermap.lua");
        }

        void run(const std::string &code)
        {
            require(runner.execRawString(code.c_str()).valid(), "failed to run lua code");
        }

        bool check(const std::string &expr)
        {
            run("TEST.result = " + expr);
            const sol::object obj = runner.getState()["TEST"]["result"];
            return obj.is<bool>() && obj.as<bool>();
        }
    };

    void testRegistration()
    {
        MapFixture f;
        f.run(R"###(
            TEST.map   = servermap.addGridTrigger(10, 10, TEST.handler('map', false))
            TEST.quest = servermap.addQuestGridTrigger('questA', {{x = 9, y = 10, w = 2, h = 1}}, TEST.handler('questA', false))
            TEST.uid   = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('uid7', false))
        )###");

        require(f.check("TEST.same(servermap.getGridTriggerIDList(10, 10), {TEST.map, TEST.quest, TEST.uid}) and TEST.same(servermap.getGridTriggerIDList(9, 10), {TEST.quest})"), "triggers don't cover their grids in install order");

        require(f.check("servermap.getGridTriggerInfo(TEST.map).type == SYS_EPDEF and servermap.getGridTriggerInfo(TEST.map).uid == nil and servermap.getGridTriggerInfo(TEST.map).quest == nil"), "trigger of the map script doesn't record its type, or records a player or a quest");
        require(f.check("servermap.getGridTriggerInfo(TEST.quest).type == SYS_EPDEF and servermap.getGridTriggerInfo(TEST.quest).uid == nil and servermap.getGridTriggerInfo(TEST.quest).quest == 'questA'"), "all-player trigger of a quest doesn't record its quest");
        require(f.check("servermap.getGridTriggerInfo(TEST.uid).type == SYS_EPUID and servermap.getGridTriggerInfo(TEST.uid).uid == 7 and servermap.getGridTriggerInfo(TEST.uid).quest == 'questA'"), "per-player trigger doesn't record its player and quest");
        require(f.check("servermap.getGridTriggerInfo(12345) == nil"), "a trigger that doesn't exist has info");
    }

    void testDelete()
    {
        MapFixture f;
        f.run(R"###(
            TEST.map  = servermap.addGridTrigger(10, 10, TEST.handler('map', false))
            TEST.uid1 = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('uid7a', false))
            TEST.uid2 = servermap.addUIDGridTrigger(7, 'questA', 11, 10, TEST.handler('uid7b', false))

            servermap.deleteGridTrigger(TEST.map)
            servermap.deleteGridTrigger(TEST.uid1)
            servermap.deleteGridTrigger(TEST.uid1)
            servermap.deleteGridTrigger(12345)
        )###");

        require(f.check("servermap.getGridTriggerInfo(TEST.map) == nil and servermap.getGridTriggerInfo(TEST.uid1) == nil"), "deleted trigger keeps its record");
        require(f.check("TEST.same(servermap.getGridTriggerIDList(10, 10), {})"), "deleted trigger stays on its grid");
        require(f.check("servermap.getGridTriggerInfo(TEST.uid2) ~= nil and TEST.same(servermap.getGridTriggerIDList(11, 10), {TEST.uid2})"), "delete removes another trigger of the same player and quest");
    }

    void testSafeZone()
    {
        MapFixture f;
        f.run(R"###(
            servermap.addSafeZone('map')
            servermap.addSafeZone('grid', 5, 6)
            servermap.addSafeZone('circle', 7, 8, 9)
            servermap.addSafeZone('rect', 1, 2, 3, 4)
            servermap.addSafeZone('shapeGrid', {x = 5, y = 6})
            servermap.addSafeZone('shapeCircle', {x = 7, y = 8, r = 1})
            servermap.addSafeZone('shapeW', {x = 1, y = 2, w = 3})
            servermap.addSafeZone('shapeH', {x = 1, y = 2, h = 4})
            servermap.addSafeZone('shapeWH', {x = 1, y = 2, w = 3, h = 4})
            servermap.addSafeZone('mixed', {{x = 10, y = 20, w = 30, h = 40}, {x = 50, y = 60, r = 5}, {x = 70, y = 80}})
        )###");

        require(f.check("TEST.zoneIs(1, {{0, 0, 400, 300}}, {})"), "a zone without shapes doesn't cover the whole map");
        require(f.check("TEST.zoneIs(2, {{5, 6, 1, 1}}, {})"), "(x, y) isn't a 1x1 rect");
        require(f.check("TEST.zoneIs(3, {}, {{7, 8, 9}})"), "(x, y, r) isn't a circle");
        require(f.check("TEST.zoneIs(4, {{1, 2, 3, 4}}, {})"), "(x, y, w, h) isn't a rect");
        require(f.check("TEST.zoneIs(5, {{5, 6, 1, 1}}, {})"), "{x, y} isn't a 1x1 rect");
        require(f.check("TEST.zoneIs(6, {}, {{7, 8, 1}})"), "{x, y, r} isn't a circle");
        require(f.check("TEST.zoneIs(7, {{1, 2, 3, 1}}, {})"), "{x, y, w} doesn't take h = 1");
        require(f.check("TEST.zoneIs(8, {{1, 2, 1, 4}}, {})"), "{x, y, h} doesn't take w = 1");
        require(f.check("TEST.zoneIs(9, {{1, 2, 3, 4}}, {})"), "{x, y, w, h} isn't a rect");
        require(f.check("TEST.zoneIs(10, {{10, 20, 30, 40}, {70, 80, 1, 1}}, {{50, 60, 5}})"), "a shape list doesn't split into rects and circles");

        f.run(R"###(
            TEST.zoneCalls = {}
            servermap.updateSafeZone('rect', 3, 4, 5)
        )###");

        require(f.check("TEST.same(TEST.zoneCalls, {'update4'}) and TEST.zoneIs(4, {}, {{3, 4, 5}})"), "update doesn't replace the shapes of its zone in place");

        f.run("TEST.zoneCalls = {}");
        for(const char *call:
        {
            "addSafeZone, 'grid', 1, 1",                                  // existing name
            "updateSafeZone, 'none', 1, 1",                               // unknown name
            "addSafeZone, 'bad', 1",                                      // one positional arg
            "addSafeZone, 'bad', 1, 2, 3, 4, 5",                          // five positional args
            "addSafeZone, 'bad', 1, nil",                                 // nil positional arg
            "addSafeZone, 'bad', 1, 2, 1.5",                              // non-integer positional arg
            "addSafeZone, 'bad', 1, 2, -1",                               // negative radius
            "addSafeZone, 'bad', 1, 2, 0",                                // zero radius
            "addSafeZone, 'bad', {x = 1, y = 2, r = 0}",                  // zero radius in a shape
            "addSafeZone, 'bad', 1, 2, 0, 3",                             // empty rect
            "addSafeZone, 'bad', {}",                                     // empty shape list
            "addSafeZone, 'bad', {x = 1}",                                // missing y
            "addSafeZone, 'bad', {x = 1, y = 2, r = 3, w = 4}",           // r with w
            "addSafeZone, 'bad', {x = 1, y = 2, r = 3, h = 4}",           // r with h
            "addSafeZone, 'bad', {x = 1, y = 2, radius = 3}",             // unknown key
            "addSafeZone, 'bad', {1, 2, 3, 4}",                           // positional fields in a shape
            "addSafeZone, 'bad', {x = 1, y = 2, {x = 3, y = 4}}",         // shape and list mixed
            "addSafeZone, 'bad', {{x = 1, y = 2}, name = 'x'}",           // non-index key in a list
            "addSafeZone, 'bad', {{x = 1, y = 2}, {x = 3, y = 4, r = 5, w = 6}}", // one bad shape in a list
        }){
            require(f.check(std::string("not pcall(servermap.") + call + ")"), call);
        }

        require(f.check("not servermap.hasSafeZone('bad') and TEST.same(TEST.zoneCalls, {})"), "a rejected call reaches the map");

        f.run(R"###(
            servermap.deleteSafeZone('grid')
            servermap.deleteSafeZone('grid')
            servermap.deleteSafeZone('none')
            servermap.addSafeZone('grid', 7, 8)
        )###");

        require(f.check("TEST.same(TEST.zoneCalls, {'remove2', 'add11'}) and servermap.hasSafeZone('grid') and not servermap.hasSafeZone('none')"), "delete doesn't drop the name once, or a deleted name can't be added again");
    }

    void testAddNPChar()
    {
        MapFixture f;
        f.run(R"###(
            TEST.plain = servermap.addNPChar{name = '署箭_1', look = 48, x = 22, y = 11}
            TEST.full  = servermap.addNPChar{name = '署箭_2', look = 48, x = 23, y = 11, dir = 3, strictLoc = true, code = 'local x = 1'}
            TEST.none  = servermap.addNPChar{name = '署箭_3', look = 48, x = -1, y = 11}
        )###");

        require(f.check("TEST.plain == 9001 and TEST.full == 9002 and TEST.none == nil"), "the spawned uid doesn't come back, or a failed spawn doesn't give nil");
        require(f.check(R"###(
            (TEST.npcCalls[1].dir == 0) and (TEST.npcCalls[1].strictLoc == false) and (TEST.npcCalls[1].code == '')
                and (TEST.npcCalls[2].dir == 3) and (TEST.npcCalls[2].strictLoc == true) and (TEST.npcCalls[2].code == 'local x = 1')
        )###"), "dir, strictLoc and code don't default to 0, false and no code, or given ones don't reach the map");

        require(f.check("not pcall(servermap.addNPChar, {name = '署箭_1', look = 48, x = 22, y = 11})"), "a taken name doesn't raise");

        f.run("TEST.npcCalls = {}");
        for(const char *call:
        {
            "{look = 48, x = 1, y = 1}",                                 // no name
            "{name = '', look = 48, x = 1, y = 1}",                      // empty name
            "{name = 'a', x = 1, y = 1}",                                // no look
            "{name = 'a', look = 65536, x = 1, y = 1}",                  // look out of range
            "{name = 'a', look = 48, y = 1}",                            // no x
            "{name = 'a', look = 48, x = 1, y = 1, dir = 8}",            // dir out of range
            "{name = 'a', look = 48, x = 1, y = 1, code = 'local ='}",   // syntax error
        }){
            require(f.check(std::string("not pcall(servermap.addNPChar, ") + call + ")"), call);
        }
        require(f.check("#TEST.npcCalls == 0"), "a rejected call reaches the map");
    }

    void testDoor()
    {
        // 困魔咒任务.lua: its per-player trigger lets its own player in, its all-player trigger turns everybody else away
        MapFixture f;
        f.run(R"###(
            servermap.addQuestGridTrigger('困魔咒任务', {{x = 371, y = 366, w = 1, h = 2}}, TEST.handler('door', false))
            servermap.addUIDGridTrigger(7, '困魔咒任务', {{x = 371, y = 366, w = 1, h = 2}}, TEST.handler('uid7', false))
            servermap.addUIDGridTrigger(9, 'otherQuest', 371, 367, TEST.handler('uid9', false))

            _RSVD_NAME_runGridTrigger(7, 371, 366)
            TEST.ran7, TEST.ran = TEST.ran, {}

            _RSVD_NAME_runGridTrigger(8, 371, 366)
            TEST.ran8, TEST.ran = TEST.ran, {}

            _RSVD_NAME_runGridTrigger(9, 371, 367)
        )###");

        require(f.check("TEST.same(TEST.ran7, {'uid7'})"), "a per-player trigger of the quest doesn't replace the all-player one of the same quest");
        require(f.check("TEST.same(TEST.ran8, {'door'})"), "a player with no trigger of the quest doesn't get its all-player trigger");
        require(f.check("TEST.same(TEST.ran, {'door', 'uid9'})"), "a per-player trigger of another quest silences the all-player trigger of this quest");
        require(f.check("TEST.same(TEST.switched, {})"), "a grid with a trigger that applies sends the player on by itself");
    }

    void testQuests()
    {
        // per quest, all chosen triggers run in install order, a trigger of the map script always runs
        MapFixture f;
        f.run(R"###(
            servermap.addGridTrigger(10, 10, TEST.handler('map', false))
            servermap.addQuestGridTrigger('questA', 10, 10, TEST.handler('A', false))
            servermap.addQuestGridTrigger('questB', 10, 10, TEST.handler('B', false))
            servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('7A', false))
            servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('7A2', false))
            servermap.addUIDGridTrigger(8, 'questB', 10, 10, TEST.handler('8B', false))

            _RSVD_NAME_runGridTrigger(7, 10, 10)
            TEST.ran7, TEST.ran = TEST.ran, {}

            _RSVD_NAME_runGridTrigger(8, 10, 10)
            TEST.ran8, TEST.ran = TEST.ran, {}

            _RSVD_NAME_runGridTrigger(9, 10, 10)
        )###");

        require(f.check("TEST.same(TEST.ran7, {'map', 'B', '7A', '7A2'})"), "player 7 doesn't get its own triggers of questA and the all-player ones of the other quests, in install order");
        require(f.check("TEST.same(TEST.ran8, {'map', 'A', '8B'})"), "player 8 doesn't get its own trigger of questB and the all-player ones of the other quests, in install order");
        require(f.check("TEST.same(TEST.ran, {'map', 'A', 'B'})"), "a player with no per-player trigger doesn't get all the all-player triggers, in install order");
    }

    void testSnapshot()
    {
        // the first handler deletes the second trigger and adds one, the dispatch runs neither
        MapFixture f;
        f.run(R"###(
            servermap.addQuestGridTrigger('questA', 10, 10, function(uid, x, y)
                table.insert(TEST.ran, 'first')
                servermap.deleteGridTrigger(TEST.deleted)
                TEST.added = servermap.addQuestGridTrigger('questC', 10, 10, TEST.handler('added', false))
            end)

            TEST.deleted = servermap.addQuestGridTrigger('questB', 10, 10, TEST.handler('deleted', false))
            servermap.addQuestGridTrigger('questD', 10, 10, TEST.handler('last', false))

            _RSVD_NAME_runGridTrigger(7, 10, 10)
        )###");

        require(f.check("TEST.same(TEST.ran, {'first', 'last'})"), "the dispatch runs a trigger deleted or added by an earlier handler, or misses one it chose");
        require(f.check("servermap.getGridTriggerInfo(TEST.added) ~= nil and TEST.same(servermap.getGridTriggerIDList(10, 10), {1, 3, TEST.added})"), "the trigger added by a handler isn't installed");
    }

    void testRetire()
    {
        // only a per-player handler returning exactly true retires its trigger, no result sends the player on
        MapFixture f;
        f.run(R"###(
            TEST.keepFalse  = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('false', false))
            TEST.keepNil    = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('nil', nil))
            TEST.keepOne    = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('one', 1))
            TEST.keepString = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('string', 'true'))
            TEST.retired    = servermap.addUIDGridTrigger(7, 'questA', 10, 10, TEST.handler('true', true))
            TEST.allPlayer  = servermap.addQuestGridTrigger('questB', 10, 10, TEST.handler('allPlayer', true))

            _RSVD_NAME_runGridTrigger(7, 10, 10)
            TEST.ranFirst, TEST.ran = TEST.ran, {}

            _RSVD_NAME_runGridTrigger(7, 10, 10)
        )###");

        require(f.check("TEST.same(TEST.ranFirst, {'false', 'nil', 'one', 'string', 'true', 'allPlayer'})"), "the dispatch doesn't run every chosen trigger");
        require(f.check("servermap.getGridTriggerInfo(TEST.retired) == nil"), "a per-player trigger returning true isn't retired");
        require(f.check("(servermap.getGridTriggerInfo(TEST.keepFalse) ~= nil) and (servermap.getGridTriggerInfo(TEST.keepNil) ~= nil) and (servermap.getGridTriggerInfo(TEST.keepOne) ~= nil) and (servermap.getGridTriggerInfo(TEST.keepString) ~= nil)"), "a per-player trigger returning something other than true is retired");
        require(f.check("servermap.getGridTriggerInfo(TEST.allPlayer) ~= nil"), "an all-player trigger returning true is retired");
        require(f.check("TEST.same(TEST.ran, {'false', 'nil', 'one', 'string', 'allPlayer'})"), "the retired trigger still runs");
        require(f.check("TEST.same(TEST.switched, {})"), "a handler returning true sends the player on");
    }

    void testLetThrough()
    {
        // only another player's per-player trigger on the grid: nothing applies, the grid sends the player on
        MapFixture f;
        f.run(R"###(
            servermap.addUIDGridTrigger(9, 'questA', 10, 10, TEST.handler('uid9', false))
            _RSVD_NAME_runGridTrigger(7, 10, 10)
        )###");

        require(f.check("TEST.same(TEST.ran, {}) and TEST.same(TEST.switched, {7})"), "a player isn't let through a grid with only another player's trigger");
    }

    void testRaise()
    {
        // a raising handler is logged, the triggers after it still run
        MapFixture f;
        f.run(R"###(
            TEST.logs = {}
            addLog = function(logType, format, ...)
                table.insert(TEST.logs, string.format(format, ...))
            end

            TEST.raising = servermap.addQuestGridTrigger('questA', 10, 10, function(uid, x, y)
                error('raised by the trigger')
            end)
            servermap.addQuestGridTrigger('questB', 10, 10, TEST.handler('after', false))

            _RSVD_NAME_runGridTrigger(7, 10, 10)

            TEST.logged = false
            TEST.logHead = TEST.logs[1] == string.format('Grid trigger %d of quest questA raised for player 7 at (10, 10)', TEST.raising)
            for _, line in ipairs(TEST.logs) do
                TEST.logged = TEST.logged or (string.find(line, 'raised by the trigger', 1, true) ~= nil)
            end
        )###");

        require(f.check("TEST.same(TEST.ran, {'after'})"), "a raising handler stops the triggers after it");
        require(f.check("TEST.logHead and TEST.logged"), "a raising handler isn't logged with its trigger, quest, player, grid and error");
        require(f.check("servermap.getGridTriggerInfo(TEST.raising) ~= nil"), "a raising trigger is deleted");
    }

    void testNamed()
    {
        MapFixture f;
        f.run(R"###(
            TEST.first      = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'door', 1, 7001, 10, 10, TEST.handler('first', false))
            TEST.second     = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'door', 2, 7001, 11, 10, TEST.handler('second', false))
            TEST.other      = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'gate', 3, 7001, 10, 10, TEST.handler('other', false))
            TEST.otherQuest = _RSVD_NAME_setUIDGridTrigger(7, 'questB', 'door', 4, 7002, 10, 10, TEST.handler('otherQuest', false))
            TEST.otherUID   = _RSVD_NAME_setUIDGridTrigger(8, 'questA', 'door', 5, 7001, 10, 10, TEST.handler('otherUID', false))
        )###");

        require(f.check("(servermap.getGridTriggerInfo(TEST.first) == nil) and TEST.same(servermap.getGridTriggerIDList(11, 10), {TEST.second})"), "installing a name again doesn't replace the trigger of the name");
        require(f.check("TEST.same(servermap.getGridTriggerIDList(10, 10), {TEST.other, TEST.otherQuest, TEST.otherUID})"), "a name replaces a trigger of another name, quest or player");
        require(f.check("(servermap.getGridTriggerInfo(TEST.second).name == 'door') and (servermap.getGridTriggerInfo(TEST.second).version == 2)"), "a named trigger doesn't record its name and version");

        // a delete by name with the version of an old copy leaves the newer one
        f.run("_RSVD_NAME_deleteUIDGridTrigger(7, 'questA', 'door', 1)");
        require(f.check("servermap.getGridTriggerInfo(TEST.second) ~= nil"), "a delete of an old version deletes the newer copy of the name");

        f.run("_RSVD_NAME_deleteUIDGridTrigger(7, 'questA', 'door', 2) _RSVD_NAME_deleteUIDGridTrigger(7, 'questA', 'gate')");
        require(f.check("(servermap.getGridTriggerInfo(TEST.second) == nil) and (servermap.getGridTriggerInfo(TEST.other) == nil) and TEST.same(servermap.getGridTriggerIDList(10, 10), {TEST.otherQuest, TEST.otherUID})"), "a delete by name doesn't delete its trigger, or deletes another one");
        require(f.check("pcall(_RSVD_NAME_deleteUIDGridTrigger, 7, 'questA', 'door', 2)"), "a delete by name of a trigger already deleted raises");

        // the name is free again
        f.run("TEST.again = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'door', 6, 7001, 12, 10, TEST.handler('again', false))");
        require(f.check("(servermap.getGridTriggerInfo(TEST.again).name == 'door') and TEST.same(servermap.getGridTriggerIDList(12, 10), {TEST.again})"), "a name deleted can't be installed again");
    }

    void testRetireNotice()
    {
        // a retire of a trigger the quest saves is reported with the player, the name and the version, one on a map copy isn't
        MapFixture f;
        f.run(R"###(
            TEST.saved = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'door', 5, 7001, 10, 10, TEST.handler('saved', true))
            TEST.copy  = _RSVD_NAME_setUIDGridTrigger(7, 'questA', 'gate', nil, nil, 11, 10, TEST.handler('copy', true))
            _RSVD_NAME_runGridTrigger(7, 10, 10)
            _RSVD_NAME_runGridTrigger(7, 11, 10)
        )###");

        require(f.check("(servermap.getGridTriggerInfo(TEST.saved) == nil) and (servermap.getGridTriggerInfo(TEST.copy) == nil)"), "a named trigger returning true isn't retired");
        require(f.check(R"###(
            (#TEST.notices == 1) and (TEST.notices[1].uid == 7001) and (TEST.notices[1].args[1] == 7) and (TEST.notices[1].args[2] == 'door') and (TEST.notices[1].args[3] == 5)
                and (string.find(TEST.notices[1].args[4], '_RSVD_NAME_retireQuestGridTrigger', 1, true) ~= nil)
        )###"), "a retire isn't reported to its quest with the player, name and version, or a trigger the quest doesn't save is reported");
    }


    class CoutBufferRestore
    {
        private:
            std::ostream &m_stream;
            std::streambuf * const m_saved;

        public:
            CoutBufferRestore(std::ostream &stream, std::streambuf *replacement)
                : m_stream(stream)
                , m_saved(stream.rdbuf(replacement))
            {}

            ~CoutBufferRestore()
            {
                m_stream.rdbuf(m_saved);
            }
    };
    struct ServerTestEnvironment
    {
        char arg0[32] = "gridtrigger_test";
        char arg1[16] = "--slave";
        char arg2[32] = "--master-ip=127.0.0.1";
        char *argv[4]{arg0, arg1, arg2, nullptr};
        std::unique_ptr<argf::parser> parser;
        std::unique_ptr<ServerArgParser> serverArgs;
        std::ostringstream logBannerDiscard;
        std::unique_ptr<Log> log;
        std::unique_ptr<Server> server;

        struct ResetGlobals
        {
            ~ResetGlobals()
            {
                g_server = nullptr;
                g_mir2xLog = nullptr;
                g_serverArgParser = nullptr;
            }
        } resetGlobals;

        ServerTestEnvironment()
        {
            parser = std::make_unique<argf::parser>(3, argv);
            serverArgs = std::make_unique<ServerArgParser>(*parser);
            serverArgs->setSharedConfig(ServerArgParser::MasterSharedConfig
            {
                .logicalFPS = 1,
                .summonCount = 1,
            });
            g_serverArgParser = serverArgs.get();

            {
                CoutBufferRestore redirect(std::cout, logBannerDiscard.rdbuf());
                log = std::make_unique<Log>("mir2x-gridtrigger-test");
            }
            g_mir2xLog = log.get();

            server = std::make_unique<Server>();
            g_server = server.get();
        }
    };
}

TEST_CASE_METHOD(ServerTestEnvironment, "Registration", "[unit][gridtrigger]")
{
    testRegistration();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Delete", "[unit][gridtrigger]")
{
    testDelete();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Door", "[unit][gridtrigger]")
{
    testDoor();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Quests", "[unit][gridtrigger]")
{
    testQuests();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Snapshot", "[unit][gridtrigger]")
{
    testSnapshot();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Retire", "[unit][gridtrigger]")
{
    testRetire();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Let Through", "[unit][gridtrigger]")
{
    testLetThrough();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Raise", "[unit][gridtrigger]")
{
    testRaise();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Named", "[unit][gridtrigger]")
{
    testNamed();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Retire Notice", "[unit][gridtrigger]")
{
    testRetireNotice();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Safe Zone", "[unit][gridtrigger][safezone]")
{
    testSafeZone();
}

TEST_CASE_METHOD(ServerTestEnvironment, "Add NPC", "[unit][gridtrigger][addnpchar]")
{
    testAddNPChar();
}
