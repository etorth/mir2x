#include "client.hpp"
#include "fflerror.hpp"
#include "processlogin.hpp"
#include "processselectchar.hpp"

extern Client *g_client;
void ProcessLogin::on_SM_LOGINOK(const uint8_t *, size_t)
{
    g_client->requestProcess<ProcessSelectChar>();
}

void ProcessLogin::on_SM_LOGINERROR(const uint8_t *buf, size_t)
{
    const auto smLE = ServerMsg::conv<SMLoginError>(buf);
    switch(smLE.error){
        case LOGINERR_NOACCOUNT:
            {
                m_notifyBoard.addMessage(u8"无效的账号或密码");
                return;
            }
        case LOGINERR_MULTILOGIN:
            {
                m_notifyBoard.addMessage(u8"该账号已经登录");
                return;
            }
        case LOGINERR_SERVERSTOPPING:
            {
                m_notifyBoard.addMessage(u8"服务器正在关闭，请稍后重试");
                return;
            }
        default:
            {
                throw fflreach();
            }
    }
}
