local player = {}

function player.getLevel(uid) return uidRemoteCall(uid, [[ return player.getLevel() ]]) end
function player.getGold (uid) return uidRemoteCall(uid, [[ return player.getGold () ]]) end

function player.getJobList(uid) return uidRemoteCall(uid, [[ return player.getJobList() ]]) end

function player.hasMagic(uid, magicName)
    assertType(magicName, 'string')
    return uidRemoteCall(uid, magicName, [[ local n = ... return player.hasMagic(n) ]])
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

function player.removeGold(uid, count)
    assertType(uid, 'integer')
    assertType(count, 'integer')
    assert(count > 0)
    return uidRemoteCall(uid, count, [[ local count = ... return player.removeGold(count) ]])
end
function player.getGender(uid) return uidRemoteCall(uid, [[ return player.getGender() ]]) end

-- the map the player is standing on, by name
function player.getMapName(uid) return uidRemoteCall(uid, [[ return getMapName(player.getMap()) ]]) end
function player.getName (uid) return uidRemoteCall(uid, [[ return player.getName () ]]) end

-- nil if not in a guild
function player.getGuildName(uid) return uidRemoteCall(uid, [[ return player.getGuildName() ]]) end

-- gold and one item are taken only when the guild gets created, returns GUILDERR_NONE or why it failed
function player.createGuild(uid, guildName, gold, item)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(guildName, 'string')
    assertType(gold, 'integer')
    assert(gold >= 0)

    -- an unknown name gives nil itemID, which would quietly drop the item from the cost
    assertType(item, 'string')
    local itemID = getItemID(item)
    assert(itemID, item)

    return uidRemoteCall(uid, guildName, gold, itemID, [[ return player.createGuild(...) ]])
end

function player.isGuildLeader(uid) return uidRemoteCall(uid, [[ return player.isGuildLeader() ]]) end

-- gold is taken only when the war gets declared, returns GUILDERR_NONE or why it failed
function player.declareGuildWar(uid, enemyGuildName, gold)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(enemyGuildName, 'string')
    assertType(gold, 'integer')
    assert(gold >= 0)

    return uidRemoteCall(uid, enemyGuildName, gold, [[ return player.declareGuildWar(...) ]])
end

function player.getTeamLeader    (uid) return uidRemoteCall(uid, [[ return player.getTeamLeader    () ]]) end
function player.getTeamMemberList(uid) return uidRemoteCall(uid, [[ return player.getTeamMemberList() ]]) end

function player.dbHasFlag   (uid, flag) return uidRemoteCall(uid, flag, [[ return player.dbHasFlag   (...) ]]) end
function player.dbAddFlag   (uid, flag) return uidRemoteCall(uid, flag, [[ return player.dbAddFlag   (...) ]]) end
function player.dbRemoveFlag(uid, flag) return uidRemoteCall(uid, flag, [[ return player.dbRemoveFlag(...) ]]) end

function player.getWLItem(uid, wlType) return uidRemoteCall(uid, wlType, [[ return player.getWLItem(...)]]) end

function player.postString(uid, msg, ...)
    local args = table.pack(...)
    uidRemoteCall(uid, msg, args,
    [[
        local msg, args = ...
        return player.postString(msg, table.unpack(args, 1, args.n))
    ]])
end

function player.addItem(uid, item, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer', 'nil')
    if count == nil then
        count = 1
    end
    assert(count > 0)

    return uidRemoteCall(uid, item, count,
    [[
        local item, count = ...
        return player.addItem(item, count)
    ]])
end

function player.addExp(uid, exp)
    assertType(uid, 'integer')
    assertType(exp, 'integer')

    assert(uidf.isPlayer(uid))
    assert(exp > 0)

    return uidRemoteCall(uid, exp,
    [[
        local exp = ...
        return player.addExp(exp)
    ]])
end

function player.deliverItem(uid, item, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer', 'nil')
    if count == nil then
        count = 1
    end
    assert(count > 0)

    return uidRemoteCall(uid, item, count,
    [[
        local item, count = ...
        return player.deliverItem(item, count)
    ]])
end

function player.deliverGold(uid, count)
    return player.deliverItem(uid, SYS_GOLDNAME, count)
end

function player.removeItem(uid, item, arg1, arg2)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')

    if type(item) == 'string' then
        item = getItemID(item)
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

    return uidRemoteCall(uid, item, seq, count,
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
        item = getItemID(item)
    end
    assert(item and item > 0)

    assertType(count, 'integer')
    assert(count > 0)

    return uidRemoteCall(uid, item, count, [[ return player.removeUpToItem(...) ]])
end

-- Ore purity / meat quality, inclusive threshold; missing quality never qualifies.
function player.hasItemQuality(uid, item, minQuality, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))
    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = getItemID(item)
    end
    assert(item and item > 0)
    assertType(minQuality, 'integer')
    assert(minQuality >= 0)
    assertType(count, 'integer')
    assert(count > 0)
    return uidRemoteCall(uid, item, minQuality, count, [[ return player.hasItemQuality(...) ]])
end

-- All-or-nothing; only the qualifying copies identified by their seqIDs are removed.
function player.removeItemQuality(uid, item, minQuality, count)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))
    assertType(item, 'string', 'integer')
    if type(item) == 'string' then
        item = getItemID(item)
    end
    assert(item and item > 0)
    assertType(minQuality, 'integer')
    assert(minQuality >= 0)
    assertType(count, 'integer')
    assert(count > 0)
    return uidRemoteCall(uid, item, minQuality, count, [[ return player.removeItemQuality(...) ]])
end

function player.hasItem(uid, item, arg1, arg2)
    assertType(uid, 'integer')
    assert(uidf.isPlayer(uid))

    assertType(item, 'string', 'integer')

    if type(item) == 'string' then
        item = getItemID(item)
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

    return uidRemoteCall(uid, item, seq, count,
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
        item = getItemID(item)
    end
    assert(item and item > 0)

    return uidRemoteCall(uid, item, [[ return player.addBoundItem(...) ]])
end

-- take whatever is worn at wlType off, bound or not
function player.removeWearItem(uid, wlType)
    assertType(uid, 'integer')
    assertType(wlType, 'integer')
    return uidRemoteCall(uid, wlType, [[ return player.removeWearItem(...) ]])
end

-- takes a map name, a map id, or the map uid loadInstanceMap handed back
function player.spaceMove(playerUID, ...)
    assert(uidf.isPlayer(playerUID))
    local args = table.pack(...)

    uidRemoteCall(playerUID, args,
    [[
        local args = ...
        return player.spaceMove(table.unpack(args, 1, args.n))
    ]])
end

function player.getQuestState(uid, ...)
    return uidRemoteCall(uid, table.pack(...),
    [[
        local args = ...
        return player.getQuestState(table.unpack(args, 1, args.n))
    ]])
end

function player.addTrigger(playerUID, triggerType, funcStr)
    assertType(playerUID, 'integer')
    assert(uidf.isPlayer(playerUID))

    assertType(triggerType, 'integer')
    assertType(funcStr, 'string')

    return uidRemoteCall(playerUID, triggerType, funcStr,
    [[
        local triggerType, funcStr = ...
        return player.addTrigger(triggerType, load(funcStr))
    ]])
end

return player
