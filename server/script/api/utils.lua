local utils = {}

function utils.peerCount()
end

function utils.peerIndex()
end

function utils.findPeerCore()
end

function utils.findServiceCore()
end

function utils.findNPChar(mapName, npcName)
    assertType(mapName, 'string')
    assertType(npcName, 'string')

    local mapUID = assertType(serverobject.loadBaseMap(mapName), 'integer', 'nil')

    if (not mapUID) or (mapUID == 0) then
        return nil
    end

    local npcUID = uidRemoteCall(mapUID, npcName,
    [[
        local npcName = ...
        return servermap.getNPCharUID(npcName)
    ]])

    assertType(npcUID, 'integer', 'nil')

    if (not npcUID) or (npcUID == 0) then
        return nil
    end

    return npcUID
end

return utils
