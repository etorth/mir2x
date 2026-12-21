-- These merchants call BackGround/bichun.txt @BackLog_BC_M1 in the original scripts.
local merchantList =
{
    '金氏_1',
    '肉店老板_1',
    '阿康_1',
    '老张_1',
    '怡美_1',
    '慧媛_1',
    '药店老板_1',
    '恩英_1',
    '药剂师_1',
    '杂货商_1',
    '世玉_1',
    '酒娘_1',
    '太俊_1',
}

quest.setQuestFSMTable(
{
    -- [258]
    [SYS_DONE] = function(uid)
        quest.setQuestDesp{uid=uid, '将苏百花所在的地方告诉洪气霖，他送你制魔宝玉以表谢意。'}
    end,

    [SYS_ENTER] = function(uid, args)
        for _, merchant in ipairs(merchantList) do
            quest.setupNPCQuestBehavior('比奇县_0', merchant, uid,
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
                        dialog.post(uid, questPath, '对不起，本店不接受这种证书。',
                        dialog.link('npc_ask', '为什么？'))
                    end,

                    npc_ask = function(uid, args)
                        dialog.post(uid, questPath,
                        '看来你不了解给你证书的人。' ..
                        '洪气霖一生坎坷，他家经营的店铺原本在比奇县一带很有名望，但自从他们家的货船失事以后，他们家族就没落了。' ..
                        '虽然我知道洪家的处境很艰难，但我们也不能因此而蒙受损失啊，所以我们不能接受这种证书。',
                        dialog.link('npc_who_accept', '那这证书怎么办？'))
                    end,

                    npc_who_accept = function(uid, args)
                        dialog.post(uid, questPath, '嗯<t wrap="0">···</t>首饰店所蒙受的损失少一点，说不定他们会接受。',
                        dialog.link(SYS_EXIT, '结束'))

                        api.quest.setState(questUID, {uid=uid, from=SYS_ENTER, state='quest_ask_jewelry'})
                    end,
                }
            ]])
        end
    end,

    quest_ask_jewelry = function(uid, args)
        quest.setQuestDesp{uid=uid, '听比奇商人的话，去找首饰店恩实。'}
        quest.setupNPCQuestBehavior('比奇县_0', '恩实_1', uid,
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
                    if not api.player.hasItem(uid, '气霖证书', 1) then
                        dialog.post(uid, questPath, '没有带着气霖证书来啊！我也是很忙的人，请不要和我开玩笑。',
                        dialog.link(SYS_EXIT, '结束'))
                        return
                    end
                    dialog.post(uid, questPath,
                    {
                        '嗯<t wrap="0">···</t>这个是洪气霖那个人的证书啊！对不起，我们也不能收下这证书！',
                        '那么你知道关于洪气霖这个人的事儿吗？' ..
                        '真是越想越觉得蹊跷！' ..
                        '抛弃好好的家，过着四处流浪的生活。' ..
                        '好不容易遇到知己，结为百年好合<t wrap="0">···</t>但是因为这家伙却因为家乡闹土匪和妻子分开了。' ..
                        '两个人分手的时候约定在比奇省这儿见面，于是就遵照约定这样一直在这儿等下去<t wrap="0">···</t>啧啧<t wrap="0">···</t>',
                    },
                    dialog.link('npc_ask_more', '那么还知道关于这个人其他的什么事儿吗？'))
                end,

                npc_ask_more = function(uid, args)
                    dialog.post(uid, questPath,
                    '这个<t wrap="0">···</t>我知道的就只有这些了。' ..
                    '唉<t wrap="0">···</t>人世艰辛啊！' ..
                    '前不久我们店里也来过一个失魂落魄的女子，据说她在逃难时失去了丈夫要靠自己来混口饭吃。' ..
                    '那个人好像有什么难言之隐，一直少言寡语。' ..
                    '我们商店因为人手够，所以介绍她去棉布店工作了。' ..
                    '不过依我看那个女子好像和洪气霖是从一个地方来的！',
                    dialog.link(SYS_EXIT, '结束'))

                    api.quest.setState(questUID, {uid=uid, from='quest_ask_jewelry', state='quest_ask_wife'})
                end,
            }
        ]])
    end,

    quest_ask_wife = function(uid, args)
        quest.setQuestDesp{uid=uid, '从恩实那里听到了苏百花的故事，去找服饰店苏百花。'}
        quest.setupNPCQuestBehavior('比奇县_0', '洪气霖_1', uid,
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
                    dialog.post(uid, questPath, '听说棉布店有一个女子和我是同乡？难道<t wrap="0">···</t>不会的，这是不可能的！',
                    dialog.link(SYS_EXIT, '退出'))
                end,
            }
        ]])

        quest.setupNPCQuestBehavior('比奇县_0', '苏百花_1', uid,
        [[
            return getUID(), quest.getQuestName()
        ]],
        [[
            local questUID, questName = ...
            local questPath = {SYS_EPUID, questName}
            local dialog = require('include.dialog')

            local function exchangeCertificate(uid, message)
                if not api.player.removeItem(uid, '气霖证书', 1) then
                    dialog.post(uid, questPath, '来找我有什么事儿吗？',
                    dialog.link(SYS_EXIT, '结束'))
                    return
                end
                if not api.quest.setState(questUID, {uid=uid, from='quest_ask_wife', state='quest_ask_husband'}) then
                    api.player.addItem(uid, '气霖证书', 1)
                    return
                end
                api.player.addItem(uid, '玉指环', 1)
                dialog.post(uid, questPath, message,
                dialog.link(SYS_EXIT, '结束'))
            end

            return
            {
                [SYS_ENTER] = function(uid, args)
                    if not api.player.hasItem(uid, '气霖证书', 1) then
                        dialog.post(uid, questPath, '来找我有什么事儿吗？',
                        dialog.link(SYS_EXIT, '结束'))
                        return
                    end
                    dialog.post(uid, questPath, '来找我有什么事儿吗？哦？这证书的字体？！',
                    dialog.link('npc_ask', '您见过的字体吗？'))
                end,

                npc_ask = function(uid, args)
                    dialog.post(uid, questPath, '这和我丈夫的字体一模一样啊！拜托了，请你告诉我，这证书从哪得来的呢？',
                    dialog.link('npc_where_from', '酒店附近的一个叫做洪气霖的人那儿得来的<t wrap="0">···</t>'))
                end,

                npc_where_from = function(uid, args)
                    dialog.post(uid, questPath,
                    {
                        '你说那个人姓洪名奇莲？啊<t wrap="0">···</t>他还活着啊！自从流离失散之后，虽然觉得很难活下去<t wrap="0">···</t>但一直认为只要还活着的话总会有一天能见上一面的，所以一直在这儿苦苦等候<t wrap="0">···</t>终于没有白等啊！',
                        '拜托侠客您一件事！请您把这个玉指环拿给他，告诉他苏白花还活着！并告诉他如果他依然还爱我的话，就让他来这里接我吧！',
                    },
                    {
                        dialog.link('npc_ask_why_not_go_directly', '为什么不直接去找他呢？'),
                        dialog.link('npc_accept_ring', '好的！'),
                    })
                end,

                npc_ask_why_not_go_directly = function(uid, args)
                    exchangeCertificate(uid, '只能这样啊！万一他已经有了别的妻子，我就会妨碍他们的！所以请你替我去打听一下他的心意啊！')
                end,

                npc_accept_ring = function(uid, args)
                    exchangeCertificate(uid, '真的太感谢了！')
                end,
            }
        ]])
    end,

    quest_ask_husband = function(uid, args)
        quest.setQuestDesp{uid=uid, '与苏百花进行谈话，看来洪气霖找的人就是她了，快去告诉洪气霖。'}
        quest.setupNPCQuestBehavior('比奇县_0', '洪气霖_1', uid,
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
                    if api.player.hasItem(uid, dbcom.getItemID('玉指环'), 0, 1) then
                        dialog.post(uid, questPath, '天啊！这个玉指环不是我作为定情信物送给妻子的吗？请快快告诉我，你是从哪儿得到这个指环的？',
                        dialog.link('npc_where_it_is_from', '是从棉布店的苏白花夫人那得到的！'))
                    else
                        dialog.post(uid, questPath, '那个在棉布店工作的女子好像就是我妻子啊！哦<t wrap="0">···</t>难道没有什么要转交给我的东西吗？',
                        dialog.link(SYS_EXIT, '退出'))
                    end
                end,

                npc_where_it_is_from = function(uid, args)
                    dialog.post(uid, questPath, '白花<t wrap="0">···</t>！也就是说白花她现在还活着！！！',
                    dialog.link('npc_ask_for_ring', '是啊！夫人让我拿这个指环给你看，如果你还没有变心的话就让你去找她！'))
                end,

                npc_ask_for_ring = function(uid, args)
                    dialog.post(uid, questPath,
                    {
                        '曾经的海誓山盟怎么能变<t wrap="0">···</t>真不知该如何表达我内心对您的感激之情了！',
                        '啊，可是这个指环您要怎么办呢？这可是我和她的定情信物啊！能还给我吗？',
                    },
                    dialog.link('npc_give_ring', '当然！'))
                end,

                npc_give_ring = function(uid, args)
                    if api.quest.getState(questUID, {uid=uid}) ~= 'quest_ask_husband' then
                        return
                    end

                    if not api.player.removeItem(uid, '玉指环', 1) then
                        dialog.post(uid, questPath, '没有带着玉指环吗？请把指环带来还给我吧。',
                        dialog.link(SYS_EXIT, '结束'))
                        return
                    end

                    if not api.quest.setState(questUID, {uid=uid, from='quest_ask_husband', state=SYS_DONE}) then
                        api.player.addItem(uid, '玉指环', 1)
                        return
                    end

                    dialog.post(uid, questPath,
                    {
                        '真是太感谢了！啊，收下这个吧！这本来是我们家族的传家之宝，但现在已经家门零落还要这传家宝又有什么用呢？别谦让，请收下吧！',
                        '我收拾一下马上就去！',
                    },
                    dialog.link(SYS_EXIT, '结束'))

                    api.player.addItem(uid, dbcom.getItemID('制魔宝玉'), 1)
                end,
            }
        ]])

        quest.setupNPCQuestBehavior('比奇县_0', '苏百花_1', uid,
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
                    dialog.post(uid, questPath, '那么请你一定要把我给你的这个玉指环带给他看，并探查一下他的心意，多多拜托您了！',
                    dialog.link(SYS_EXIT, '退出'))
                end,
            }
        ]])
    end,
})

for _, merchant in ipairs(merchantList) do
    uidRemoteCall(quest.getNPCharUID('比奇县_0', merchant), getUID(), quest.getQuestName(),
    [[
        local questUID, questName = ...
        npchar.setQuestHandler(questName,
        {
            [SYS_CHECKACTIVE] = function(uid)
                if api.player.getLevel(uid) < 5
                    or api.player.getQuestState(uid, '乞丐任务') ~= SYS_DONE
                    or not api.player.dbHasFlag(uid, 'done_quest_乞丐任务_pay_on_behalf')
                    or not api.player.hasItem(uid, '气霖证书', 1) then
                    return false
                end

                return api.quest.getState(questUID, {uid=uid, fsm=SYS_QSTFSM}) == nil
            end,

            [SYS_ENTER] = function(uid, args)
                api.quest.setState(questUID, {uid=uid, from=SYS_LUANIL, state=SYS_ENTER, exitargs=table.pack(getUID(), uid, questName), exitfunc=
                [=[
                    local npcUID, playerUID, questName = ...
                    quest.runNPCEventHandler(npcUID, playerUID, {SYS_EPUID, questName}, SYS_ENTER)
                ]=]})
            end,
        })
    ]])
end
