-- converted from Envir/QuestDiary/MU_taoist/ilgang.txt
-- with its two kill hooks, MonQuest/ilgang1.txt and MonQuest/ilgang2.txt
--
-- 清明子 sends you into 试练场_1_012 with one 半兽战士 and three 半兽人 and five minutes on the
-- clock. the 战士 is the whole test: killing it passes and puts you straight back outside. the
-- 半兽人 are only pressure, and killing one brings two more, so working through them is a trap
--
-- 1_012 has no NPC standing in it, unlike the warrior ground, so there is nobody to report to
-- and the kill itself is what ends the trial
--
-- legacy turned a second taoist away with 有人在接受测试，请等一下 because every one of them
-- shared the single map. each attempt loads its own copy here, so nobody qualified is refused

_G.minQuestLevel = 8

_G.magicName  = '精神力战法'
_G.teacherMap = '本馆_1_002'
_G.teacherNPC = '清明子_1'

-- MonGen 半兽战士61 1 1 / MonGen 半兽人61 3 1, both at Param1..3 = 1_012 9 12
_G.trialMap     = '试练场_1_012'
_G.trialX       = 9
_G.trialY       = 12
_G.trialMinutes = 5

-- TimeRecall 5 dumps you here, and so does the mapmove in ilgang1
_G.exitMap = '本馆_1_002'
_G.exitX   = 12
_G.exitY   = 11

-- hand the map copy back and stop the clock, in either order of finishing
local function closeTrial(uid)
    local timer = quest.getQuestRuntimeVar(uid, 'trialTimer')
    if timer then
        quest.setQuestRuntimeVar(uid, 'trialTimer', nil)
        closeThread(timer)
    end

    local mapUID = quest.getQuestRuntimeVar(uid, 'trialMapUID')
    if mapUID then
        quest.setQuestRuntimeVar(uid, 'trialMapUID', nil)
        quest.closeInstanceMap(mapUID, exitMap, exitX, exitY)
    end
end

-- ilgang1: the 半兽战士 is the test
-- ilgang2: a dead 半兽人 brings two more, and says so
quest.addQuestTrigger(SYS_ON_KILL, function(uid, monsterUID)
    if quest.dbGetQuestState(uid) ~= 'quest_in_trial' then
        return
    end

    local mapUID = quest.getQuestRuntimeVar(uid, 'trialMapUID')
    -- ilgang1/2 are registered on 1_012 only. a monster takes no remote call, the killer stands where it fell
    if not mapUID or uidRemoteCall(uid, [[ return player.getMapUID() ]]) ~= mapUID then
        return
    end

    if uidf.isMonster(monsterUID, '半兽战士') then
        -- switch first, the line only goes with a pass that happened, not with one the clock beat
        if quest.setQuestState{uid = uid, from = 'quest_in_trial', state = 'quest_trial_passed'} then
            api.player.postString(uid, '（噢，终于通过了学习精神力战法的测试<t wrap="0">···</t>）')
        end

    elseif uidf.isMonster(monsterUID, '半兽人') then
        api.player.postString(uid, '（这么大的事情。半兽人没有了，还要再出现的<t wrap="0">···</t>）')
        uidRemoteCall(mapUID, trialX, trialY,
        [[
            local x, y = ...
            for _ = 1, 2 do
                servermap.addMonster('半兽人', x, y, false)
            end
        ]])
    end
end)

-- logging out or dying in there ends the attempt, the map copy goes with it
local function abandonTrial(uid)
    quest.setQuestState{uid = uid, from = 'quest_in_trial', state = 'quest_ready'}
end

-- and coming back finds no copy to come back to, a restart took it with it
quest.addQuestTrigger(SYS_ON_ONLINE, abandonTrial)
quest.addQuestTrigger(SYS_ON_OFFLINE, abandonTrial)
quest.addQuestTrigger(SYS_ON_DIE, abandonTrial)

