local dialog = require('include.dialog')

-- converted from Envir/Market_Def/09HorseMarket_Encore-9.txt
--
-- 世山 sells one 名品白马 and buys a 褐色马 or 白马 back. horses are player state,
-- not inventory items; checks, payment and the horse change run in one player-side
-- call so closing the conversation can not leave a half-finished exchange.
--
-- unlike the other horse markets this one has no red-name refusal in the legacy
-- script, so red-name players are allowed to talk and trade here.

local HORSE_BROWN = 1
local HORSE_WHITE = 2

local ENTRY_GOLD = 10000000
local BUY_LEVEL = 40
local BUY_PRICE = 20000000
local BUY_HORSE = HORSE_WHITE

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
        post(uid, '想骑白马需要等级是40以上<t wrap="0">···</t>等练到40级再来吧<t wrap="0">···</t>')
    elseif result == 'no_money' then
        post(uid, '白马的价格是2000万金币<t wrap="0">···</t>你连钱也没有就想购买白马吗？')
    elseif result == 'has_horse' then
        post(uid, '你已经有了马<t wrap="0">···</t>我不能把这个<t color="red">名品</t>白马给已有马的人<t wrap="0">···</t>')
    elseif result == 'complete' then
        post(uid, '名品白马在这里<t wrap="0">···</t>虽然贵，不过这个<t color="red">名品</t>白马是物有所值<t wrap="0">···</t>')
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

npchar.setEventHandler
{
    [SYS_ALLOWREDNAME] = true,
    [SYS_ENTER] = function(uid)
        if npchar.uidQueryGold(uid) < ENTRY_GOLD then
            post(uid, '我跟穷人不说话！')
            return
        end
        dialog.post(uid, '我对贵重物品没兴趣<t wrap="0">···</t>要看我带着的物品吗？',
        {
            dialog.link('npc_buy_horse', '购入', {suffix = ' <t color="red">名品</t>白马（2000万金币，需要等级40）'}),
            dialog.link('npc_sell_horse', '卖所拥有的马。'),
            dialog.link(SYS_EXIT, '结束'),
        })
    end,
    npc_buy_horse = buyHorse,
    npc_sell_horse = sellHorse,
}
