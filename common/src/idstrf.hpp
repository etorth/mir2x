#pragma once
#include <string_view>

namespace idstrf
{
    bool isEmail   (std::string_view);
    bool isCharName(std::string_view);
    bool isPassword(std::string_view);

    constexpr auto       idHint = u8"账号需要为有效的邮箱地址";
    constexpr auto passwordHint = u8"密码至少8位，包含大小写字母、数字和特殊符号(~!@#$%^&*()_)";
}
