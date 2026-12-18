#include <regex>
#include <algorithm>
#include "utf8f.hpp"
#include "idstrf.hpp"

// regex for 0~255
// same with colorf.cpp _REGEX_COL_0_255 but don't support hex format

#define _REGEX_BYTE_0_255 R"###(((?:\d)|(?:[1-9]\d)|(?:1\d\d)|(?:2[0-4]\d)|(?:25[0-5])))###"
//                              -   --     -------     -----     --------     -------
//                              ^   ^         ^          ^          ^            ^
//                              |   |         |          |          |            |
//                              |   |         |          |          |            +----------  250  ~ 255
//                              |   |         |          |          +-----------------------  200  ~ 249
//                              |   |         |          +----------------------------------  100  ~ 199
//                              |   |         +---------------------------------------------  10   ~ 99
//                              |   +-------------------------------------------------------  0    ~ 9
//                              +-----------------------------------------------------------  create a group

#define _REGEX_EMAIL_DOMAIN_DIGITS R"###(()###" _REGEX_BYTE_0_255 R"###(\.)###" _REGEX_BYTE_0_255 R"###(\.)###" _REGEX_BYTE_0_255 R"###(\.)###" _REGEX_BYTE_0_255 R"###())###"

// helper function
// check if it's spaces and control chars, including '\0'
static bool _is_space_or_control_char(char ch)
{
    const auto uch = static_cast<unsigned char>(ch);
    return uch <= 0x20 || uch == 0x7f;
}

bool idstrf::isEmail(std::string_view s)
{
    if(s.empty()){
        return false;
    }

    // reject spaces and control chars, including '\0'
    if(std::ranges::any_of(s, _is_space_or_control_char)){
        return false;
    }

    // see here
    //
    //      https://stackoverflow.com/questions/46155/how-to-validate-an-email-address-in-javascript
    //
    // this regex is not perfect, I changed the hex domain part
    // and disabled quoted body like "abcd"@gmail.com, which allows almost any char in the quote
    const static std::regex emailPtn
    {
        R"###(^)###"                                                                // start anchor
        R"###(([^<>()\[\]\\.,;:\s@"]+(\.[^<>()\[\]\\.,;:\s@"]+)*))###"              //      body to support like abcd.ef@gmail.com
        R"###(@)###"                                                                // @
        R"###(()###"                                                                //      start quote for domain match
        _REGEX_EMAIL_DOMAIN_DIGITS                                                  //          domain to support hello@123.45.67.99
        R"###(|)###"                                                                //      domain-or
        R"###(((?:[a-zA-Z0-9](?:[a-zA-Z0-9\-]*[a-zA-Z0-9])?\.)+[a-zA-Z]{2,}))###"   //          domain to support hello@gmail.com or hello@abcd.com.cn, label can't start or end with '-'
        R"###())###"                                                                //      end quote for domain match
        R"###($)###"                                                                // end anchor
    };
    return std::regex_match(s.begin(), s.end(), emailPtn);
}

bool idstrf::isCharName(std::string_view s)
{
    if(std::ranges::any_of(s, _is_space_or_control_char)){
        return false;
    }

    if(!utf8f::valid(s)){
        return false;
    }

    const auto charCount = utf8f::length(s);
    return charCount >= 2 && charCount <= 12;
}

bool idstrf::isPassword(std::string_view s)
{
    size_t digits   = 0;    // 0-9
    size_t lowers   = 0;    // a-z
    size_t uppers   = 0;    // A-Z
    size_t specials = 0;    // ~!@#$%^&*()_ <= first line on keyboard

    for(const char ch: s){
        if(ch >= '0' && ch <= '9'){
            digits++;
        }
        else if(ch >= 'a' && ch <= 'z'){
            lowers++;
        }
        else if(ch >= 'A' && ch <= 'Z'){
            uppers++;
        }
        else if(std::string_view("~!@#$%^&*()_").find(ch) != std::string_view::npos){
            specials++;
        }
        else{
            return false; // reject spaces, non-ascii and control chars
        }
    }

    return s.size() >= 8
        && digits   >= 1
        && lowers   >= 1
        && uppers   >= 1
        && specials >= 1;
}
