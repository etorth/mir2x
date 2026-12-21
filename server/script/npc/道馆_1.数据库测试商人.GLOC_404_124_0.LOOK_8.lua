local dialog = require('include.dialog')

npchar.setEventHandler(
{
    [SYS_ENTER] = function(uid, value)
        dialog.post(uid, string.format('客官%s你好我是%s，我可以给你展示系统所有的账号！<emoji id="0"/>', npchar.uidQueryName(uid), npchar.getNPCName()),
        {
            dialog.link('npc_goto_1', '展示'),
            dialog.link(SYS_EXIT, '关闭'),
        })
    end,

    ["npc_goto_1"] = function(uid, value)
        -- dbQuery doesn't support null column
        -- account without char gets fld_dbid as 0
        --
        local result = dbQuery([[
            select
                tbl_account.fld_account,
                coalesce(tbl_char.fld_dbid, 0) as fld_dbid
            from
                tbl_account
            left join
                tbl_char
            on
                tbl_char.fld_account = tbl_account.fld_account
        ]])

        local text =
        {
            '数据库玩家账号有：',
            '',
        }
        for _, row in ipairs(result) do
            table.insert(text, string.format('fld_account: %s, fld_dbid: %s', row.fld_account, (row.fld_dbid > 0) and tostring(row.fld_dbid) or '(无角色)'))
        end

        local clickCount = argDefault(npchar.dbGetGKey('click_count'), 0)

        table.insert(text, '')
        table.insert(text, '上次查询：')
        table.insert(text, string.format('fld_float：%f', argDefault(npchar.uidDBGetKey(uid, 'fld_float'), 0.0)))
        table.insert(text, string.format('fld_integer：%d', argDefault(npchar.uidDBGetKey(uid, 'fld_integer'), 0)))
        table.insert(text, string.format('fld_text：%s', argDefault(npchar.uidDBGetKey(uid, 'fld_text'), '(nil)')))
        table.insert(text, '')
        table.insert(text, '查询统计：')
        table.insert(text, string.format('click_count：%d', clickCount))

        dialog.post(uid, text,
        {
            dialog.link('npc_goto_1', '刷新'),
            dialog.link(SYS_EXIT, '关闭'),
        })

        npchar.dbSetGKey('click_count', clickCount + 1)
        npchar.uidDBSetKey(uid, 'fld_float', 23.74589)
        npchar.uidDBSetKey(uid, 'fld_integer', getAbsTime())
        npchar.uidDBSetKey(uid, 'fld_text', randString(20, 'abcdefghijklmn'))
    end,
})
