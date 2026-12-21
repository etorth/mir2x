-- the states of a challenge running, the triggers on the player outlive it, i.e. a death after quest done
_G.challengeStates = {'quest_setup_player_die_trigger', 'quest_setup_player_offline_trigger', 'quest_setup_kill_trigger'}

quest.setQuestFSMTable(
{
    [SYS_ENTER] = function(uid, value)
        uidRemoteCall(quest.getNPCharUID('道馆_1', '士官_1'), uid,
        [[
            local playerUID = ...
            local dialog = require('include.dialog')
            dialog.post(playerUID, '和队友开始挑战珐玛大陆的怪物吧！',
            dialog.link(SYS_EXIT, '好的'))
        ]])
        quest.setQuestState{uid=uid, state='quest_setup_player_die_trigger'}
    end,

    quest_setup_player_die_trigger = function(uid, value)
        uidRemoteCall(uid, getUID(), uid,
        [[
            local questUID, playerUID = ...
            player.addTrigger(SYS_ON_DIE, function()
                uidRemoteCall(questUID, playerUID,
                [=[
                    local playerUID = ...
                    quest.setQuestState{uid=playerUID, from=challengeStates, state='quest_abort_by_die'}
                ]=])
                return true
            end)
        ]])
        quest.setQuestState{uid=uid, state='quest_setup_player_offline_trigger'}
    end,

    quest_setup_player_offline_trigger = function(uid, value)
        uidRemoteCall(uid, getUID(), uid,
        [[
            local questUID, playerUID = ...
            player.addTrigger(SYS_ON_OFFLINE, function()
                uidRemoteCall(questUID, playerUID,
                [=[
                    local playerUID = ...
                    quest.setQuestState{uid=playerUID, from=challengeStates, state='quest_abort_by_offline'}
                ]=])
                return true
            end)
        ]])
        quest.setQuestState{uid=uid, state='quest_setup_kill_trigger'}
    end,

    quest_setup_kill_trigger = function(uid, value)
        local triggerKey = uidRemoteCall(uid, quest.getQuestName(), getThreadAddress(),
        [[
            local questName, threadAddress = ...
            local killCount = 0

            return player.addTrigger(SYS_ON_KILL, function(monsterUID)
                local monsterName = dbcom.getMonsterName(uidf.getMonsterID(monsterUID))
                if monsterName then
                    killCount = killCount + 1
                    player.postString([=[任务『%s』正在进行中，消灭一只%s，你已经消灭%d只怪物。]=], questName, monsterName, killCount)

                    if killCount >= 5 then
                        sendNotify(threadAddress, true)
                        return true
                    end
                end
            end)
        ]])

        if waitNotify(30 * 1000) then
            uidRemoteCall(uid, [[ player.postString([=[挑战成功！]=]) ]])
            quest.setQuestState{uid=uid, state=SYS_DONE}

        else
            uidRemoteCall(uid, triggerKey,
            [[
                local triggerKey = ...
                player.deleteTrigger(triggerKey)
                player.postString([=[30秒已过，你超时了，挑战失败。]=])
            ]])
            quest.setQuestState{uid=uid, state='quest_failed'}
        end
    end,

    quest_failed = function(uid, args)
        quest.setQuestDesp{uid=uid, '挑战超时，任务失败。可以找士官重新挑战。'}
    end,

    quest_abort_by_die = function(uid, args)
        local team = quest.getQuestTeam(uid)
        for _, playerUID in ipairs(team[SYS_QUESTFIELD.TEAM.ROLELIST]) do
            uidRemoteCall(playerUID, uid, quest.getQuestName(),
            [[
                local deadPlayerUID, questName = ...
                if deadPlayerUID == getUID() then
                    player.postString([=[你死了，任务『%s』终止。]=], questName)
                else
                    player.postString([=[你的队友『%s』死了，任务『%s』终止。]=], api.player.getName(deadPlayerUID), questName)
                end
            ]])

            if playerUID ~= uid then
                quest.setQuestState{uid=playerUID, from=challengeStates, state=SYS_DONE}
            end
        end
        quest.setQuestState{uid=uid, state=SYS_DONE}
    end,

    quest_abort_by_offline = function(uid, args)
        quest.setQuestState{uid=uid, state=SYS_DONE}
    end,
})

uidRemoteCall(quest.getNPCharUID('道馆_1', '士官_1'), getUID(), quest.getQuestName(),
[[
    local questUID, questName = ...
    local questPath = {SYS_EPQST, questName}
    local dialog = require('include.dialog')

    npchar.setQuestHandler(questName,
    {
        [SYS_ENTER] = function(uid, value)
            local currState = uidRemoteCall(questUID, uid,
            [=[
                local playerUID = ...
                return quest.dbGetQuestState(playerUID)
            ]=])

            if currState == SYS_DONE then
                dialog.post(uid, questPath, '你已经完成挑战任务。',
                dialog.link(SYS_EXIT, '退出'))

            elseif currState ~= nil and currState ~= 'quest_failed' then
                dialog.post(uid, questPath, '请继续你的挑战任务。',
                dialog.link(SYS_EXIT, '退出'))

            else
                local teamLeader = uidRemoteCall(uid, [=[ return player.getTeamLeader() ]=])
                if not teamLeader then
                    dialog.post(uid, questPath, '请先组建一个队伍',
                    dialog.link(SYS_EXIT, '退出'))

                elseif teamLeader ~= uid then
                    dialog.post(uid, questPath, '你不是队长',
                    dialog.link(SYS_EXIT, '退出'))

                else
                    local teamMemberList = uidRemoteCall(uid, [=[ return player.getTeamMemberList() ]=])
                    if #teamMemberList >= 2 then
                        dialog.post(uid, questPath, '你拥有一个队伍，愿意接受任务吗？',
                        {
                            dialog.link('npc_accept_quest', '同意'),
                            dialog.link(SYS_EXIT, '退出'),
                        })

                    elseif uidRemoteCall(uid, [=[ return player.getLevel() ]=]) < 7 then
                        dialog.post(uid, questPath, '你的等级太低，请至少添加一名队友结队冒险，或者升到7级再来找我。',
                        dialog.link(SYS_EXIT, '退出'))

                    else
                        dialog.post(uid, questPath, '你确定独自冒险吗？',
                        {
                            dialog.link('npc_accept_quest', '同意'),
                            dialog.link(SYS_EXIT, '退出'),
                        })
                    end
                end
            end
        end,

        npc_accept_quest = function(uid, value)
            local teamRoleList = uidRemoteCall(questUID, uid,
            [=[
                local playerUID = ...
                quest.setQuestTeam{uid=playerUID, randRole=true, propagate=true}
                return quest.getQuestTeam(playerUID)[SYS_QUESTFIELD.TEAM.ROLELIST]
            ]=])

            for _, teamRole in ipairs(teamRoleList) do
                uidRemoteCall(questUID, teamRole,
                [=[
                    local teamRole = ...
                    quest.setQuestState{uid=teamRole, from={SYS_LUANIL, 'quest_failed'}, state=SYS_ENTER}
                ]=])
            end
        end,
    })
]])
