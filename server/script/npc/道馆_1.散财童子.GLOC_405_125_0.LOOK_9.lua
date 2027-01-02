local dialog = require('include.dialog')
local function postDialog(uid, value)
    dialog.post(uid, string.format('客官%s你好我是%s，欢迎领取礼物！<emoji id="0"/>', npchar.uidQueryName(uid), npchar.getNPCName()),
    {
        dialog.link('npc_goto_1', '领取金币'),
        dialog.link('npc_goto_2', '领取装备'),
        dialog.link('npc_goto_random_move', '随机行走100步', {close = true}),
        dialog.link('npc_goto_auto_attack', '自动打怪', {close = true}),
        dialog.link('npc_goto_stop_auto_attack', '停止自动打怪', {close = true}),
        dialog.link(SYS_EXIT, '关闭'),
    })
end

npchar.setEventHandler(
{
    [SYS_ENTER] = function(uid, value)
        postDialog(uid, value)
    end,

    ["npc_goto_1"] = function(uid, value)
        local currTime = getAbsTime()
        local lastTime = argDefault(npchar.uidDBGetKey(uid, 'fld_time'), 0)

        if currTime > lastTime + 10 then
            npchar.uidGrantGold(uid, 1000000)
            npchar.uidDBSetKey(uid, 'fld_time', currTime)
            postDialog(uid, value)
        else
            dialog.post(uid, '你刚刚领取过金币了，请稍后再来！<emoji id="1"/>',
            {
                dialog.link(SYS_ENTER, '返回'),
                dialog.link(SYS_EXIT, '关闭'),
            })
        end
    end,

    ["npc_goto_2"] = function(uid, value)
        if argDefault(npchar.uidDBGetKey(uid, 'fld_gift'), 0) == 1 then
            dialog.post(uid, '你已经领取过装备了，请不要重复领取！<emoji id="1"/>',
            {
                dialog.link(SYS_ENTER, '返回'),
                dialog.link(SYS_EXIT, '关闭'),
            })
        else
            local weapon, dress = table.unpack(({
                ['战士'] = {'斩马刀', '重盔甲'},
                ['道士'] = {'降魔', '灵魂战衣'},
                ['法师'] = {'偃月', '魔法长袍'},
            })[api.player.getJobList(uid)[1]])

            npchar.uidGrant(uid, weapon, 1)
            npchar.uidGrant(uid, dress .. (api.player.getGender(uid) and '（男）' or '（女）'), 1)
            npchar.uidGrant(uid, '五彩鞋', 1)

            npchar.uidDBSetKey(uid, 'fld_gift', 1)
            postDialog(uid, value)
        end
    end,

    npc_goto_random_move = function(uid, value)
        -- don't send a loop of randMove to player
        -- randMove() can fail without yielding, which makes a dead loop in player script runner

        local i = 1
        while i < 100 do
            local done, firstRes = pcall(uidRemoteCall, uid, [[ return player.randomMove() ]])
            if done then
                if firstRes ~= nil then
                    i = i + 1
                    pause(1000)
                end
            else
                addLog(LOGTYPE_WARNING, 'randomMove(%d) failed: %s', uid, firstRes)
                break
            end
        end
    end,

    -- the loop runs in the player, keeps going after the player goes 离线挂机
    npc_goto_auto_attack = function(uid, value)
        uidRemoteCall(uid, [[ player.startAutoAttack() ]])
    end,

    npc_goto_stop_auto_attack = function(uid, value)
        uidRemoteCall(uid, [[ player.stopAutoAttack() ]])
    end,
})
