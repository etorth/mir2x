# Quest scripts

Each quest is a script of its own, converted from its legacy source. Keep the
source's flow, branches and texts in the script; do not fold quests into a
shared template. The framework lives in `server/core/src/quest.lua`, the remote API
in `server/script/api/quest.lua`, monster drops in `include/mondrop.lua`.

A quest calls its own functions through the `quest` table, `quest.F(...)`.
Functions of another object go through `api.<class>.F(uid, ...)`, e.g.
`api.player.addItem(uid, ...)` or `api.servermap.getMapName(mapUID)`: names
without a hand-written wrapper in `server/script/api/` forward to the class
table of that object by `uidRemoteCall()`.

## States and state runners

`quest.setQuestFSMTable{...}` declares the main fsm, `quest.setQuestFSMTable(name, {...})`
a sub fsm. `quest.setQuestState{uid=uid, state='x'}` writes the state and runs its
state function on a new thread, the state runner of `{uid, fsm}`:

- a switch closes the old state runner at once, even inside `pause()`,
  `uidRemoteCall()` or `waitNotify()`; a reply it waited for is dropped
- a state runner switching its own state never returns, nothing after the
  call runs, neither in the state function nor in its callers
- a switch by any other thread returns true, and false when `from=` refused it
- quest done, `state=SYS_DONE` of the main fsm, closes the state runners of all
  fsms of the player and drops their states, its row keeps the done state only
- a `[SYS_DONE]` function in the fsm table runs once after that, never replayed:
  the place to `quest.setQuestDesp()` the closing description, which the login shows

## A login replays the current states

Every login runs the current state function of each fsm again, from the start.
So a state function gives no reward and takes nothing it can't take twice: do
that in the callback that switches into the state, after the switch, see below.

Before the replay, the world items the state installed but didn't commit are
removed again. `SYS_ON_ONLINE` fires after all states are replayed; trials
register their abandon function for `SYS_ON_ONLINE`, `SYS_ON_OFFLINE` and
`SYS_ON_DIE`, a trial doesn't survive a logout or a restart.

## World items are saved with the state

These install world changes as items of the quest context, saved with the
switch that ends the state installing them, and installed again at the first
login after a restart:

```lua
quest.setupNPCQuestBehavior(mapName, npcName, uid, argstr, code)
quest.clearNPCQuestBehavior(mapName, npcName, uid)

quest.setupMapUIDGridTrigger{uid=uid, name='door', map=mapName, x=x, y=y, argstr=argstr, code=code}
quest.clearMapUIDGridTrigger{uid=uid, name='door'}
```

- `argstr` runs again at every install, it must not capture anything of the
  script; pass values in by `string.format()` and `asInitString()`.
- A grid trigger has a name; installing the name again replaces the trigger,
  on another map it moves there. Its handler returning exactly true retires it.
- Quest done removes every saved item; an install into a quest done raises.
- `quest.setupInstanceNPCBehavior()` and `quest.setupInstanceUIDGridTrigger{}` work on a
  map copy and are never saved, a copy doesn't survive a restart.
- `quest.setupMapGridTrigger()` installs a trigger for everyone, from the script
  load, not saved.

## Callbacks switch with `from=`

An NPC dialog stays installed until something replaces it, often for several
states; a grid trigger, a trigger on the player, a timer and a monster drop
stay until they fire. Every switch made outside the state runner of its fsm
names the state that installed it, or the states it is meant to stay in:

```lua
api.quest.setState(questUID, {uid=uid, from='quest_find_scholar', state='quest_find_guard'})
quest.setQuestState{uid=playerUID, from={'quest_give_soju', 'quest_wait_guards'}, state='quest_wait_guards'}
```

A quest start uses `from = SYS_LUANIL`, no state yet, so a second accept
changes nothing. Every fsm of a quest done counts as `SYS_DONE` here. A `from`
naming a state the fsm doesn't have raises, a typo would refuse the switch for
good. A check made before something that yields, i.e. a remote call, goes into
`from=` too, the state can move on meanwhile.

## Rewards come after their switch

The switch is a compare-and-set in the quest actor. Make it first and give
only if it was made: a second click while the first one's remote calls are on
their way, or a dialog left from an earlier state, gets nothing.

```lua
npc_take_book = function(uid, value)
    if not api.quest.setState(questUID, {uid=uid, from='quest_trial_passed', state=SYS_DONE}) then
        return
    end

    api.player.addItem(uid, '...', 1)
end,
```

A payment, gold or an item the quest takes, goes before the switch and back if
the switch was refused: taken after it, it could be spent by then, and the
switch made for nothing.

