_G.minQuestLevel = 7
_G.questDoneFlag = 'done_quest_万事通的烦恼'

quest.addQuestTrigger(SYS_ON_LEVELUP, function(playerUID, oldLevel, newLevel)
    if oldLevel < minQuestLevel and newLevel >= minQuestLevel then
        uidRemoteCall(playerUID, newLevel,
        [[
            local newLevel = ...
            player.postString([=[恭喜你升到%d级，快去找道馆的万拍子看看，他好像正需要人帮忙。]=], newLevel)
        ]])
    end
end)

quest.setQuestFSMTable(
{
    [SYS_ENTER] = function(uid, value)
        uidRemoteCall(quest.getNPCharUID('道馆_1', '万事通_1'), uid,
        [[
            local playerUID = ...
            local dialog = require('include.dialog')
            dialog.post(playerUID, '多谢少侠出手相助！最近城外钉耙猫肆虐，请少侠出城斩杀一只<t color="red">钉耙猫</t>，事后我万拍子有礼物奉上！',
            dialog.link(SYS_EXIT, '好的'))
        ]])

        quest.setQuestState{uid=uid, state='quest_setup_kill_trigger'}
    end,

    ['quest_setup_kill_trigger'] = function(uid, value)
        uidRemoteCall(uid, getUID(),
        [[
            local questUID = ...
            player.addTrigger(SYS_ON_KILL, function(monsterUID)
                if uidf.isMonster(monsterUID, '钉耙猫') then
                    player.postString([=[已经消灭一只钉耙猫，去找万拍子交谈获取礼物。]=])
                    uidRemoteCall(questUID, getUID(),
                    [=[
                        local playerUID = ...
                        quest.setQuestState{uid=playerUID, from='quest_setup_kill_trigger', state='quest_killed_monster'}
                    ]=])
                    return true
                end
            end)
        ]])

        quest.setupNPCQuestBehavior('道馆_1', '万事通_1', uid,
        [[
            return quest.getQuestName()
        ]],
        [[
            local questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_LABEL] = '关于钉耙猫',
                [SYS_ENTER] = function(uid, value)
                    dialog.post(uid, questPath,
                    {
                        '那<t color="red">钉耙猫</t>原本是温顺的小猫，近年不知为何开始变得像猩猩一般强健，还偷走附近农户的钉耙向行人胡乱攻击。',
                        '少侠你可要千万当心！',
                    },
                    dialog.link(SYS_EXIT, '好的'))
                end,
            }
        ]])
    end,

    ['quest_killed_monster'] = function(uid, value)
        quest.setupNPCQuestBehavior('道馆_1', '万事通_1', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_LABEL] = '领取奖励',
                [SYS_ENTER] = function(uid, value)
                    -- the switch first, the reward only for the click that made it
                    if not uidRemoteCall(questUID, uid,
                    [=[
                        local playerUID = ...
                        return quest.setQuestState{uid=playerUID, from='quest_killed_monster', state=SYS_DONE}
                    ]=]) then
                        return
                    end

                    dialog.post(uid, questPath, '少侠神勇！我万拍子果然没有看错，这是我的一点心意，还望少侠收下！',
                    dialog.link(SYS_EXIT, '关闭'))

                    uidRemoteCall(uid,
                    [=[
                        player.addItem(dbcom.getItemID('铁剑'), 1)
                        player.addItem(dbcom.getItemID('太阳水'), 5)
                    ]=])
                end,
            }
        ]])
    end,
})

uidRemoteCall(quest.getNPCharUID('道馆_1', '万事通_1'), getUID(), quest.getQuestName(), minQuestLevel, questDoneFlag,
[[
    local questUID, questName, minQuestLevel, questDoneFlag = ...
    local questPath = {SYS_EPQST, questName}
    local dialog = require('include.dialog')

    npchar.setQuestHandler(questName,
    {
        [SYS_CHECKACTIVE] = function(uid)
            local level, hasDoneFlag = uidRemoteCall(uid, questDoneFlag,
            [=[
                local questDoneFlag = ...
                return player.getLevel(), player.dbHasFlag(questDoneFlag)
            ]=])

            if level < minQuestLevel or hasDoneFlag then
                return false
            end

            local questState = uidRemoteCall(questUID, uid,
            [=[
                local playerUID = ...
                return quest.dbGetQuestState(playerUID)
            ]=])

            if questState ~= nil then
                return false
            end

            return true
        end,

        [SYS_ENTER] = function(uid, value)
            dialog.post(uid, questPath, string.format('我万拍子近日愁眉苦脸，都是被那城门外的<t color="red">钉耙猫</t>害的啊！少侠你已经<t color="green">%d</t>级了，愿意帮助老夫吗？', uidRemoteCall(uid, [=[ return player.getLevel() ]=])),
            {
                dialog.link('npc_accept_quest', '同意'),
                dialog.link(SYS_EXIT, '退出'),
            })
        end,

        ['npc_accept_quest'] = function(uid, value)
            uidRemoteCall(questUID, uid,
            [=[
                local playerUID = ...
                quest.setQuestState{uid=playerUID, from=SYS_LUANIL, state=SYS_ENTER}
            ]=])

            uidRemoteCall(uid, questDoneFlag,
            [=[
                local questDoneFlag = ...
                player.dbAddFlag(questDoneFlag)
            ]=])
        end,
    })
]])
