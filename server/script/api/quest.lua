local quest = {}

function quest.getName(questUID)
    assertType(questUID, "integer")
    assert(uidf.isQuest(questUID))
    return uidRemoteCall(questUID, [[ return quest.getQuestName() ]])
end

function quest.getUID(questName)
    assertType(questName, "string")
    assert(#questName > 0)
    return _RSVD_NAME_callFuncCoop('queryQuestUID', questName)
end

function quest.getState(questUID, fargs)
    assertType(questUID, "integer")
    assert(uidf.isQuest(questUID))

    assertType(fargs, "table")

    assertType(fargs.uid, 'integer')
    assert(uidf.isPlayer(fargs.uid))

    assertType(fargs.fsm, 'string', 'nil')

    return uidRemoteCall(questUID, fargs,
    [[
        local fargs = ...
        return quest.dbGetQuestState(fargs.uid, fargs.fsm)
    ]])
end

function quest.setState(questUID, fargs)
    assertType(questUID, "integer")
    assert(uidf.isQuest(questUID))

    assertType(fargs, 'table')

    -- uidRemoteCall() can't send a function, it would fail with "unsupported type: function"
    if type(fargs.fallback) == 'function' then
        fatalPrintf('Can not give a function as fallback by remote call, give its code instead, or use quest.stateWithFallback() in quest script')
    end

    return uidRemoteCall(questUID, fargs,
    [[
        local fargs = ...
        return quest.setQuestState(fargs)
    ]])
end

function quest.setDesp(questUID, fargs)
    assertType(questUID, "integer")
    assert(uidf.isQuest(questUID))

    assertType(fargs, 'table')
    return uidRemoteCall(questUID, fargs,
    [[
        local fargs = ...
        return quest.setQuestDesp(fargs)
    ]])
end

return quest
