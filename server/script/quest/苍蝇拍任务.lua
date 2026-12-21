local mondrop = require('quest.include.mondrop')

_G.minQuestLevel = 5

quest.setQuestFSMTable(
{
    -- [271]
    [SYS_DONE] = function(uid)
        quest.setQuestDesp{uid=uid, '把苍蝇拍给了金氏，得到了奖赏。'}
    end,

    [SYS_ENTER] = function(uid, args)
        quest.setQuestDesp{uid=uid, '按照比奇城肉店金氏的嘱托，去找杂货商人吧。'}
        quest.setupNPCQuestBehavior('比奇县_0', '金氏_1', uid,
        [[
            return quest.getQuestName()
        ]],
        [[
            local questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_ENTER] = function(uid, args)
                    dialog.post(uid, questPath, '苍蝇拍还没做好吗？',
                    dialog.link(SYS_EXIT, '结束'))
                end,
            }
        ]])

        quest.setupNPCQuestBehavior('比奇县_0', '杂货商_1', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_ENTER] = function(uid, args)
                    dialog.post(uid, questPath, '最近天气异常的炎热，苍蝇拍的库存货都全部卖光了！<t wrap="0">···</t>你能帮我找些做苍蝇拍的材料来吗？',
                    dialog.link('npc_accept', '好的！'))
                end,

                npc_accept = function(uid, args)
                    dialog.post(uid, questPath, '找到苍蝇拍的材料的话我就会帮你做苍蝇拍！苍蝇拍所需的材料是牛毛和竹棍。牛毛可以从牛身上弄到，竹棍或许能从钉耙猫那儿弄到！',
                    dialog.link(SYS_EXIT, '结束'))

                    api.quest.setState(questUID, {uid=uid, from=SYS_ENTER, state='quest_start_collection'})
                end,
            }
        ]])

        quest.setupNPCQuestBehavior('道馆_1', '万事通_1', uid,
        [[
            local dialog = require('include.dialog')
            return
            {
                [SYS_HIDE] = true,
                [SYS_ENTER] = function(uid, args)
                    dialog.post(uid, '按照金氏的吩咐，去杂货商那儿看看吧！杂货商(450:413)就在金氏店铺右边摆小摊呢！',
                    dialog.link(SYS_ENTER, '返回'))
                end,
            }
        ]])
    end,

    quest_start_collection = function(uid, args)
        quest.setQuestDesp{uid=uid, '杂货商希望你帮他找到制作苍蝇拍的材料竹棍和牛毛，这些东西可以从钉耙猫和牛身上找到。'}

        if api.player.hasItem(uid, '牛毛', 1) and api.player.hasItem(uid, '竹棍', 1) then
            quest.setQuestState{uid=uid, state='quest_complete_collection'}
        end

        if api.player.hasItem(uid, '牛毛', 1) then
            quest.setQuestDesp{uid=uid, '获得了牛毛，再去找竹棍，一起送给杂货商。'}
        elseif api.player.hasItem(uid, '竹棍', 1) then
            quest.setQuestDesp{uid=uid, '获得了竹棍，再去找牛毛，一起送给杂货商。'}
        end

        uidRemoteCall(uid, uid, getUID(),
        [[
            local playerUID, questUID = ...
            player.addTrigger(SYS_ON_GAINITEM, function(itemID, seqID)
                local has_cowHair    = player.hasItem(dbcom.getItemID('牛毛'), 0, 1)
                local has_bambooPole = player.hasItem(dbcom.getItemID('竹棍'), 0, 1)

                if has_cowHair and has_bambooPole then
                    player.postString('已经收集到牛毛和竹棍了，快回去找杂货商吧！')
                    uidRemoteCall(questUID, playerUID,
                    [=[
                        local playerUID = ...
                        if quest.setQuestState{uid=playerUID, from='quest_start_collection', state='quest_complete_collection'} then
                            quest.setQuestDesp{uid=playerUID, '已经收集到制作苍蝇拍所需要的竹棍和牛毛，把他们交给杂货商吧。'}
                        end
                    ]=])
                    return true
                end

                if has_cowHair then
                    player.postString('已经收集到牛毛了，快去猎杀钉耙猫获得竹棍吧！')
                    uidRemoteCall(questUID, playerUID,
                    [=[
                        local playerUID = ...
                        quest.setQuestDesp{uid=playerUID, '获得了牛毛，再去找竹棍，一起送给杂货商。'}
                    ]=])
                end

                if has_bambooPole then
                    player.postString('已经收集到竹棍了，快去猎杀牛获得牛毛吧！')
                    uidRemoteCall(questUID, playerUID,
                    [=[
                        local playerUID = ...
                        quest.setQuestDesp{uid=playerUID, '获得了竹棍，再去找牛毛，一起送给杂货商。'}
                    ]=])
                end
            end)
        ]])

        -- 牛毛 and 竹棍 are not in the monster drop table, legacy handed them out from
        -- QuestDiary/NQ_BASE/MonQuest/Nm_Cow.txt and Nm_kalgi.txt while the collection was
        -- running. without this the SYS_ON_GAINITEM trigger above never fires and the quest
        -- cannot finish. two independent drops, each tracked (and auto-removed) on its own so
        -- one finishing doesn't stop the other
        mondrop.addDropTrigger(uid,
        {
            {
                monster = '牛',
                counterMode = {threshold = 3, initial = 3, completed = 5},
                once    = true,
                give    = '牛毛',
                say     = '（这好像是牛毛。）',
            },
        })

        mondrop.addDropTrigger(uid,
        {
            {
                monster = '钉耙猫',
                counterMode = {threshold = 3, initial = 3, completed = 5},
                once    = true,
                give    = '竹棍',
                say     = '（这个好像是竹棍）',
            },
        })
    end,

    quest_complete_collection = function(uid, args)
        quest.setQuestDesp{uid=uid, '已经收集到制作苍蝇拍所需要的竹棍和牛毛，把它们交给杂货商吧。'}
        quest.setupNPCQuestBehavior('比奇县_0', '杂货商_1', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                -- @PARICHE_JABSANG_3, 牛毛 checked first
                [SYS_ENTER] = function(uid, args)
                    local hasHair = api.player.hasItem(uid, '牛毛', 1)
                    if not (hasHair and api.player.hasItem(uid, '竹棍', 1)) then
                        if not hasHair then
                            dialog.post(uid, questPath, '年轻人真是磨蹭啊！材料是从<t color="red">牛</t>身上弄到的<t color="red">牛毛</t>和从<t color="red">钉耙猫</t>那儿弄到的<t color="red">竹棍</t>。',
                            dialog.link(SYS_EXIT, '结束'))
                        else
                            dialog.post(uid, questPath, '好像已经找到了<t color="red">牛毛</t>，那么再去从<t color="red">钉耙猫</t>那儿弄到<t color="red">竹棍</t>再来吧！',
                            dialog.link(SYS_EXIT, '结束'))
                        end
                        api.quest.setState(questUID, {uid=uid, from='quest_complete_collection', state='quest_start_collection'})
                        return
                    end
                    if not api.quest.setState(questUID, {uid=uid, from='quest_complete_collection', state='quest_get_fly_swatter'}) then
                        return
                    end

                    dialog.post(uid, questPath, '哦！材料全部找到了啊！请稍等一下<t wrap="0">···</t>')
                    pause(500)

                    dialog.post(uid, questPath,
                    {
                        '哦！材料全部找到了啊！请稍等一下<t wrap="0">···</t>',
                        '给你！',
                    },
                    dialog.link(SYS_EXIT, '结束'))

                    api.player.removeItem(uid, '牛毛', 1)
                    api.player.removeItem(uid, '竹棍', 1)
                    api.player.addItem(uid, dbcom.getItemID('苍蝇拍'), 1)
                end,
            }
        ]])
    end,

    quest_get_fly_swatter = function(uid, args)
        quest.setQuestDesp{uid=uid, '把材料转给杂货商后，获得了苍蝇拍，把苍蝇拍给肉店金氏送去吧。'}
        quest.setupNPCQuestBehavior('比奇县_0', '金氏_1', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_ENTER] = function(uid, args)
                    if api.player.hasItem(uid, dbcom.getItemID('苍蝇拍'), 0, 1) then
                        if not api.quest.setState(questUID, {uid=uid, from='quest_get_fly_swatter', state=SYS_DONE}) then
                            return
                        end

                        dialog.post(uid, questPath,
                        {
                            '噢<t wrap="0">···</t>真是太感谢了，现在可以对付这些该死的苍蝇了！',
                            '这是一些对你帮助的奖励，请你不要客气。',
                        },
                        dialog.link(SYS_EXIT, '结束'))

                        api.player.removeItem(uid, dbcom.getItemID('苍蝇拍'), 0, 1)
                        api.player.   addItem(uid, dbcom.getItemID('蝉翼刀'), 1)
                    else
                        dialog.post(uid, questPath, '你给我带的苍蝇拍呢？',
                        dialog.link(SYS_EXIT, '结束'))
                    end
                end,
            }
        ]])
    end,
})