-- 清明子 standing outside, before the first attempt and between later ones
--
-- the retry line is his own, from the [500] branch of @mugong_ilgang: he tells you what you got
-- wrong before offering the trip again
local function setupTeacher(uid, retry)
    quest.setupNPCQuestBehavior(teacherMap, teacherNPC, uid,
    string.format([[ return getUID(), quest.getQuestName(), %s ]], tostring(retry)),
    [[
        local questUID, questName, retry = ...
        local questPath = {SYS_EPUID, questName}
        local dialog = require('include.dialog')

        local function postTrialOffer(uid)
            if retry then
                dialog.post(uid, questPath,
                {
                    '不是不管三七二十一就舞剑。<t color="red">先走心剑紧随其后。</t>保持心如止水，冷静对敌。',
                    '想重新接受修炼吗？',
                },
                {
                    dialog.link('npc_enter_trial', '好的，再拜托你一次。'),
                    dialog.link('npc_not_yet', '准备好了，再来！'),
                })
            else
                dialog.post(uid, questPath, '那么将我移动到<t color="red">修炼场</t>。有可能要辛苦些，请做好准备！',
                {
                    dialog.link('npc_enter_trial', '移动'),
                    dialog.link('npc_explain', '修炼场里要做什么？'),
                    dialog.link('npc_not_yet', '准备好了，再来！'),
                })
            end
        end

        return
        {
            [SYS_LABEL] = retry and '再去修炼场' or '去修炼场',
            [SYS_ENTER] = postTrialOffer,

            npc_explain = function(uid, value)
                dialog.post(uid, questPath, '如果想掌握精神力战法，请在一定的时间之内将训练场里的怪兽都处理了即可。',
                {
                    dialog.link('npc_enter_trial', '好的，拜托了！'),
                    dialog.link('npc_not_yet', '准备好了，再来！'),
                })
            end,

            npc_not_yet = function(uid, value)
                dialog.post(uid, questPath, '药准备多些好，那么快点去吧！',
                dialog.link(SYS_EXIT, '结束'))
            end,

            -- installed by SYS_ENTER and by quest_ready
            npc_enter_trial = function(uid, value)
                api.quest.setState(questUID, {uid = uid, from = {SYS_ENTER, 'quest_ready'}, state = 'quest_enter_trial'})
            end,
        }
    ]])
end

quest.setQuestFSMTable(
{
    -- he has agreed to teach you, you are standing next to him
    [SYS_ENTER] = function(uid, args)
        quest.setQuestDesp{uid=uid, '清明子答应指点你精神力战法，跟他说一声就可以进修炼场。'}
        setupTeacher(uid, false)
    end,

    -- came back out without passing, he offers another go and tells you why you failed
    quest_ready = function(uid, args)
        closeTrial(uid)
        quest.setQuestDesp{uid=uid, '修炼场的考验还没通过，再去找本馆的清明子。'}
        setupTeacher(uid, true)
    end,

    -- checkhum/Monclear/MonGen/TimeRecall/map, all of @mugong_ilgang_next4_2 onwards
    quest_enter_trial = function(uid, args)
        local mapUID = quest.loadInstanceMap(trialMap)
        if not mapUID then
            api.player.postString(uid, '修炼场现在进不去，过一会儿再来吧。')
            quest.setQuestState{uid = uid, state = 'quest_ready'}
            return
        end

        uidRemoteCall(mapUID, trialX, trialY,
        [[
            local x, y = ...
            servermap.addMonster('半兽战士', x, y, false)
            for _ = 1, 3 do
                servermap.addMonster('半兽人', x, y, false)
            end
        ]])

        quest.setQuestRuntimeVar(uid, 'trialMapUID', mapUID)

        -- TimeRecall 5, the trial is over whether or not the 战士 is down
        quest.setQuestRuntimeVar(uid, 'trialTimer', quest.runQuestThread(function()
            pause(trialMinutes * 60 * 1000)
            if quest.setQuestState{uid = uid, from = 'quest_in_trial', state = 'quest_ready'} then
                api.player.postString(uid, '时间到了，你被送出了修炼场。')
            end
        end))

        api.player.spaceMove(uid, mapUID, trialX, trialY)
        quest.setQuestState{uid = uid, state = 'quest_in_trial'}
    end,

    quest_in_trial = function(uid, args)
        quest.setQuestDesp{uid=uid, '在修炼场里，%d 分钟内打倒半兽战士。半兽人杀了还会再来，别在它们身上耗时间。', trialMinutes}
    end,

    -- [501], and out through the same exit ilgang1 used
    quest_trial_passed = function(uid, args)
        closeTrial(uid)
        quest.setQuestDesp{uid=uid, '通过了修炼场的考验，回去找清明子领精神力战法秘籍。'}

        quest.setupNPCQuestBehavior(teacherMap, teacherNPC, uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            return
            {
                [SYS_LABEL] = '领精神力战法秘籍',
                [SYS_ENTER] = function(uid, value)
                    dialog.post(uid, questPath,
                    {
                        '知道你可以成功。',
                        '辛苦了，<t color="red">现在可以看到一点剑路了吗？</t>',
                        '',
                        '这个是精神力战法要点解释的<t color="red">秘籍</t>，请拿走看看。你已经具有了基本素质，只要掌握要点，充分地可以学习精神力战法。',
                        '这里有些金币和东西，用在需要的地方。',
                    },
                    dialog.link('npc_take_book', '谢谢！', {close = true}))
                end,

                npc_take_book = function(uid, value)
                    if not api.quest.setState(questUID, {uid = uid, from = 'quest_trial_passed', state = SYS_DONE}) then
                        return
                    end

                    api.player.addItem(uid, '精神力战法（秘籍）', 1)
                    api.player.addItem(uid, '灵魂铁手镯', 1)
                    api.player.deliverGold(uid, 9000)
                end,
            }
        ]])
    end,
})

