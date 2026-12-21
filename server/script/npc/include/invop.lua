local dialog = require('include.dialog')
local invop = {}

function invop.uidStartTrade(uid, queryTag, commitTag, typeList)
    npchar.uidPostStartInvOp(uid, INVOP_TRADE, queryTag, commitTag, typeList)
end

function invop.uidStartSecure(uid, queryTag, commitTag, typeList)
    npchar.uidPostStartInvOp(uid, INVOP_SECURE, queryTag, commitTag, typeList)
end

function invop.uidStartRepair(uid, queryTag, commitTag, typeList)
    npchar.uidPostStartInvOp(uid, INVOP_REPAIR, queryTag, commitTag, typeList)
end

function invop.postTradePrice(uid, itemID, seqID, price)
    npchar.uidPostInvOpCost(uid, INVOP_TRADE, itemID, seqID, price)
end

function invop.postSecureCost(uid, itemID, seqID, cost)
    npchar.uidPostInvOpCost(uid, INVOP_SECURE, itemID, seqID, cost)
end

function invop.postRepairCost(uid, itemID, seqID, cost)
    npchar.uidPostInvOpCost(uid, INVOP_REPAIR, itemID, seqID, cost)
end

-- security masks what the player types, for passwords
function invop.postStartInput(uid, title, commitTag, security)
    assertType(security, 'boolean')
    npchar.uidPostStartInput(uid, title, commitTag, security)
end

function invop.parseItemString(itemString)
    local itemID, seqID = string.match(itemString, '^(%d+):(%d+)$')
    return tonumber(itemID, 10), tonumber(seqID, 10)
end

-- Some legacy categories share a broader mir2x inventory type (notably "道具").
function invop.itemNameFilter(names)
    local accepted = {}
    for _, name in ipairs(names) do
        if not dbcom.getItemID(name) then
            fatalPrintf('Unknown trade item: %s', name)
        end
        accepted[name] = true
    end
    return function(itemID)
        return accepted[dbcom.getItemName(itemID)] == true
    end
end

-- 修理     : restores the current durability, may permanently lose part of the max durability
-- 特殊修理 : restores the current durability without wearing the item out, costs more
--
-- an NPC which offers repair only needs to forward its own invop args here:
--
--     ["npc_goto_query_repair" ] = function(uid, value) invop.postQueryRepair (uid, value, "npc_goto_query_repair", "npc_goto_commit_repair", {'武器'}) end,
--     ["npc_goto_commit_repair"] = function(uid, value) invop.postCommitRepair(uid, value, "npc_goto_query_repair", "npc_goto_commit_repair", {'武器'}) end,
--
-- the args are needed because these handlers post xml, which rolls the xml layout seqID the tags
-- client holds are encoded with, so the tags have to be issued again before client clicks any further

local repairGoldPerDuration = 30

-- returns nil when the item can not or needs not to be repaired
-- otherwise returns the price and the current/max durability

local function repairCost(uid, itemID, seqID, special)
    local duration = npchar.uidQueryItemDuration(uid, itemID, seqID)
    if duration == nil then
        return nil
    end

    local curr, max = duration[1], duration[2]
    if curr >= max then
        return nil
    end

    local cost = (max - curr) * repairGoldPerDuration
    if special then
        cost = cost * 3
    end

    return cost, curr, max
end

local function queryRepair(uid, value, queryTag, commitTag, typeList, special)
    local itemID, seqID = invop.parseItemString(value)
    local cost, curr, max = repairCost(uid, itemID, seqID, special)

    if cost == nil then
        dialog.post(uid, string.format('你的%s还很结实，不需要修理。', dbcom.getItemName(itemID)),
        dialog.link(SYS_ENTER, '前一步'))
    else
        dialog.post(uid, string.format('你的%s持久为%d/%d，%s费用是%d金币。', dbcom.getItemName(itemID), curr, max, special and '特殊修理' or '修理', cost),
        dialog.link(SYS_ENTER, '前一步'))

        invop.postRepairCost(uid, itemID, seqID, cost)
    end

    invop.uidStartRepair(uid, queryTag, commitTag, typeList)
end

