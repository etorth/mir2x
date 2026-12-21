local npchar = {}
function npchar.getUID(mapName, npcName)
    assertType(mapName, 'string')
    assertType(npcName, 'string')
end

function npchar.runHandler(npcUID, playerUID, eventPath, event, value)
    assertType(npcUID, 'integer')
    assert(uidf.isNPChar(npcUID))

    assertType(playerUID, 'integer')
    assert(uidf.isPlayer(playerUID))

    assertType(eventPath, 'array')
    assertType(eventPath[1], 'string')

    assertType(event, 'string')
    assertType(value, 'string', 'nil')

    uidRemoteCall(npcUID, playerUID, eventPath, event, value,
    [[
        local playerUID, eventPath, event, value = ...
        npchar.runEventHandler(playerUID, eventPath, event, value)
    ]])
end
return npchar
