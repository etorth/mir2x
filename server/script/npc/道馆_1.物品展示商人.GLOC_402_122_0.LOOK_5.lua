local dialog = require('include.dialog')

do
    local itemID = 1
    local itemNameList = {}

    while(true) do
        local itemName = dbcom.getItemName(itemID)
        if not hasChar(itemName) then
            break
        end

        if itemName ~= '未知' then
            table.insert(itemNameList, itemName)
        end

        itemID = itemID + 1
    end

    npchar.setNPCSell(itemNameList)
end

npchar.setEventHandler(
{
    [SYS_ENTER] = function(uid, value)
        dialog.post(uid,
        {
            string.format('客官%s你好我是%s，我这里有所有的物品哦！<emoji id="0"/>', npchar.uidQueryName(uid), npchar.getNPCName()),
            '我也可以帮你测试一些功能。',
        },
        {
            dialog.link('event_post_sell', '购买'),
            dialog.link('npc_test_deliver_iterms', '测试邮寄'),
            dialog.link('npc_test_switch_map', '测试地图切换', {close = true, args = [[{'比奇县_0',390,400}]]}),
            dialog.link('npc_test_random_move', '狂奔', {close = true}),
            dialog.link('npc_test_add_view_range', '增加视野'),
            dialog.link('npc_test_sub_view_range', '减少视野'),
            dialog.link('npc_test_horse', '测试坐骑'),
            npchar.getNPCMapLocXML("event", {id="npc_test_switch_map", close="1"}),
            dialog.link(SYS_EXIT, '关闭'),
        })
    end,

    ["event_post_sell"] = function(uid, value)
        npchar.uidPostSell(uid)
    end,

    npc_test_switch_map = function(uid, value)
        uidRemoteCall(uid, value,
        [[
            local dstStr = ...
            player.spaceMove(load('return' .. dstStr)())
        ]])

        api.player.addItem(uid, '制魔宝玉')
    end,

    npc_test_random_move = function(uid, value)
        local i = 1
        while i < 10000 do
            local done, firstRes = pcall(uidRemoteCall, uid, [[ return player.randomMove() ]])
            if done then
                if firstRes ~= nil then
                    i = i + 1
                    pause(200)
                end
            else
                addLog(LOGTYPE_WARNING, 'randomMove(%d) failed: %s', uid, firstRes)
                break
            end
        end
    end,

    npc_test_add_view_range = function(uid, value)
        local viewRange = uidRemoteCall(uid, [[ return player.addViewRange(1) ]])
        api.player.postString(uid, '当前视野：%d', viewRange)
    end,

    npc_test_sub_view_range = function(uid, value)
        local viewRange = uidRemoteCall(uid, [[ return player.addViewRange(-1) ]])
        api.player.postString(uid, '当前视野：%d', viewRange)
    end,

    npc_test_horse = function(uid, value)
        -- cycles 褐色马, 白马, 黑马
        local horse = uidRemoteCall(uid,
        [[
            local horse = player.getHorse() % 3 + 1
            player.setHorse(horse)
            return horse
        ]])
        api.player.postString(uid, '你获得了坐骑：%s，按ALT+M上马或下马', ({'褐色马', '白马', '黑马'})[horse])
    end,

    npc_test_deliver_iterms = function(uid, value)
        uidRemoteCall(uid,
        [[
            player.deliverItem(dbcom.getItemID('金币'), 1000)
        ]])
    end,
})
