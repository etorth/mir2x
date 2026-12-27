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

-- 添加动态NPC: a copy of 魔房4 with an NPC spawned by servermap.addNPChar(), who turns into a 尸王 after a talk
local evilMap = '魔房4_B104'
local evilNPC = '邪恶NPC'
local evilX, evilY = 10, 10
local playerX, playerY = 10, 13
local exitMap, exitX, exitY = '道馆_1', 402, 124

local evilNPCCode = string.format([[
    local exitMap, exitX, exitY = %q, %d, %d
    local dialog = require('include.dialog')

    npchar.setEventHandler(
    {
        [SYS_ENTER] = function(uid, value)
            dialog.post(uid,
            {
                '哈哈哈，你终于来了！',
                '想见识一下我真正的样子吗？',
            },
            {
                dialog.link('npc_transform', '现出原形吧！', {close = true}),
                dialog.link('npc_leave', '离开这里', {close = true}),
                dialog.link(SYS_EXIT, '关闭'),
            })
        end,

        -- hidden from everyone while the 尸王 is around, back once its corpse is gone
        npc_transform = function(uid, value)
            local x, y = npchar.getMapLoc()
            npchar.setHidden(true)

            local monUID = npchar.addMonster{'尸王', altName = npchar.getNPCName(), x = x, y = y}
            if not monUID then
                npchar.setHidden(false)
                return
            end

            runThread(monUID, function()
                while uidAlive(monUID) do
                    pause(1000)
                end
                npchar.setHidden(false)
            end)
        end,

        npc_leave = function(uid, value)
            api.player.spaceMove(uid, exitMap, exitX, exitY)
        end,
    })
]], exitMap, exitX, exitY)

npchar.setEventHandler(
{
    [SYS_ENTER] = function(uid, value)
        dialog.post(uid,
        {
            string.format('客官%s你好我是%s，我这里有所有的物品哦！<emoji id="0"/>', npchar.uidQueryName(uid), npchar.getNPCName()),
            '我也可以帮你测试一些功能。',
        },
        {
            dialog.link('npc_post_sell', '购买'),
            dialog.link('npc_test_entry', '功能测试入口'),
            dialog.link(SYS_EXIT, '关闭'),
        })
    end,

    npc_post_sell = function(uid, value)
        npchar.uidPostSell(uid)
    end,

    npc_test_entry = function(uid, value)
        dialog.post(uid,
        {
            '欢迎来到功能测试入口。',
            '你可以在这里测试一些非任务基本功能。',
        },
        {
            dialog.link('npc_test_deliver_iterms', '测试邮寄'),
            dialog.link('npc_test_switch_map', '测试地图切换', {close = true, args = [[{'比奇县_0',390,400}]]}),
            dialog.link('npc_test_random_move', '狂奔', {close = true}),
            dialog.link('npc_test_add_view_range', '增加视野'),
            dialog.link('npc_test_sub_view_range', '减少视野'),
            dialog.link('npc_test_horse', '测试坐骑'),
            dialog.link('npc_test_add_npc', '添加动态NPC', {close = true}),
            npchar.getNPCMapLocXML("event", {id="npc_test_switch_map", close="1"}),
            dialog.link(SYS_EXIT, '关闭'),
        })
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

    npc_test_add_npc = function(uid, value)
        local mapUID = npchar.loadInstanceMap(evilMap)
        if not mapUID then
            api.player.postString(uid, '无法加载地图：%s', evilMap)
            return
        end

        local npcUID = uidRemoteCall(mapUID, evilNPC, evilX, evilY, evilNPCCode,
        [[
            local name, x, y, code = ...
            return servermap.addNPChar{name = name, look = 48, x = x, y = y, code = code}
        ]])

        if not (npcUID and api.player.spaceMove(uid, mapUID, playerX, playerY)) then
            npchar.closeInstanceMap(mapUID, exitMap, exitX, exitY)
            api.player.postString(uid, '添加动态NPC失败')
            return
        end

        -- not keyed by uid, his next click here doesn't end it
        -- the copy goes once he is out of it: walked out, died, or went offline
        runThread(mapUID, function()
            while true do
                local done, currMapUID = pcall(api.player.getMapUID, uid)
                if not done or currMapUID ~= mapUID then
                    break
                end
                pause(1000)
            end
            npchar.closeInstanceMap(mapUID, exitMap, exitX, exitY)
        end)
    end,
})
