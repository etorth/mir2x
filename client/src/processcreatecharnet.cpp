#include "client.hpp"
#include "servermsg.hpp"
#include "processcreatechar.hpp"
#include "processselectchar.hpp"

extern Client *g_client;
void ProcessCreateChar::on_SM_CREATECHAROK(const uint8_t *, size_t)
{
    g_client->requestProcess<ProcessSelectChar>();
}

void ProcessCreateChar::on_SM_CREATECHARERROR(const uint8_t *buf, size_t)
{
    const auto smCCE = ServerMsg::conv<SMCreateCharError>(buf);
    switch(smCCE.error){
        case CRTCHARERR_BADNAME:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"无效的角色名");
                break;
            }
        case CRTCHARERR_BADGENDER:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"无效的角色性别");
                break;
            }
        case CRTCHARERR_BADJOB:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"无效的角色职业");
                break;
            }
        case CRTCHARERR_CHAREXIST:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"一个账号只能创建一个角色");
                break;
            }
        case CRTCHARERR_NAMEEXIST:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"角色名已被使用");
                break;
            }
        case CRTCHARERR_SERVERSTOPPING:
            {
                setGUIActive(true);
                m_notifyBoard.addMessage(u8"服务器正在关闭，请稍后重试");
                break;
            }
        default:
            {
                throw fflreach();
            }
    }
}
