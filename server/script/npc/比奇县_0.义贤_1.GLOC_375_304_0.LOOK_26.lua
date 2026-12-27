local dialog = require('include.dialog')

-- converted from Envir/Market_Def/09HorseMarket_Bichon-0.txt
--
-- horses are player state, not inventory items: 义贤 sells one 褐色马 and buys a
-- 褐色马 or 白马 back. checks, payment and the horse change run in one player-side
-- call so closing the conversation can not leave a half-finished exchange.
--
-- the horse shop also tells the 被盗灵魂任务 story: the legacy [203] story flag is
-- kept as a player db flag so the menu stage and the first conversation survive
-- logouts. The quest state itself remains owned by 被盗灵魂任务.lua.

local HORSE_BROWN = 1
local HORSE_WHITE = 2

local BUY_LEVEL = 15
local BUY_PRICE = 500000
local BUY_HORSE = HORSE_BROWN

local SELL_BROWN_REWARD = 250000
local SELL_WHITE_REWARD = 10000000
local SELL_BROWN_CAP = 99749999
local SELL_WHITE_CAP = 89999999

local function post(uid, text)
    dialog.post(uid, text, dialog.link(SYS_EXIT, '结束'))
end

local function buyHorse(uid)
    local result = uidRemoteCall(uid, BUY_LEVEL, BUY_PRICE, BUY_HORSE,
    [[
        local requiredLevel, price, horse = ...
        if player.getLevel() < requiredLevel then
            return 'level'
        end
        if player.getGold() < price then
            return 'no_money'
        end
        if player.getHorse() ~= 0 then
            return 'has_horse'
        end
        if not player.removeGold(price) then
            return 'no_money'
        end
        player.setHorse(horse)
        return 'complete'
    ]])

    if result == 'level' then
        post(uid, '我不能把这么宝贵的马卖给你。你再修炼一段时间等练到15级再来吧。')
    elseif result == 'no_money' then
        post(uid, '你的钱不够，准备好钱以后再来吧。')
    elseif result == 'has_horse' then
        post(uid, '你不是有马嘛，为什么还要买？')
    elseif result == 'complete' then
        post(uid, '好好骑吧。')
    end
end

local function sellHorse(uid)
    local goldID = dbcom.getItemID('金币')
    local sold = uidRemoteCall(uid, goldID,
    HORSE_BROWN, SELL_BROWN_REWARD, SELL_BROWN_CAP,
    HORSE_WHITE, SELL_WHITE_REWARD, SELL_WHITE_CAP,
    [[
        local goldID, horse1, reward1, cap1, horse2, reward2, cap2 = ...
        local horse = player.getHorse()
        if horse == horse1 and not player.onHorse() and player.getGold() < cap1 then
            player.addItem(goldID, reward1)
            player.setHorse(0)
            return true
        end
        if horse == horse2 and not player.onHorse() and player.getGold() < cap2 then
            player.addItem(goldID, reward2)
            player.setHorse(0)
            return true
        end
        return false
    ]])

    if sold then
        post(uid, '我所拥有的马已经卖出去了。')
    else
        post(uid, '你已骑着马的情况下我不能卖给你<t wrap="0">···</t>你在确认一下你的马吧<t wrap="0">···</t>')
    end
end

local function postMain0(uid)
    dialog.post(uid, '欢迎光临比奇马厩。马是高价产品，请慎重选择。',
    {
        dialog.link('npc_buy_horse', '购买 褐色马（50万金币，需要等级15）'),
        dialog.link('npc_sell_horse', '卖所拥有的马。'),
        dialog.link(SYS_EXIT, '结束'),
    })
end

local function enter(uid)
    postMain0(uid)
end

local function guard(callback)
    return dialog.guardRedName(callback, '跟你这种人我无话可说。', '结束')
end

npchar.setEventHandler
{
    [SYS_ALLOWREDNAME] = true,
    [SYS_ENTER] = guard(enter),
    npc_buy_horse = guard(buyHorse),
    npc_sell_horse = guard(sellHorse),
}