-- @mugong_ilgang, the entry he offers to anyone who has not started
uidRemoteCall(quest.getNPCharUID(teacherMap, teacherNPC), getUID(), quest.getQuestName(), minQuestLevel, magicName,
[[
    local questUID, questName, minQuestLevel, magicName = ...
    local questPath = {SYS_EPQST, questName}
    local dialog = require('include.dialog')

    -- he opens with this whether or not you qualify
    local pitch = [=[精神力战法是剑术造诣很深的某个先辈故人创造的<t color="red">为了道士的剑法</t>。道士们终究是比战士们力量弱，如果不学习精神力战法，放弃<t color="red">直接进攻</t>还是好些。]=]

    npchar.setQuestHandler(questName,
    {
        [SYS_LABEL] = '修炼精神力战法',

        -- legacy left @mugong_ilgang clickable forever and answered out of the flags, so this
        -- stays up before the quest and after it. while it runs the EPUID behavior installed by
        -- the FSM hides this entry, npchar drops an EPQST entry whose quest has one
        [SYS_CHECKACTIVE] = function(uid)
            if not api.player.hasJob(uid, '道士') then
                return false
            end

            local state = api.quest.getState(questUID, {uid = uid})
            return (state == nil) or (state == SYS_DONE)
        end,

        [SYS_ENTER] = function(uid, value)
            -- [716], he remembers handing the book over
            if api.quest.getState(questUID, {uid = uid}) == SYS_DONE then
                dialog.post(uid, questPath, string.format('你不是已经收到<t color="red">%s秘籍</t>吗？', magicName),
                dialog.link(SYS_EXIT, '结束'))
                return
            end

            -- 该武功不是其它职业的人们可以掌握的简单武功呀
            if not api.player.hasJob(uid, '道士') then
                dialog.post(uid, questPath, '该武功不是其它职业的人们可以掌握的简单武功呀。只有<t color="red">道士</t>才可以掌握。',
                dialog.link(SYS_EXIT, '结束'))
                return
            end

            -- checkmagic 精神力战法, he can see it in your eyes
            if api.player.hasMagic(uid, magicName) then
                dialog.post(uid, questPath, string.format('看你的眼光很锐利，好象正在修炼<t color="red">%s</t>。', magicName),
                dialog.link(SYS_EXIT, '结束'))
                return
            end

            if api.player.getLevel(uid) < minQuestLevel then
                dialog.post(uid, questPath,
                {
                    pitch,
                    '',
                    '嗯<t wrap="0">···</t>但是你好像还没有达到修炼精神力战法的水平。在修炼一下准备好了，再来！',
                },
                dialog.link(SYS_EXIT, '结束'))
                return
            end

            dialog.post(uid, questPath,
            {
                pitch,
                '',
                '现在你已经到了该修炼精神力战法的时候，我教你修炼。和修炼其它的魔法不一样，现在是修炼剑法，所以修炼方法和战士的修炼方法没有什么不同的。',
                '怎么样？接受修炼吗？',
            },
            {
                dialog.link('npc_accept', '好的，拜托了！'),
                dialog.link('npc_explain', '修炼场里要做什么？'),
                dialog.link('npc_not_yet', '准备好之后，再来！'),
            })
        end,

        -- @mugong_ilgang_explain
        npc_explain = function(uid, value)
            dialog.post(uid, questPath, '如果想掌握精神力战法，请在一定的时间之内将训练场里的怪兽都处理了即可。',
            {
                dialog.link('npc_accept', '好的，拜托了！'),
                dialog.link('npc_not_yet', '准备好之后，再来！'),
            })
        end,

        -- @mugong_ilgang_next5
        npc_not_yet = function(uid, value)
            dialog.post(uid, questPath, '药准备多些好，那么快点去吧！',
            dialog.link(SYS_EXIT, '结束'))
        end,

        -- @mugong_ilgang_next4_1, SET [500]
        npc_accept = function(uid, value)
            dialog.post(uid, questPath, '那么将我移动到<t color="red">修炼场</t>。有可能要辛苦些，请做好准备！',
            dialog.link(SYS_EXIT, '知道了'))

            api.quest.setState(questUID, {uid = uid, from = SYS_LUANIL, state = SYS_ENTER})
        end,
    })
]])
