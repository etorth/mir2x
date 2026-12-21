-- wrappers that do more than forward: item names to IDs, argument forms, composite queries
-- any other player.X is api.player.X(uid, ...), by the forwarder in serverluacoroutinerunner.lua
local player = {}

-- Run the same chunk against the player's class table, not this wrapper table.
local function callPlayer(uid, ...)
    if uid ~= getUID() then
        return uidRemoteCall(uid, ...)
    end

    assert(uidf.isPlayer(uid))
    local args = table.pack(...)
    local func = assert(load(args[args.n]))
    return func(table.unpack(args, 1, args.n - 1))
end

function player.hasJob(uid, job)
    assertType(job, 'string')
    for _, v in ipairs(player.getJobList(uid) or {}) do
        if v == job then
            return true
        end
    end
    return false
end

-- the map the player is standing on, by name
function player.getMapName(uid) return callPlayer(uid, [[ return dbcom.getMapName(player.getMap()) ]]) end

-- gold and one item are taken only when the guild gets created, returns GUILDERR_NONE or why it failed
function player.createGuild(uid, guildName, gold, item)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(guildName, 'string')
    assertType(gold, 'integer')
    assert(gold >= 0)

    -- an unknown name gives nil itemID, which would quietly drop the item from the cost
    assertType(item, 'string')
    local itemID = dbcom.getItemID(item)
    assert(itemID, item)

    return callPlayer(uid, guildName, gold, itemID, [[ return player.createGuild(...) ]])
end

function player.addItem(uid, item, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer', 'nil')
    if count == nil then
        count = 1
    end
    assert(count > 0)

    return callPlayer(uid, item, count,
    [[
        local item, count = ...
        return player.addItem(item, count)
    ]])
end

function player.deliverItem(uid, item, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer', 'nil')
    if count == nil then
        count = 1
    end
    assert(count > 0)

    return callPlayer(uid, item, count,
    [[
        local item, count = ...
        return player.deliverItem(item, count)
    ]])
end

function player.deliverGold(uid, count)
    return player.deliverItem(uid, '金币', count)
end

function player.removeItem(uid, item, arg1, arg2)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')

    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end

    assert(item and item > 0)

    local seq
    local count

    if math.type(arg1) == 'integer' and math.type(arg2) == 'integer' then
        seq = arg1
        count = arg2
    elseif math.type(arg1) == 'integer' and arg2 == nil then
        seq = 0
        count = arg1
    end

    assert(seq >= 0)
    assert(count > 0)

    return callPlayer(uid, item, seq, count,
    [[
        local item, seq, count = ...
        return player.removeItem(item, seq, count)
    ]])
end

-- take up to count copies away, returns how many it managed
--
-- removeItem refuses unless the player has the full count, this one takes what is there
function player.removeUpToItem(uid, item, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer')
    assert(count > 0)

    return callPlayer(uid, item, count, [[ return player.removeUpToItem(...) ]])
end

-- Ore purity / meat quality, inclusive threshold; missing quality never qualifies.
function player.hasItemQuality(uid, item, minQuality, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))
    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)
    assertType(minQuality, 'integer')
    assert(minQuality >= 0)
    assertType(count, 'integer')
    assert(count > 0)
    return callPlayer(uid, item, minQuality, count, [[ return player.hasItemQuality(...) ]])
end

-- All-or-nothing; only the qualifying copies identified by their seqIDs are removed.
function player.removeItemQuality(uid, item, minQuality, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))
    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)
    assertType(minQuality, 'integer')
    assert(minQuality >= 0)
    assertType(count, 'integer')
    assert(count > 0)
    return callPlayer(uid, item, minQuality, count, [[ return player.removeItemQuality(...) ]])
end

function player.hasItem(uid, item, arg1, arg2)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')

    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end

    assert(item and item > 0)

    local seq
    local count

    if math.type(arg1) == 'integer' and math.type(arg2) == 'integer' then
        seq = arg1
        count = arg2
    elseif math.type(arg1) == 'integer' and arg2 == nil then
        seq = 0
        count = arg1
    elseif arg1 == nil and arg2 == nil then
        seq = 0
        count = 1
    else
        fatalPrintf('Invalid arguments: %s, %s', type(arg1), type(arg2))
    end

    assert(seq >= 0)
    assert(count > 0)

    return callPlayer(uid, item, seq, count,
    [[
        local item, seq, count = ...
        return player.hasItem(item, seq, count)
    ]])
end

-- lend the player an item they can not take off again, returns its seqID
--
-- pair it with removeWearItem when the quest wants it back, see SDItem::EA_BIND
function player.addBoundItem(uid, item)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = dbcom.getItemID(item)
    end
    assert(item and item > 0)

    return callPlayer(uid, item, [[ return player.addBoundItem(...) ]])
end

function player.addTrigger(playerUID, triggerType, funcStr)
    assertType(playerUID, 'integer')
    assert(uidf.isPlayer(playerUID))

    assertType(triggerType, 'integer')
    assertType(funcStr, 'string')

    return callPlayer(playerUID, triggerType, funcStr,
    [[
        local triggerType, funcStr = ...
        return player.addTrigger(triggerType, load(funcStr))
    ]])
end

return player