local function commitRepair(uid, value, queryTag, commitTag, typeList, special, sayDone, backLabel)
    local itemID, seqID = invop.parseItemString(value)
    local cost = repairCost(uid, itemID, seqID, special)

    if cost == nil then
        dialog.post(uid, string.format('你的%s不需要修理。', dbcom.getItemName(itemID)),
        dialog.link(SYS_ENTER, '前一步'))

    elseif npchar.uidQueryGold(uid) < cost then
        dialog.post(uid, string.format('修理%s需要%d金币，你带的钱不够。', dbcom.getItemName(itemID), cost),
        dialog.link(SYS_ENTER, '前一步'))

    elseif not api.player.removeGold(uid, cost) then
        -- can not pay for it, don't repair

    elseif not npchar.uidRepairItem(uid, itemID, seqID, special) then
        npchar.uidGrantGold(uid, cost)

    else
        -- sayDone is the shopkeeper's own line, legacy @NPC_Repair_Complete. it goes above the
        -- receipt so the NPC speaks first
        local text = {}
        if sayDone then
            table.insert(text, sayDone)
        end
        table.insert(text, string.format('你的%s已经修理完毕，花费%d金币。', dbcom.getItemName(itemID), cost))

        if backLabel == false then
            table.insert(text, '')
            dialog.post(uid, text)
        else
            dialog.post(uid, text,
            dialog.link(SYS_ENTER, backLabel or '前一步'))
        end
    end

    invop.uidStartRepair(uid, queryTag, commitTag, typeList)
end

function invop.postQueryRepair(uid, value, queryTag, commitTag, typeList)
    queryRepair(uid, value, queryTag, commitTag, typeList, false)
end

function invop.postQuerySpecialRepair(uid, value, queryTag, commitTag, typeList)
    queryRepair(uid, value, queryTag, commitTag, typeList, true)
end

function invop.postCommitRepair(uid, value, queryTag, commitTag, typeList, sayDone, backLabel)
    commitRepair(uid, value, queryTag, commitTag, typeList, false, sayDone, backLabel)
end

function invop.postCommitSpecialRepair(uid, value, queryTag, commitTag, typeList, sayDone, backLabel)
    commitRepair(uid, value, queryTag, commitTag, typeList, true, sayDone, backLabel)
end

-- 出售 : NPC buys an item off player at a flat price
--
-- there is no item price in the item record yet so the caller passes one in, keep it under what
-- NPChar::getCostItemList() charges, otherwise player buys from the NPC and sells straight back
--
--     ["npc_goto_query_trade" ] = function(uid, value) invop.postQueryTrade (uid, value, "npc_goto_query_trade", "npc_goto_commit_trade", typeList, price) end,
--     ["npc_goto_commit_trade"] = function(uid, value) invop.postCommitTrade(uid, value, "npc_goto_query_trade", "npc_goto_commit_trade", typeList, price) end,

local function rejectTrade(uid, itemID, queryTag, commitTag, typeList, acceptItem)
    if acceptItem == nil or acceptItem(itemID) then
        return false
    end
    dialog.post(uid, string.format('这里不收购%s。', dbcom.getItemName(itemID)),
    dialog.link(SYS_ENTER, '前一步'))
    invop.uidStartTrade(uid, queryTag, commitTag, typeList)
    return true
end

function invop.postQueryTrade(uid, value, queryTag, commitTag, typeList, price, acceptItem)
    local itemID, seqID = invop.parseItemString(value)
    if rejectTrade(uid, itemID, queryTag, commitTag, typeList, acceptItem) then
        return
    end

    dialog.post(uid,
    {
        string.format('你的%s我看过了，出价%d金币。', dbcom.getItemName(itemID), price),
        '你要卖吗？',
    },
    dialog.link(SYS_ENTER, '前一步'))

    invop.postTradePrice(uid, itemID, seqID, price)
    invop.uidStartTrade(uid, queryTag, commitTag, typeList)
end

function invop.postCommitTrade(uid, value, queryTag, commitTag, typeList, price, acceptItem)
    local itemID, seqID = invop.parseItemString(value)
    if rejectTrade(uid, itemID, queryTag, commitTag, typeList, acceptItem) then
        return
    end

    if npchar.uidRemove(uid, {itemID = itemID, seqID = seqID}) then
        npchar.uidGrantGold(uid, price)
        dialog.post(uid, string.format('成交，这是%d金币，收好了。', price),
        dialog.link(SYS_ENTER, '前一步'))
    else
        dialog.post(uid, string.format('你的%s已经不在身上了。', dbcom.getItemName(itemID)),
        dialog.link(SYS_ENTER, '前一步'))
    end

    invop.uidStartTrade(uid, queryTag, commitTag, typeList)
end

return invop
