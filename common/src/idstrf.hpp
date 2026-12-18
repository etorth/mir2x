#pragma once
#include <string_view>

namespace idstrf
{
    bool isEmail   (std::string_view);
    bool isCharName(std::string_view);
    bool isPassword(std::string_view);
}