```lua
npc_buy = function(uid, value)
    if not api.player.removeGold(uid, 3000) then
        return
    end

    if not api.quest.setState(questUID, {uid=uid, from='quest_buy', state='quest_bought'}) then
        api.player.addItem(uid, '金币', 3000)
        return
    end

    api.player.addItem(uid, '童子像', 1)
end,
```

From code sent to the quest, return the result: `return quest.setQuestState{...}`.
A switch that runs a state function reading something the callback writes,
i.e. a quest flag, writes it first. A reward with no switch gets a quest flag,
checked and set in one remote call to the quest, nothing yields between:

```lua
if uidRemoteCall(questUID, uid,
[=[
    local playerUID = ...
    if quest.hasQuestFlag(playerUID, 'gift') then
        return false
    end

    quest.addQuestFlag(playerUID, 'gift')
    return true
]=]) then
    api.player.addItem(uid, '...', 1)
end
```

## Monster drops

`mondrop.addDropTrigger(uid, dropList)`, called from inside the state the drop
belongs to, is live in that state only: a kill after the quest left it removes
the drop and gives nothing, a drop with `setState` switches first, from that
state, then takes and gives. A logout removes the drops of the player, the
replay of the state at the next login adds them again.

A drop with `uid=`, the uid `addMonster` returned or a list of them, is only
for these spawns, `monster=` can then be left out. A monster uid starts over
after a restart too, keep it in the state that spawned it, never saved.

## An NPC turning into a monster

`npchar.setHidden(true)` takes the NPC off every client of the map, his Lua
threads and dialogs stay as they are; `setHidden(false)` shows him again, there
is no restore of its own. Hiding works on a map copy only, a base map raises:
the NPC of a base map is everyone's. The monster taking his place shows his name:

```lua
-- in a remote call to the NPC of the copy
local x, y = npchar.getMapLoc()
local monsterUID = npchar.addMonster{'尸王', x = x, y = y, altName = '署箭'}
if monsterUID then
    npchar.setHidden(true)
end
return monsterUID
```

`altName` only changes the name shown, drops and `monster=` go by the record
name. See `quest_kill_taoist` of `堕落道士任务.lua`.

## NPCs spawned at runtime

`servermap.addNPChar{}` spawns an NPC, as a file of `script/npc` does at map
start, and returns his uid, nil if he can't be spawned. The name is his key on
the map, `getNPCharUID()` and `quest.setupInstanceNPCBehavior()` find him by it;
a name already on the map raises. `code` runs in his own Lua VM, as the script
file would; without it he has no behavior till the quest installs one:

```lua
-- in a remote call to the map copy
local npcUID = servermap.addNPChar{name='署箭_1', look=48, x=22, y=11, dir=0, strictLoc=false}
```

There is no removal, he stays till the map closes: spawn into a map copy.

## Values that don't survive a restart

Map copy uids and thread keys start over after a restart. Keep them with
`quest.setQuestRuntimeVar(uid, key, value)`, never saved and dropped at quest done,
not in `quest.dbSetQuestVar()`.

## Timers

`quest.runQuestThread(func)` runs func on a thread of its own and returns its key;
`pause()` in it delays the rest, `closeThread(key)` cancels it. A timer that
switches the quest uses `from=` like any callback. Cancel the timers of a state
when it ends, i.e. with a `guardScope()` in the state function, or from the
state that follows.

`closeThread()` of a state runner raises: a state ends with `quest.setQuestState()`.

## Errors

A raising state function rolls back the items it installed and didn't commit,
the error is logged, the quest stays in the state and the next login replays
it. To recover earlier:

- `quest.stateWithFallback(func, fallback)` in the fsm table, the fallback runs for
  every run of the state, replays included, recommended
- `quest.setQuestState{..., fallback=function(uid, args, err) ... end}`, for the run
  this switch starts only
- `quest.setQuestState{..., fallback=[[ local uid, args, err = ... ]]}`, saved with
  the state, run by the replay too, and `api.quest.setState()` can send it

A fallback entering the same state again calls `pause()` first.

## Refused

Each of these raises before it changes anything:

- a switch of a player while another switch of that player runs, i.e. in a
  `<close>` handler of a state runner being closed
- a state runner switching itself from a coroutine it created, or where it
  can't yield, i.e. in a `table.sort()` comparator
- an unknown state, a `from` state the fsm doesn't have, a fallback for a
  state without state function, a function fallback by remote call
- states switching in a cycle without a yield, 64 deep
- `closeThread()` of a state runner

A `<close>` handler runs as plain C code in a close: no `pause()`, no remote
call, no switch there; `guardScope()` is for cleanup that doesn't yield.

## Tests

The framework is covered by the unit tests in `server/test/unit`
(`queststate`, `playerquest`, `gridtrigger`, `questdb`, `luarunner`), run by
`build.py --run-test`. No test loads the quest scripts: `luac -p` checks a
script, not the code strings in it, which compile only when they are sent.
