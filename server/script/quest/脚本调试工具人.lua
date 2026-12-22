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
                '我可以帮你测试任务脚本功能。',
            },
            {
                dialog.link('npc_test_script', '测试脚本'),
                dialog.link('npc_test_map_trigger', '测试地图网格触发'),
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
