quest.setQuestFSMTable(
{
    [SYS_ENTER] = function(uid, value)
        quest.setupNPCQuestBehavior('道馆_1', '物品展示商人', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')
            return
            {
                [SYS_ENTER] = function(uid, value)
                    dialog.post(uid, questPath, '你是来测试脚本的吗？',
                    {
                        dialog.link('npc_done_test', '完成测试', {close = true}),
                        dialog.link(SYS_EXIT, '退出'),
                    })

                    uidRemoteCall(questUID, uid,
                    [=[
                        local playerUID = ...
                        quest.setQuestDesp{uid=playerUID, '请选择是否要进行脚本测试。'}
                    ]=])
                end,

                npc_done_test = function(uid, value)
                    uidRemoteCall(questUID, uid,
                    [=[
                        local playerUID = ...
                        quest.setQuestState{uid=playerUID, from=SYS_ENTER, state=SYS_DONE}
                    ]=])
                end,
            }
        ]])
    end,
})

uidRemoteCall(quest.getNPCharUID('道馆_1', '物品展示商人'), getUID(), quest.getQuestName(),
[[
    local questUID, questName = ...
    local questPath = {SYS_EPQST, questName}
    local dialog = require('include.dialog')

    npchar.setQuestHandler(questName,
    {
        [SYS_ENTER] = function(uid, value)
            dialog.post(uid, questPath,
            {
                '你好？',
                '我可以帮你测试脚本功能。',
            },
            {
                dialog.link('npc_test_script', '测试脚本'),
                dialog.link('npc_test_deliver_iterms', '测试邮寄'),
                dialog.link('npc_test_map_trigger', '测试地图网格触发'),
                dialog.link('npc_test_switch_map', '测试地图切换', {close = true, args = [=[{'比奇县_0',390,400}]=]}),
                dialog.link('npc_test_random_move', '狂奔', {close = true}),
                dialog.link('npc_test_add_view_range', '增加视野'),
                dialog.link('npc_test_sub_view_range', '减少视野'),
                dialog.link('npc_test_horse', '测试坐骑'),
                npchar.getNPCMapLocXML("event", {id="npc_test_switch_map", close="1"}),
                dialog.link(SYS_EXIT, '退出'),
            })
        end,

        npc_test_script = function(uid, value)
            uidRemoteCall(questUID, uid, questName,
            [=[
                -- a test starts again once the last one is done
                local playerUID, questName = ...
                quest.setQuestState{uid=playerUID, from={SYS_LUANIL, SYS_DONE}, state=SYS_ENTER, exitfunc=function()
                    quest.runNPCEventHandler(quest.getNPCharUID('道馆_1', '物品展示商人'), playerUID, {SYS_EPUID, questName}, SYS_ENTER)
                end}
            ]=])
        end,

        npc_test_switch_map = function(uid, value)
            uidRemoteCall(uid, value,
            [=[
                local dstStr = ...
                player.spaceMove(load('return' .. dstStr)())
            ]=])

            api.player.addItem(uid, '制魔宝玉')
        end,

        npc_test_random_move = function(uid, value)
            local i = 1
            while i < 10000 do
                local done, firstRes = pcall(uidRemoteCall, uid, [=[ return player.randomMove() ]=])
                if done then
                    if firstRes ~= nil then
                        i = i + 1
                        pause(200)
                    end
                else
                    addLog(LOGTYPE_WARNING, 'randomMove(%d) failed: %s', uid, firstRes)
                    break
                end
            end
        end,

        npc_test_add_view_range = function(uid, value)
            local viewRange = uidRemoteCall(uid, [=[ return player.addViewRange(1) ]=])
            api.player.postString(uid, '当前视野：%d', viewRange)
        end,

        npc_test_sub_view_range = function(uid, value)
            local viewRange = uidRemoteCall(uid, [=[ return player.addViewRange(-1) ]=])
            api.player.postString(uid, '当前视野：%d', viewRange)
        end,

        npc_test_horse = function(uid, value)
            -- cycles 褐色马, 白马, 黑马
            local horse = uidRemoteCall(uid,
            [=[
                local horse = player.getHorse() % 3 + 1
                player.setHorse(horse)
                return horse
            ]=])
            api.player.postString(uid, '你获得了坐骑：%s，按ALT+M上马或下马', ({'褐色马', '白马', '黑马'})[horse])
        end,

        npc_test_deliver_iterms = function(uid, value)
            uidRemoteCall(uid,
            [=[
                player.deliverItem(dbcom.getItemID('金币'), 1000)
            ]=])
        end,

        npc_test_map_trigger = function(uid, value)
            dialog.post(uid, questPath,
            {
                '谢谢帮我测试地图网格触发！',
                '去道馆（400，121）看看会发生什么？',
                '走着去，跑着去，飞着去都行',
            },
            dialog.link(SYS_EXIT, '退出'))

            -- The grid test belongs to this map
            -- not to the possibly completed script test.

            uidRemoteCall(questUID, uid, npchar.getMapUID(),
            [=[
                local playerUID, mapUID = ...
                quest.setupInstanceUIDGridTrigger{uid = playerUID, name = 'mapTriggerTest', mapUID = mapUID, x = 400, y = 121,
                argstr = [==[
                    return quest.getQuestName()
                ]==],
                code = [==[
                    local questName = ...
                    return function(uid, x, y)
                        api.player.postString(uid, '任务【%s】：我来到了%d:%d！', questName, x, y)
                        return false
                    end
                ]==]}
            ]=])
        end,
    })
]])