uidRemoteCall(quest.getNPCharUID('比奇县_0', '金氏_1'), getUID(), quest.getQuestName(), minQuestLevel,
[[
    local questUID, questName, minQuestLevel = ...
    local questPath = {SYS_EPQST, questName}
    local dialog = require('include.dialog')

    npchar.setQuestHandler(questName,
    {
        [SYS_CHECKACTIVE] = function(uid)
            if api.player.getLevel(uid) < minQuestLevel then
                return false
            end

            return api.quest.getState(questUID, {uid=uid, fsm=SYS_QSTFSM}) == nil
        end,

        [SYS_ENTER] = function(uid, args)
            dialog.post(uid, questPath,
            {
                '哎！这些该死的苍蝇，害得我没法儿做生意。要去重新买一个苍蝇拍吧，偏偏这个时候苍蝇拍材料没有了，啧<t wrap="0">···</t>',
                '啊！正好，你去杂货商那儿帮他找些苍蝇拍的材料，然后把做好的苍蝇拍带过来行吗？',
            },
            {
                dialog.link('npc_accept', '您是说去杂货店吗？我去一趟吧！'),
                dialog.link('npc_refuse', '我有点忙<t wrap="0">···</t>'),
            })
        end,

        npc_accept = function(uid, args)
            dialog.post(uid, questPath, '那就拜托你了！杂货店就是在右边能看到的那个地方。准确位置是<t color="red">450，413</t>。',
            dialog.link(SYS_EXIT, '结束'))

            api.quest.setState(questUID, {uid=uid, from=SYS_LUANIL, state=SYS_ENTER})
        end,

        npc_refuse = function(uid, args)
            dialog.post(uid, questPath, '啊，这样啊<t wrap="0">···</t>一小会儿就行的<t wrap="0">···</t>唉，真是没辙了！',
            dialog.link(SYS_EXIT, '结束'))
        end,
    })
]])

-- 牛毛 and 竹棍 drops are installed above, inline in quest_start_collection, via
-- mondrop.addDropTrigger; legacy handed them out from QuestDiary/NQ_BASE/MonQuest/Nm_Cow.txt
-- and Nm_kalgi.txt
