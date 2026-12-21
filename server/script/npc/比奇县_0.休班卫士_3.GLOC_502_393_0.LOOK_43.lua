local dialog = require('include.dialog')
npchar.setEventHandler(
{
    [SYS_ENTER] = function(uid, value)
        dialog.post(uid,
        {
            '我是这比奇省里资历最深的卫士。',
            '嗯<t wrap="0">···</t>虽说什么，那也不是特别的<t wrap="0">···</t>',
        },
        dialog.link(SYS_EXIT, '关闭'))
    end,
})
