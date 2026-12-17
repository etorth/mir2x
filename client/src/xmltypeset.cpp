#include <cmath>
#include <algorithm>
#include <cinttypes>
#include <ranges>
#include "log.hpp"
#include "lalign.hpp"
#include "totype.hpp"
#include "fflerror.hpp"
#include "xmltypeset.hpp"
#include "utf8f.hpp"
#include "mathf.hpp"
#include "fontexdb.hpp"
#include "sdldevice.hpp"
#include "emojidb.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern FontexDB *g_fontexDB;
extern SDLDevice *g_sdlDevice;
extern EmojiDB *g_emojiDB;
extern ClientArgParser *g_clientArgParser;

XMLTypeset::XMLTypeset(XMLTypeset::InitArgs args)
    : m_initArgs(args) // GCC-16 bugs when moving struct with const member vars
    , m_paragraph(std::make_unique<XMLParagraph>())
{
    fflassert(m_initArgs.lineMargin[0] >= 0, m_initArgs.lineMargin);
    fflassert(m_initArgs.lineMargin[1] >= 0, m_initArgs.lineMargin);
    checkDefaultFontEx();
}

// get line full width, count everything inside
// assume:
//      token W/W1/W2 has been set
// return:
//      full line width
int XMLTypeset::LineFullWidth(int argLine) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    int fullWidth = 0;
    for(int nIndex = 0; nIndex < lineTokenCount(argLine); ++nIndex){
        fullWidth += getToken(nIndex, argLine)->box.width();
    }
    return fullWidth;
}

int XMLTypeset::lineTargetWidth() const
{
    return maxLineWidth() + m_initArgs.lineMargin[0] + m_initArgs.lineMargin[1];
}

std::array<int, 2> XMLTypeset::getTokenNaturalPadding(const TOKEN &token) const
{
    int left = 0;
    int right = 0;

    if(m_paragraph->leaf(token.leaf).type() == LEAF_UTF8STR){
        const auto key     = token.utf8char.key;
        const auto keyXfer = u64KeyXfer(token.utf8char.key);

        if(!g_fontexDB->retrieve(keyXfer, &left, &right)){
            throw fflpanic("failed to retrieve UTF8 texture: key {:016X}, keyXfer", key, keyXfer);
        }
    }

    return
    {
        left  + (m_initArgs.wordSpace + 0) / 2,
        right + (m_initArgs.wordSpace + 1) / 2,
    };
}

bool XMLTypeset::addRawTokenLine(int argLine, const std::vector<TOKEN> &tokenLine)
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(tokenLine.empty()){
        throw fflpanic("empty token line");
    }

    if(m_initArgs.lineWidth <= 0){
        m_lineList[argLine].content.insert(m_lineList[argLine].content.end(), tokenLine.begin(), tokenLine.end());
        return true;
    }

    // measure the combined line with the same internal padding as resetOneLine().
    // edge margins are excluded from lineWidth, replacing the first W1 and last W2.

    const int tokenCount = lineTokenCount(argLine) + to_d(tokenLine.size());
    int tokenIndex = 0;
    int rawWidth = 0;

    const auto fnAddTokenWidth = [this, tokenCount, &tokenIndex, &rawWidth](const auto &token)
    {
        const auto [w1, w2] = getTokenNaturalPadding(token);
        rawWidth += token.box.info.w;
        rawWidth += (tokenIndex     == 0         ) ? 0 : w1;
        rawWidth += (tokenIndex + 1 == tokenCount) ? 0 : w2;
        tokenIndex++;
    };

    // two loops instead of std::views::concat(m_lineList[argLine].content, tokenLine)
    // std::views::concat needs libc++ 23, the Android NDK libc++ doesn't have it
    for(const auto &token: m_lineList[argLine].content){
        fnAddTokenWidth(token);
    }

    for(const auto &token: tokenLine){
        fnAddTokenWidth(token);
    }

    if(rawWidth > m_initArgs.lineWidth){
        if(lineTokenCount(argLine) > 0){
            return false;
        }

        const auto errstr = std::format("XMLTypeset width is too small to hold the token line: lineWidth {}, rawWidth {}", m_initArgs.lineWidth, rawWidth);
        if(m_initArgs.allowExtend){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "%s", to_rawcstr(errstr));
        }
        else{
            throw fflerror("%s", to_rawcstr(errstr));
        }
    }

    m_lineList[argLine].content.insert(m_lineList[argLine].content.end(), tokenLine.begin(), tokenLine.end());
    return true;
}

// do padding for current line
// expand internal W1/W2 without changing the first W1 or last W2 margins
// assume:
//      1. alreayd put all tokens into current line
//      2. token has Box.W ready
void XMLTypeset::LinePadding(int argLine)
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(lineAlign() != LALIGN_JUSTIFY && lineAlign() != LALIGN_DISTRIBUTED){
        throw fflpanic("do line padding while board align is configured as: {}", lineAlign());
    }

    switch(lineTokenCount(argLine)){
        case 0:
            {
                throw fflpanic("empty line detected: {}", argLine);
            }
        case 1:
            {
                return;
            }
        default:
            {
                break;
            }
    }

    if(maxLineWidth() == 0){
        throw fflpanic("do line justify-padding while board is configured as infinite single line mode");
    }

    const int targetWidth = lineTargetWidth();
    if(LineFullWidth(argLine) >= targetWidth){
        return; // An oversized unbreakable leaf was already reported by addRawTokenLine().
    }

    const auto fnLeafPadding = [this, y = argLine, targetWidth](const auto &fnCheckToken) -> int
    {
        while(LineFullWidth(y) < targetWidth){
            int currDWidth = targetWidth - LineFullWidth(y);
            int doneDWidth = currDWidth;

            for(int x = 0; x < lineTokenCount(y); ++x){
                if(!fnCheckToken(x, y)){
                    continue;
                }

                auto tokenPtr = getToken(x, y);

                // pick the smaller side to keep w1/w2 balanced
                // if the picked side is edge-frozen (w1 of first token, w2 of last), fall back to the other side
                // otherwise a 2-token line has both sides frozen and can never be padded

                const bool preferW1 = tokenPtr->box.state.w1 <= tokenPtr->box.state.w2;
                const bool canW1 = (x != 0);
                const bool canW2 = (x != lineTokenCount(y) - 1);

                int16_t *growPtr = nullptr;

                if     ( preferW1 ? canW1 : canW2){ growPtr =  preferW1 ? &tokenPtr->box.state.w1 : &tokenPtr->box.state.w2; }
                else if(!preferW1 ? canW1 : canW2){ growPtr = !preferW1 ? &tokenPtr->box.state.w1 : &tokenPtr->box.state.w2; }

                if(growPtr){
                    (*growPtr)++;
                    doneDWidth--;

                    if(doneDWidth == 0){
                        return targetWidth;
                    }
                }
            }

            // can't help
            // we go through the whole line but no width changed

            if(currDWidth == doneDWidth){
                return LineFullWidth(y);
            }
        }
        return targetWidth;
    };

    // first round
    // padding image and emoji only, limited to 10%

    if(fnLeafPadding([this](int x, int y) -> bool
    {
        const auto tokenPtr = getToken(x, y);
        switch(m_paragraph->leaf(tokenPtr->leaf).type()){
            case LEAF_IMAGE:
            case LEAF_EMOJI: return tokenPtr->box.state.w1 + tokenPtr->box.state.w2 < tokenPtr->box.info.w / 5;
            default        : return false;
        }
    }) == targetWidth){
        return;
    }

    // second round
    // padding utf8 text but only do blank chars

    if(fnLeafPadding([this](int x, int y) -> bool
    {
        return blankToken(x, y);
    }) == targetWidth){
        return;
    }

    // last round
    // padding ut8 chars

    if(fnLeafPadding([this](int x, int y) -> bool
    {
        return m_paragraph->leaf(getToken(x, y)->leaf).type() == LEAF_UTF8STR;
    }) == targetWidth){
        return;
    }

    // final round
    // for lines have only emoji/image, all previous padding cannot help

    if(fnLeafPadding([](int, int) -> bool
    {
        return true;
    }) == targetWidth){
        return;
    }

    g_mir2xLog->addLog(LOGTYPE_WARNING, "can't do justify padding to width: %d", maxLineWidth());
}

// build one line, after this call the built line is fully-ready
// assume:
//      1. all tokens are already put into the line (may overflow if allowExtend is true)
//      2. all tokens have Box.W ready
//      3. all lines above this line are fully-ready
// output:
//      line resets to fully-ready
void XMLTypeset::resetOneLine(int argLine, bool crEnd)
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    // some tokens may have non-zero W1/W2 when reach here
    // need to reset them all

    for(int i = 0, tokenCnt = lineTokenCount(argLine); i < tokenCnt; ++i){
        auto tkp = getToken(i, argLine);
        const auto [w1, w2] = getTokenNaturalPadding(*tkp);

        tkp->box.state.w1 = to_i16((i     == 0       ) ? m_initArgs.lineMargin[0] : w1);
        tkp->box.state.w2 = to_i16((i + 1 == tokenCnt) ? m_initArgs.lineMargin[1] : w2);
    }

    switch(lineAlign()){
        case LALIGN_JUSTIFY:
            {
                if(!crEnd){
                    LinePadding(argLine);
                }
                break;
            }
        case LALIGN_DISTRIBUTED:
            {
                LinePadding(argLine);
                break;
            }
        default:
            {
                break;
            }
    }

    // see addRawTokenLine()/InitArgs::allowExtend
    // an unbreakable leaf/huge token wider than lineWidth can force this line to extend beyond lineTargetWidth()
    //
    // LALIGN_RIGHT / LALIGN_CENTER:
    // align to the widest line built so far (including lineTargetWidth())
    // this width can also shrink after editing or removing an oversized line
    // shift affected upper lines *before* this line's startY is computed
    // since startY may look at the (n - 1)-th line's token X
    //
    // LALIGN_JUSTIFY / LALIGN_DISTRIBUTED:
    // intentionally left as-is, keep using lineTargetWidth()
    // even if this line overflows: lines above are not touched and this line's startY is set up as if the width limit was not broken
    // it may look ugly, but avoids rebuilding everything above

    int fullWidth = lineTargetWidth();
    if(m_initArgs.allowExtend){
        switch(const int align = lineAlign()){
            case LALIGN_RIGHT:
            case LALIGN_CENTER:
                {
                    fullWidth = std::max<int>(fullWidth, LineFullWidth(argLine));
                    for(int line = 0; line < argLine; ++line){
                        fullWidth = std::max<int>(fullWidth, lineReachMaxX(line, false) - lineReachMinX(line, false) + 1);
                    }

                    // compare to expected offsets instead of inferring the old reference width
                    // because deleted oversized lines can leave stale shifts, and CENTER rounds per line
                    // only walk an upper line's tokens when its required offset changed
                    for(int line = 0; line < argLine; ++line){
                        const int lineX = lineReachMinX(line, false);
                        const int lineW = lineReachMaxX(line, false) - lineX + 1;
                        const int expectedLineX = (fullWidth - lineW) / ((align == LALIGN_RIGHT) ? 1 : 2);

                        if(lineX != expectedLineX){
                            setLineTokenStartX(line, fullWidth);
                        }
                    }
                    break;
                }
            default:
                {
                    break;
                }
        }
    }

    setLineTokenStartX(argLine, fullWidth);
    setLineTokenStartY(argLine);
}

void XMLTypeset::setLineTokenStartX(int argLine, int fullWidth)
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    int nLineStartX = 0;
    switch(lineAlign()){
        case LALIGN_RIGHT:
            {
                nLineStartX = std::max<int>(0, fullWidth - LineFullWidth(argLine));
                break;
            }
        case LALIGN_CENTER:
            {
                nLineStartX = std::max<int>(0, (fullWidth - LineFullWidth(argLine)) / 2);
                break;
            }
        case LALIGN_DISTRIBUTED:
            {
                if(lineTokenCount(argLine) == 1){
                    nLineStartX = std::max<int>(0, (fullWidth - LineFullWidth(argLine)) / 2);
                }
                break;
            }
    }

    int nCurrX = nLineStartX;
    for(auto &rstToken: m_lineList[argLine].content){
        nCurrX += rstToken.box.state.w1;
        rstToken.box.state.x = nCurrX;

        nCurrX += rstToken.box.info.w;
        nCurrX += rstToken.box.state.w2;
    }
}

// get max H2 for an interval
// assume:
//      W1/W/W2/X of tokens in argLine is initialized
// return:
//      max H2, or negative if there is no tokens for that interval
int XMLTypeset::LineIntervalMaxH2(int argLine, int nIntervalStartX, int nIntervalWidth) const
{
    //    This function only take care of argLine
    //    has nothing to do with (n-1)th or (n+1)th Line
    //
    // ---------+----+----+-------------+-------  <-BaseLine
    // |        |    |    |             |
    // |        | W2 | W1 |             |
    // |        |    +----+-------------+
    // |        |    |
    // +--------+----+
    //             |    |
    //             |    |
    //             |    |
    //        +----+----+-----+
    //        | W1 |    | W2  |
    //        |  ->|    |<-   |
    //            Interval
    //
    //  Here we take the padding space as part of the token.
    //  If not, token in (n + 1)-th line may go through this space
    //
    //  but token in (n + 1)-th line only count for the interval
    //  W1/W2 won't count for here, as shown

    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(nIntervalWidth == 0){
        throw fflpanic("zero-length interval provided");
    }

    std::optional<uint32_t> fontInfoOpt;
    int fontDescent = -1;
    int maxH2 = -1;

    for(int nIndex = 0; nIndex < lineTokenCount(argLine); ++nIndex){
        auto pToken = getToken(nIndex, argLine);
        int nW  = pToken->box.info .w;
        int nX  = pToken->box.state.x;
        int nW1 = pToken->box.state.w1;
        int nW2 = pToken->box.state.w2;
        int nH2 = pToken->box.state.h2;

        if(!m_initArgs.compactLine && m_paragraph->leaf(pToken->leaf).type() == LEAF_UTF8STR){
            const uint32_t fontInfo = utf8f::fontInfoFromU64Key(pToken->utf8char.key);
            if(fontInfoOpt.has_value() && fontInfoOpt.value() == fontInfo){
                // token uses same font as last one
                // reuse the cached info
            }
            else{
                const auto [fontIndex, fontSize, _, _] = utf8f::extractU64Key(pToken->utf8char.key);
                fontInfoOpt = fontInfo;
                fontDescent = std::max<int>(0, -g_fontexDB->fontDescent(fontIndex, fontSize));
            }
            nH2 = std::max<int>(nH2, fontDescent);
        }

        if(mathf::intervalOverlap<int>(nX - nW1, nW1 + nW + nW2, nIntervalStartX, nIntervalWidth)){
            maxH2 = std::max<int>(maxH2, nH2);
        }
    }

    // maybe the line is not long enough to cover interval
    // in this case we return -1
    return maxH2;
}

// get the minmal (compact) possible start Y of a token in nth line
// assume:
//      (n-1)th line is valid if exists
// return:
//      possible minimal Y for current box
//
// for nth line we try to calculate possible minmal Y for each token then
// take the max-min as the line start Y, here we don't permit tokens in nth
// line go through upper than (n - 1)th baseLine
int XMLTypeset::LineTokenBestY(int argLine, int nTokenX, int nTokenWidth, int nTokenHeight) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(nTokenWidth <= 0 || nTokenHeight <= 0){
        throw fflpanic("invalid token size: width = {}, height = {}", nTokenWidth, nTokenHeight);
    }

    if(argLine == 0){
        return nTokenHeight - 1;
    }

    if(int nMaxH2 = LineIntervalMaxH2(argLine - 1, nTokenX, nTokenWidth); nMaxH2 >= 0){
        return m_lineList[argLine - 1].startY + to_d(nMaxH2) + m_initArgs.lineSpace + nTokenHeight;
    }

    // negative nMaxH2 means the (n - 1)th line is not long enough
    // directly let the token touch the (n - 1)th baseline
    //
    //           +----------+
    //           |          |
    // +-------+ |          |
    // | Words | |   Emoji  |  Words
    // +-------+-+----------+------------------
    //           |          |   +----------+
    //           +----------+   |          |
    //                          |   TB0    |
    //                +-------+ |          |
    //                | Words | |  Emoji   |  Words
    //                +-------+-+----------+-------
    //                          |          |
    //                          +----------+
    return m_lineList[argLine - 1].startY + m_initArgs.lineSpace + nTokenHeight;
}

// get start Y of current line
// assume:
//      1. (nth - 1) line is valid
//      2. argLine is padded already, StartX, W/W1/W2 are OK now
int XMLTypeset::LineNewStartY(int argLine)
{
    //           +----------+
    //           |          |
    // +-------+ |          |
    // | Words | |   Emoji  |  Words
    // +-------+-+----------+------------------
    //           |          |   +----------+
    //           +----------+   |          |
    //                          |          |
    //                +-------+ |          |
    //                | Words | |   Emoji  |  Words
    //                +-------+-+----------+-------
    //                          |          |
    //                          +----------+
    //
    // for argLine we use W only, but for argLine - 1, we use W1 + W + W2
    // reason is clear since W1/2 of argLine won't show, then use them are
    // wasteful for space
    //
    //          +---+-----+--+---+-------+
    //          |   |     |  |   |       |
    //          | 1 |  W  |2 | 1 |   W   |...
    //          |   |     |  |   |       |
    //          +---+-----+--+---+-------+
    //
    //                   +--------+
    //                   |        |
    //                   |   W    |
    //                   |        |
    //

    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(argLine == 0){
        return LineMaxHk(0, 1, false) - 1; // return -1 if all tokens have H1 == 0
    }

    if(!CanThrough()){
        return lineReachMaxY(argLine - 1, false) + m_initArgs.lineSpace + LineMaxHk(argLine, 1, false);
    }

    if(lineTokenCount(argLine) == 0){
        throw fflpanic("empty line detected: {}", argLine);
    }

    std::optional<uint32_t> fontInfoOpt;
    int fontAscent = -1;
    int nCurrentY = -1;

    for(int nIndex = 0; nIndex < lineTokenCount(argLine); ++nIndex){
        auto pToken = getToken(nIndex, argLine);
        int nX  = pToken->box.state.x;
        int nW  = pToken->box.info .w;
        int nH1 = pToken->box.state.h1;

        if(!m_initArgs.compactLine && m_paragraph->leaf(pToken->leaf).type() == LEAF_UTF8STR){
            const uint32_t fontInfo = utf8f::fontInfoFromU64Key(pToken->utf8char.key);
            if(fontInfoOpt.has_value() && fontInfoOpt.value() == fontInfo){
                // token uses same font as last one
                // reuse the cached info
            }
            else{
                const auto [fontIndex, fontSize, _, _] = utf8f::extractU64Key(pToken->utf8char.key);
                fontInfoOpt = fontInfo;
                fontAscent = g_fontexDB->fontAscent(fontIndex, fontSize);
            }
            nH1 = std::max<int>(nH1, fontAscent);
        }

        // LineTokenBestY() already takes lineSpace into consideration
        nCurrentY = std::max<int>(nCurrentY, LineTokenBestY(argLine, nX, nW, nH1));
    }

    // not done yet, think about the following situation
    // if we only check boxes in nth line we may make (n - 1)th line go cross
    //
    // +-----------+ +----+
    // |           | |    |
    // +-----------+-+    + ------ (n - 1)th
    //        +----+ |    |
    //        |    | |    |
    //  +--+  |    | |    |
    //  |  |  |    | |    |
    // -+--+--+----+ |    | ------ nth
    //               +----+

    return std::max<int>(nCurrentY, lineReachMaxY(argLine - 1, false) + 1);
}

void XMLTypeset::setLineTokenStartY(int argLine)
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    m_lineList[argLine].startY = LineNewStartY(argLine);
    for(int nIndex = 0; nIndex < lineTokenCount(argLine); ++nIndex){
        auto pToken = getToken(nIndex, argLine);
        pToken->box.state.y = m_lineList[argLine].startY - pToken->box.state.h1 + 1;
    }
}

void XMLTypeset::checkDefaultFontEx() const
{
    const uint64_t u64key = utf8f::buildU64Key(m_initArgs.font.id, m_initArgs.font.size, 0, utf8f::str2code("0"));
    if(!g_fontexDB->retrieve(u64key)){
        throw fflpanic("invalid default font: font = {}, fontsize = {}", m_initArgs.font.id, m_initArgs.font.size);
    }
}

TOKEN XMLTypeset::buildUTF8Token(int leafIndex, uint8_t font, uint8_t fontSize, uint8_t fontStyle, uint32_t codePoint) const
{
    TOKEN token;
    std::memset(&(token), 0, sizeof(token));

    const auto u64Key     = utf8f::buildU64Key(font, fontSize, fontStyle, codePoint);
    const auto u64KeyXfer = utf8f::buildU64Key(font, fontSize, fontStyle, codeXfer(codePoint));

    int left = 0;
    int right = 0;
    int ascent = 0;

    token.leaf = leafIndex;
    if(auto texPtr = g_fontexDB->retrieve(u64KeyXfer, &left, &right, &ascent)){
        const auto [boxW, boxH] = SDLDeviceHelper::getTextureSize(texPtr);
        token.box.info.w   = boxW;
        token.box.info.h   = boxH;
        token.box.state.w1 = left;
        token.box.state.w2 = right;
        token.box.state.h1 = std::max<int>(0, ascent);
        token.box.state.h2 = std::max<int>(0, boxH - ascent);
        token.utf8char.key = u64Key;
        return token;
    }

    throw fflpanic("failed to retrieve UTF8 texture: font {}, fontSize {}, fontStyle {}, codePoint {:X}, codePointXfer {:X}", font, fontSize, fontStyle, codePoint, codeXfer(codePoint));
}

TOKEN XMLTypeset::buildEmojiToken(int leafIndex, uint32_t emoji) const
{
    TOKEN token;
    std::memset(&(token), 0, sizeof(token));
    token.leaf = leafIndex;

    if(((emoji << 8) >> 8) != emoji){
        throw fflpanic("invalid emoji key: {}", emoji);
    }

    if(const auto elem = g_emojiDB->retrieveElement(emoji, 0); elem.texture){
        const auto [tokenW, tokenH] = SDLDeviceHelper::getTextureSize(elem.texture);
        token.box.info.w       = tokenW;
        token.box.info.h       = tokenH;
        token.box.state.h1     = elem.h1;
        token.box.state.h2     = tokenH - elem.h1;
        token.emoji.key        = emoji;
        token.emoji.frameCount = elem.frameCount;
        token.emoji.delay      = to_u16(std::clamp<size_t>(elem.delay, 1, UINT16_MAX));
    }
    return token;
}

TOKEN XMLTypeset::createToken(int leafIndex, int leafOff) const
{
    switch(auto &lf = m_paragraph->leaf(leafIndex); lf.type()){
        case LEAF_UTF8STR:
            {
                const auto font      = lf.font()     .value_or(m_initArgs.font.id);
                const auto fontSize  = lf.fontSize() .value_or(m_initArgs.font.size);
                const auto fontStyle = lf.fontStyle().value_or(m_initArgs.font.style);
                return buildUTF8Token(leafIndex, font, fontSize, fontStyle, lf.peekUTF8Code(leafOff));
            }
        case LEAF_EMOJI:
            {
                return buildEmojiToken(leafIndex, lf.emojiU32Key());
            }
        case LEAF_IMAGE:
            {
                throw fflpanic("not supported yet");
            }
        default:
            {
                throw fflpanic("invalid type: {}", lf.type());
            }
    }
}

std::vector<TOKEN> XMLTypeset::createTokenLine(int leafIndex, int leafOff, int &maxH1, int &maxH2, std::vector<TOKEN> *tokenListPtr) const
{
    std::vector<TOKEN> tokenList;
    if(tokenListPtr){
        std::swap(tokenList, *tokenListPtr);
    }

    const auto fnUpdateMaxHk = [useFontHk = !m_initArgs.compactLine && (m_paragraph->leaf(leafIndex).type() == LEAF_UTF8STR), &maxH1, &maxH2](int off, const TOKEN &token)
    {
        if(useFontHk){
            if(off == 0){
                const auto [fontIndex, fontSize, _, _] = utf8f::extractU64Key(token.utf8char.key);
                maxH1 =                   g_fontexDB->fontAscent (fontIndex, fontSize);
                maxH2 = std::max<int>(0, -g_fontexDB->fontDescent(fontIndex, fontSize));
            }
        }
        else{
            maxH1 = std::max<int>(maxH1, token.box.state.h1);
            maxH2 = std::max<int>(maxH2, token.box.state.h2);
        }
    };

    tokenList.clear();
    if(m_paragraph->leaf(leafIndex).wrap().value_or(true)){
        tokenList.push_back(createToken(leafIndex, leafOff));
        fnUpdateMaxHk(leafOff, tokenList.back());
    }
    else{
        if(leafOff != 0){
            throw fflpanic("pick up token in middle of non-wrap leaf");
        }

        if(m_paragraph->leaf(leafIndex).type() != LEAF_UTF8STR){
            throw fflpanic("non-text leaf node has wrap attribute disabled");
        }

        for(int i = 0; i < m_paragraph->leaf(leafIndex).length(); ++i){
            tokenList.push_back(createToken(leafIndex, i));
            fnUpdateMaxHk(i, tokenList.back());
        }
    }
    return tokenList;
}

void XMLTypeset::recalcLeafMaxHk(int leafIndex, int tokenCount)
{
    fflassert(tokenCount >= 0, tokenCount);
    fflassert(tokenCount <= m_paragraph->leaf(leafIndex).length(), leafIndex, tokenCount);

    auto &leafInfo = m_leafInfoList.at(leafIndex);
    leafInfo.maxH1 = 0;
    leafInfo.maxH2 = 0;

    auto [tokenX, tokenY] = leafInfo.tokenLoc();
    for(int i = 0; i < tokenCount; ++i){
        const auto token = getToken(tokenX, tokenY);
        leafInfo.maxH1 = std::max<int>(leafInfo.maxH1, token->box.state.h1);
        leafInfo.maxH2 = std::max<int>(leafInfo.maxH2, token->box.state.h2);

        if(i + 1 < tokenCount){
            std::tie(tokenX, tokenY) = nextTokenLoc(tokenX, tokenY);
        }
    }
}

// rebuild the board from token (x, y)
// assumen:
//      (0, 0) ~ prevTokenLoc(x, y) are valid
// output:
//      valid board
// notice:
// this function may get called after any XML update, the (x, y) in XMLTypeset may be
// invalid but as long as it's valid in XMLParagraph it's well-defined
void XMLTypeset::buildTypeset(int x, int y)
{
    for(int line = 0; line < y; ++line){
        if(lineEmpty(line)){
            throw fflpanic("line {} is empty", line);
        }
    }

    int leafIndex = 0;
    int leafOff = 0;

    if(x || y){
        if(const auto [startLeaf, startLeafOff] = leafLocInXMLParagraph(x, y); !m_paragraph->leaf(startLeaf).wrap().value_or(true)){
            std::tie(x, y) = prevTokenLoc(x, y, startLeafOff);
        }
    }

    if(x || y){
        const auto [prevX, prevY] = prevTokenLoc(x, y);
        const auto [prevLeaf, prevLeafOff] = leafLocInXMLParagraph(prevX, prevY);

        int advanced = 0;
        std::tie(leafIndex, leafOff, advanced) = m_paragraph->nextLeafOff(prevLeaf, prevLeafOff, 1);

        if(advanced == 0){
            // only prev location is valid
            // from (x, y) all token should be removed
            m_leafInfoList.resize(prevLeaf + 1);

            m_lineList.resize(prevY + 1);
            m_lineList[prevY].startY = 0;
            m_lineList[prevY].content.resize(prevX + 1);

            resetOneLine(prevY, true);
            resetBoardPixelRegion();
            return;
        }
    }

    // we start to push token from (leafIndex, leafOff)
    // if current it's a utf8String and not start from the beginning, we should keep the leaf record
    m_leafInfoList.resize(leafIndex + to_d(leafOff > 0));

    m_lineList.resize(y + 1);
    m_lineList[y].startY = 0;
    m_lineList[y].content.resize(x);

    int currLine = y;
    int advanced = -1;

    std::vector<TOKEN> tokenList;
    for(; (advanced < 0) || (advanced == to_d(tokenList.size())); std::tie(leafIndex, leafOff, advanced) = m_paragraph->nextLeafOff(leafIndex, leafOff, tokenList.size())){
        int firstMaxH1 = 0;
        int firstMaxH2 = 0;

        int &maxH1 = (leafOff == 0) ? firstMaxH1 : m_leafInfoList.at(leafIndex).maxH1;
        int &maxH2 = (leafOff == 0) ? firstMaxH2 : m_leafInfoList.at(leafIndex).maxH2;

        tokenList = createTokenLine(leafIndex, leafOff, maxH1, maxH2, &tokenList);
        if(addRawTokenLine(currLine, tokenList)){
            if(leafOff == 0){
                m_leafInfoList.push_back(LeafInfo
                {
                    .tokenX = to_d(m_lineList[currLine].content.size() - tokenList.size()),
                    .tokenY = currLine,

                    .maxH1 = firstMaxH1,
                    .maxH2 = firstMaxH2,
                });
            }
            continue;
        }

        resetOneLine(currLine, false);

        currLine++;
        m_lineList.resize(currLine + 1);

        if(!addRawTokenLine(currLine, tokenList)){
            throw fflpanic("insert token to a new line failed: line = {}", currLine);
        }

        if(leafOff == 0){
            m_leafInfoList.push_back(LeafInfo
            {
                .tokenX = to_d(m_lineList[currLine].content.size() - tokenList.size()),
                .tokenY = currLine,

                .maxH1 = firstMaxH1,
                .maxH2 = firstMaxH2,
            });
        }
    }

    resetOneLine(currLine, true);
    resetBoardPixelRegion();
}

std::tuple<int, int> XMLTypeset::leafLocInXMLParagraph(int tokenX, int tokenY) const
{
    if(!tokenLocValid(tokenX, tokenY)){
        throw fflpanic("invalid token location: ({}, {})", tokenX, tokenY);
    }

    const int leafIndex = getToken(tokenX, tokenY)->leaf;
    const auto [startTokenX, startTokenY] = leafTokenLoc(leafIndex);

    if(getToken(startTokenX, startTokenY)->leaf != leafIndex){
        throw fflpanic("invalid start token location");
    }

    if(tokenY == startTokenY){
        return {leafIndex, tokenX - startTokenX};
    }

    int tokenOff = lineTokenCount(startTokenY) - startTokenX;
    for(int line = startTokenY + 1; line < tokenY; ++line){
        tokenOff += lineTokenCount(line);
    }

    tokenOff += tokenX;
    return {leafIndex, tokenOff};
}

void XMLTypeset::resetBoardPixelRegion()
{
    if(lineCount() == 0){
        m_px = 0;
        m_py = 0;
        m_pw = 0;
        m_ph = 0;
        m_fw = 0;
        m_fh = 0;
        return;
    }

    // this function must not reposition any token
    // it only measures the pixel region from tokens that are already fully arranged
    // means all tokens has been positioned by resetOneLine()/setLineTokenStartX()/ setLineTokenStartY()

    int minPX = INT_MAX;
    int minPY = INT_MAX;
    int maxPX = INT_MIN;
    int maxPY = INT_MIN;

    int maxFX = 0;
    int maxFY = 0;

    for(int argLine = 0; lineValid(argLine); ++argLine){
        if(!lineTokenCount(argLine)){
            throw fflpanic("found empty line in XMLTypeset: line = {}", argLine);
        }

        maxFX = std::max<int>(maxFX, lineReachMaxX(argLine, false));
        maxFY = std::max<int>(maxFY, lineReachMaxY(argLine, false));

        // the ink is the bgColor boxes, see draw(), each glyph is inside its own box
        // bgColor is a VarU32, its alpha is only known when drawing, so the boxes always count
        //
        //     x: the boxes are contiguous, from the first token's w1 to the last token's w2
        //     y: a box is as high as the tallest token of its leaf, which can be on another line

        int maxH1 = 0;
        int maxH2 = 0;

        // tokens are built leaf by leaf
        // a line holds every leaf from its first token's to its last token's

        for(int leaf = getToken(0, argLine)->leaf; leaf <= getLineBackToken(argLine)->leaf; ++leaf){
            maxH1 = std::max<int>(maxH1, m_leafInfoList.at(leaf).maxH1);
            maxH2 = std::max<int>(maxH2, m_leafInfoList.at(leaf).maxH2);
        }

        // the baseline is at startY + 1, see setLineTokenStartY()
        minPX = std::min<int>(minPX, lineReachMinX(argLine, false));
        maxPX = std::max<int>(maxPX, lineReachMaxX(argLine, false));
        minPY = std::min<int>(minPY, m_lineList[argLine].startY + 1 - maxH1);
        maxPY = std::max<int>(maxPY, m_lineList[argLine].startY +     maxH2);
    }

    m_px = minPX;
    m_py = minPY;
    m_pw = maxPX + 1 - minPX;
    m_ph = maxPY + 1 - minPY;

    // a wrapping typeset keeps its full line width even if no line reaches it
    m_fw = (maxLineWidth() > 0) ? std::max<int>(maxFX + 1, lineTargetWidth()) : (maxFX + 1);
    m_fh = maxFY + 1;
}

std::tuple<int, int> XMLTypeset::prevTokenLoc(int argX, int argY, int tokenCount, bool strict) const
{
    fflassert(tokenLocValid(argX, argY), argX, argY);
    fflassert(tokenCount >= 0, tokenCount);

    while(tokenCount > argX){ // need to cross to previous line
        if(argY == 0){
            if(strict){
                throw fflpanic("try to find {} token{} before ({}, {})", tokenCount, (tokenCount > 1) ? "s" : "", argX, argY);
            }
            return {0, 0};
        }

        tokenCount -= (argX + 1);
        argY--;
        argX = lineTokenCount(argY) - 1;
    }

    return {argX - tokenCount, argY};
}

std::tuple<int, int> XMLTypeset::nextTokenLoc(int argX, int argY, int tokenCount, bool strict) const
{
    fflassert(tokenLocValid(argX, argY), argX, argY);
    fflassert(tokenCount >= 0, tokenCount);

    for(int maxMoves = lineTokenCount(argY) - argX - 1; tokenCount > maxMoves;){ // maxMoves: max number of moves without goto next line
        if(argY + 1 >= lineCount()){
            if(strict){
                throw fflpanic("try to find {} token{} location after ({}, {})", tokenCount, (tokenCount > 1) ? "s" : "", argX, argY);
            }
            return lastTokenLoc();
        }

        tokenCount -= (maxMoves + 1); // cross to next line
        argX = 0;
        argY++;
        maxMoves = lineTokenCount(argY) - 1;
    }

    return {argX + tokenCount, argY};
}

std::tuple<int, int> XMLTypeset::prevCursorLoc(int argX, int argY, bool allowDupCursorLoc, bool strict) const
{
    return prevCursorLoc(argX, argY, 1, allowDupCursorLoc, strict);
}

std::tuple<int, int> XMLTypeset::nextCursorLoc(int argX, int argY, bool allowDupCursorLoc, bool strict) const
{
    return nextCursorLoc(argX, argY, 1, allowDupCursorLoc, strict);
}

std::tuple<int, int> XMLTypeset::prevCursorLoc(int argX, int argY, int hopCount, bool allowDupCursorLoc, bool strict) const
{
    fflassert(cursorLocValid(argX, argY), argX, argY);
    fflassert(hopCount >= 0, hopCount);

    while(hopCount > argX){ // need to cross to previous line
        if(argY == 0){
            if(strict){
                throw fflpanic("try to find {} cursor location{} before ({}, {})", hopCount, (hopCount > 1) ? "s" : "", argX, argY);
            }
            return {0, 0};
        }

        hopCount -= (argX + 1);
        argY--;
        argX = lineTokenCount(argY) - (allowDupCursorLoc ? 0 : 1);
    }

    return {argX - hopCount, argY};
}

std::tuple<int, int> XMLTypeset::nextCursorLoc(int argX, int argY, int hopCount, bool allowDupCursorLoc, bool strict) const
{
    fflassert(cursorLocValid(argX, argY), argX, argY);
    fflassert(hopCount >= 0, hopCount);

    // if typeset is empty
    // need special handling otherwise lineTokenCount(0) throws

    if(empty()){
        if(hopCount > 0 && strict){
            throw fflpanic("try to find {} cursor location{} after ({}, {})", hopCount, (hopCount > 1) ? "s" : "", argX, argY);
        }
        else{
            return {0, 0};
        }
    }

    const auto fnMaxCursorMoves = [this, allowDupCursorLoc](int cursorX, int cursorY)
    {
        if(allowDupCursorLoc || (cursorY + 1 >= lineCount())){
            return lineTokenCount(cursorY) - cursorX;
        }
        else{
            return lineTokenCount(cursorY) - cursorX - 1;
        }
    };

    // if we disable allowDupCursorLoc, and current line is not the last line
    // then during moving we don't allow cursor to reach line's right-most boundary cursor location
    //
    // but the initial place (argX, argY) may be already at this cursor location
    // then we need to canonicalize the initial location by move it to next line's left-most cursor location, otherwise fnMaxCursorMoves returns -1

    if(!allowDupCursorLoc && (argX == lineTokenCount(argY))){
        if(hopCount == 0){
            return {argX, argY}; // don't canonicalize if it's an NOP
        }
        else if(argY + 1 < lineCount()){
            argX = 0;
            argY++;
        }
        else if(strict){
            throw fflpanic("try to find {} cursor location{} after ({}, {})", hopCount, (hopCount > 1) ? "s" : "", argX, argY);
        }
        else{
            return lastCursorLoc();
        }
    }

    for(int maxCursorMoves = fnMaxCursorMoves(argX, argY); hopCount > maxCursorMoves;){ // maxCursorMoves: max number of moves without goto next line
        if(argY + 1 >= lineCount()){
            if(strict){
                throw fflpanic("try to find {} cursor location{} after ({}, {})", hopCount, (hopCount > 1) ? "s" : "", argX, argY);
            }
            return lastCursorLoc();
        }

        hopCount -= (maxCursorMoves + 1); // cross to next line
        argX = 0;
        argY++;
        maxCursorMoves = fnMaxCursorMoves(argX, argY);
    }

    return {argX + hopCount, argY};
}

std::optional<std::tuple<int, int>> XMLTypeset::tokenLocBeforeCursor(int argX, int argY) const
{
    fflassert(cursorLocValid(argX, argY), argX, argY);
    if(argX == 0 && argY == 0){
        return std::nullopt;
    }
    else if(argX == 0){
        return std::make_tuple(lineTokenCount(argY - 1) - 1, argY - 1);
    }
    else{
        return std::make_tuple(argX - 1, argY);
    }
}

void XMLTypeset::deleteToken(int x, int y, int tokenCount)
{
    if(!tokenLocValid(x, y)){
        throw fflpanic("invalid token location: ({}, {})", x, y);
    }

    if(tokenCount <= 0){
        return;
    }

    bool recalcLeaf = false;
    const auto [leafIndex, leafOff] = leafLocInXMLParagraph(x, y);

    if(m_initArgs.compactLine){
        const auto &leafInfo = m_leafInfoList.at(leafIndex);
        const int deleteInLeaf = std::min<int>(tokenCount, m_paragraph->leaf(leafIndex).length() - leafOff);

        // only recalculate leaf maxH1/maxH2 when partially deleting a leaf, if a leaf is fully deleted, the leafInfo will be deleted
        // all leaves after this leaf will be re-calculated, so no need to recalc leaf maxH1/maxH2

        if(deleteInLeaf < m_paragraph->leaf(leafIndex).length()){
            int tokenX = x;
            int tokenY = y;
            for(int i = 0; i < deleteInLeaf; ++i){
                const auto token = getToken(tokenX, tokenY);
                recalcLeaf |= (token->box.state.h1 == leafInfo.maxH1)
                           || (token->box.state.h2 == leafInfo.maxH2);

                if(i + 1 < deleteInLeaf){
                    std::tie(tokenX, tokenY) = nextTokenLoc(tokenX, tokenY);
                }
            }
        }
    }

    // go backward 1 token to rebuild the typeset, example:
    //
    //  line 0: A B
    //  line 1: C D E
    //
    // deleting C may allow D to move onto line 0, rebuilding from B permits that
    // if rebuild only from line 1 would freeze line 0 incorrectly
    const auto [newX, newY] = prevTokenLoc(x, y, 1, false);

    m_paragraph->deleteToken(leafIndex, leafOff, tokenCount);
    if(m_paragraph->empty()){
        clear();
    }
    else{
        if(recalcLeaf){
            const auto [newLeafIndex, newLeafOff] = leafLocInXMLParagraph(newX, newY);
            recalcLeafMaxHk(newLeafIndex, newLeafOff);
        }
        buildTypeset(newX, newY);
    }
}

size_t XMLTypeset::insertUTF8String(int x, int y, const char *text)
{
    if(!cursorLocValid(x, y)){
        throw fflpanic("invalid cursor location: ({}, {})", x, y);
    }

    const std::string xmlText = xmlf::toParString("%s", text);
    if(m_paragraph->empty()){
        m_paragraph->loadXML(xmlText.c_str());
        if(m_paragraph->leafCount() > 0){
            buildTypeset(0, 0);
        }
        return m_paragraph->tokenCount();
    }

    if((y + 1 < lineCount()) && (x == lineTokenCount(y))){
        y++;
        x = 0;
    }

    // XMLParagraph doesn't have cursor
    // need to parse here

    if(x == 0 && y == 0){
        size_t addedCount = 0;
        if(m_paragraph->leaf(0).type() != LEAF_UTF8STR){
            addedCount = m_paragraph->insertLeafXML(0, xmlText.c_str());
        }
        else{
            addedCount = m_paragraph->insertUTF8String(0, 0, text);
        }
        buildTypeset(0, 0);
        return addedCount;
    }

    // we are appending at the last location
    // can't call prevTokenLoc() because this tokenLoc is invalid

    if((y == lineCount() - 1) && (x == lineTokenCount(y))){
        size_t addedCount = 0;
        if(m_paragraph->backLeaf().type() != LEAF_UTF8STR){
            addedCount = m_paragraph->insertLeafXML(leafCount(), xmlText.c_str());
        }
        else{
            addedCount = m_paragraph->insertUTF8String(leafCount() - 1, m_paragraph->backLeaf().utf8CharOff().size(), text);
        }
        buildTypeset(0, 0);
        return addedCount;
    }

    const auto [prevTX, prevTY] = prevTokenLoc(x, y);
    const auto currLeaf = getToken(x, y)->leaf;
    const auto prevLeaf = getToken(prevTX, prevTY)->leaf;

    size_t addedCount = 0;
    if(prevLeaf == currLeaf){
        if(m_paragraph->leaf(prevLeaf).type() != LEAF_UTF8STR){
            throw fflpanic("only UTF8 leaf can have length great than 1");
        }

        const auto [leafIndex, leafOff] = leafLocInXMLParagraph(x, y);
        addedCount = m_paragraph->insertUTF8String(currLeaf, leafOff, text);
    }
    else{
        if(m_paragraph->leaf(prevLeaf).type() == LEAF_UTF8STR){
            addedCount = m_paragraph->insertUTF8String(prevLeaf, m_paragraph->leaf(prevLeaf).utf8CharOff().size(), text);
        }
        else if(m_paragraph->leaf(currLeaf).type() == LEAF_UTF8STR){
            addedCount = m_paragraph->insertUTF8String(currLeaf, 0, text);
        }
        else{
            addedCount = m_paragraph->insertLeafXML(currLeaf, xmlText.c_str());
        }
    }

    buildTypeset(0, 0);
    return addedCount;
}

XMLTypeset *XMLTypeset::split(int cursorX, int cursorY)
{
    fflassert(cursorLocValid(cursorX, cursorY));
    auto newTpset = new XMLTypeset{m_initArgs};

    if(m_paragraph->empty()){
        return newTpset;
    }

    const auto [leafIndex, cursorInLeaf] = [cursorX, cursorY, this]() -> std::tuple<int, int>
    {
        if(std::tie(cursorX, cursorY) == lastCursorLoc()){
            return {m_paragraph->leafCount() - 1, m_paragraph->leaf(m_paragraph->leafCount() - 1).length()};
        }
        else if(cursorX == lineTokenCount(cursorY)){
            const auto [leaf, off] = leafLocInXMLParagraph(cursorX - 1, cursorY);
            return {leaf, off + 1};
        }
        else{
            return leafLocInXMLParagraph(cursorX, cursorY);
        }
    }();

    const bool copyFullLine = (cursorX == lineTokenCount(cursorY));
    const bool copyLeafTLoc = (cursorInLeaf > 0);

    bool recalcSplitLeaf = false;
    if(m_initArgs.compactLine && copyLeafTLoc && cursorInLeaf < m_paragraph->leaf(leafIndex).length()){
        // newTpset keeps the leaf prefix and its cached maxima
        // check if removed suffix reaches either maximum
        int tokenX;
        int tokenY;

        if(tokenLocValid(cursorX, cursorY)){
            tokenX = cursorX;
            tokenY = cursorY;
        }
        else{
            std::tie(tokenX, tokenY) = nextTokenLoc(cursorX - 1, cursorY);
        }

        const auto &leafInfo = m_leafInfoList.at(leafIndex);
        for(int i = cursorInLeaf; i < m_paragraph->leaf(leafIndex).length(); ++i){
            const auto token = getToken(tokenX, tokenY);
            recalcSplitLeaf |= (token->box.state.h1 == leafInfo.maxH1)
                            || (token->box.state.h2 == leafInfo.maxH2);

            if(i + 1 < m_paragraph->leaf(leafIndex).length()){
                std::tie(tokenX, tokenY) = nextTokenLoc(tokenX, tokenY);
            }
        }
    }

    newTpset->m_lineList    .assign(m_lineList    .begin(), m_lineList    .begin() + cursorY   + (copyFullLine ? 1 : 0));
    newTpset->m_leafInfoList.assign(m_leafInfoList.begin(), m_leafInfoList.begin() + leafIndex + (copyLeafTLoc ? 1 : 0));
    newTpset->m_paragraph.reset(m_paragraph->split(leafIndex, cursorInLeaf));

    m_lineList.clear();
    m_leafInfoList.clear();

    if(!newTpset->empty()){
        const int buildFromY = copyFullLine ? cursorY : std::max<int>(cursorY - 1, 0); // split point can be in middle of first line

        if(recalcSplitLeaf && buildFromY > 0){
            const auto [buildLeafIndex, buildLeafOff] = newTpset->leafLocInXMLParagraph(0, buildFromY);
            newTpset->recalcLeafMaxHk(buildLeafIndex, buildLeafOff);
        }
        newTpset->buildTypeset(0, buildFromY);
    }

    if(empty()){
        resetBoardPixelRegion();
    }
    else{
        buildTypeset(0, 0);
    }

    return newTpset;
}

void XMLTypeset::join(const XMLTypeset &input, bool append)
{
    if(std::addressof(input) == this){
        throw fflpanic("cannot join XMLTypeset with itself");
    }

    if(input.empty()){
        return;
    }

    const int startLine = (append && !empty()) ? (lineCount() - 1) : 0;
    m_paragraph->join(*input.m_paragraph, append);
    buildTypeset(0, startLine);
}

void XMLTypeset::draw(Widget::ROIMap m) const
{
    int dstX = m.x;
    int dstY = m.y;
    int srcX = m.ro->x;
    int srcY = m.ro->y;
    int srcW = m.ro->w;
    int srcH = m.ro->h;

    if(!mathf::rectangleOverlap<int>(srcX, srcY, srcW, srcH, 0, 0, fw(), fh())){
        return;
    }

    const int dstDX = dstX - srcX;
    const int dstDY = dstY - srcY;

    uint32_t fgColorVal = 0;
    uint32_t bgColorVal = 0;

    int lastLeaf = -1;
    for(int line = 0; line < lineCount(); ++line){
        for(int token = 0; token < lineTokenCount(line); ++token){
            const auto tokenPtr = getToken(token, line);
            const auto &leaf = m_paragraph->leaf(tokenPtr->leaf);
            const auto &leafInfo = m_leafInfoList.at(tokenPtr->leaf);

            if(lastLeaf != tokenPtr->leaf){
                fgColorVal  = leaf.  color().value_or(  color());
                bgColorVal  = leaf.bgColor().value_or(bgColor());
                lastLeaf    = tokenPtr->leaf;
            }

            // draw bgColor
            // background can be bigger than tokenbox by W1/W2

            if(colorf::A(bgColorVal)){
                int bgBoxX = tokenPtr->box.state.x - tokenPtr->box.state.w1;
                int bgBoxY = tokenPtr->box.state.y + tokenPtr->box.state.h1 - leafInfo.maxH1;
                int bgBoxW = tokenPtr->box. info.w + tokenPtr->box.state.w1 + tokenPtr->box.state.w2;
                int bgBoxH = leafInfo.maxH1 + leafInfo.maxH2;

                if(mathf::rectangleOverlapRegion(srcX, srcY, srcW, srcH, bgBoxX, bgBoxY, bgBoxW, bgBoxH)){
                    g_sdlDevice->fillRectangle(bgColorVal, bgBoxX + dstDX, bgBoxY + dstDY, bgBoxW, bgBoxH);
                }
            }

            int boxX = tokenPtr->box.state.x;
            int boxY = tokenPtr->box.state.y;
            int boxW = tokenPtr->box.info.w;
            int boxH = tokenPtr->box.info.h;

            if(!mathf::rectangleOverlapRegion(srcX, srcY, srcW, srcH, boxX, boxY, boxW, boxH)){
                continue;
            }

            const int drawDstX = boxX + dstDX;
            const int drawDstY = boxY + dstDY;

            const int dx = boxX - tokenPtr->box.state.x;
            const int dy = boxY - tokenPtr->box.state.y;

            switch(leaf.type()){
                case LEAF_UTF8STR:
                    {
                        if(auto texPtr = g_fontexDB->retrieve(u64KeyXfer(tokenPtr->utf8char.key))){
                            SDLDeviceHelper::EnableTextureModColor enableMod(texPtr, fgColorVal);
                            g_sdlDevice->drawTexture(texPtr, drawDstX, drawDstY, dx, dy, boxW, boxH);
                        }
                        else{
                            g_sdlDevice->drawRectangle(colorf::compColor(bgColorVal), drawDstX, drawDstY, boxW, boxH);
                        }

                        if(g_clientArgParser->drawTokenFrame){
                            g_sdlDevice->drawRectangle(colorf::MAGENTA + colorf::A_SHF(255), drawDstX, drawDstY, boxW, boxH);
                        }
                        break;
                    }
                case LEAF_IMAGE:
                    {
                        break;
                    }
                case LEAF_EMOJI:
                    {
                        if(auto texPtr = g_emojiDB->retrieveElement(tokenPtr->emoji.key, tokenPtr->emoji.frame).texture){
                            SDLDeviceHelper::EnableTextureModColor enableMod(texPtr, Widget::evalU32(m_initArgs.imageMaskColor, nullptr, this));
                            g_sdlDevice->drawTexture(texPtr, drawDstX, drawDstY, dx, dy, boxW, boxH);
                        }
                        else{
                            g_sdlDevice->drawRectangle(colorf::compColor(bgColorVal), drawDstX, drawDstY, boxW, boxH);
                        }
                        break;
                    }
            }

        }
    }

    if(g_clientArgParser->drawBoardFrame){
        g_sdlDevice->drawRectangle(colorf::YELLOW + colorf::A_SHF(255), dstX, dstY, srcW, srcH);
    }
}

void XMLTypeset::update(double fMS)
{
    for(int leafIndex = 0; leafIndex < m_paragraph->leafCount(); ++leafIndex){
        if(m_paragraph->leaf(leafIndex).type() == LEAF_EMOJI){
            const auto [x, y] = leafTokenLoc(leafIndex);
            if(auto pToken = getToken(x, y); pToken->emoji.frameCount > 1){
                if(auto tick = to_uz(pToken->emoji.tick) + to_uz(std::lround(std::max<double>(0, fMS))); tick >= pToken->emoji.delay){
                    // current frame timeout
                    // switch to next frame, but don't jump frame
                    pToken->emoji.tick  = to_u16(std::min<size_t>(tick - pToken->emoji.delay, UINT16_MAX));
                    pToken->emoji.frame = (pToken->emoji.frame + 1) % pToken->emoji.frameCount;
                    pToken->emoji.delay = to_u16(std::clamp<size_t>(g_emojiDB->retrieveElement(pToken->emoji.key, pToken->emoji.frame).delay, 1, UINT16_MAX));
                }
                else{
                    pToken->emoji.tick = to_u16(tick);
                }
            }
        }
    }
}

std::string XMLTypeset::getText() const
{
    std::string plainString;
    for(int i = 0; i < m_paragraph->leafCount(); ++i){
        switch(auto leafType = m_paragraph->leaf(i).type()){
            case LEAF_UTF8STR:
                {
                    plainString += m_paragraph->leaf(i).utf8Text();
                    break;
                }
            case LEAF_IMAGE:
                {
                    plainString += str_printf("\\image{0x%016llx}", to_llu(m_paragraph->leaf(i).imageU64Key()));
                    break;
                }
            case LEAF_EMOJI:
                {
                    plainString += str_printf("\\emoji{0x%016llx}", to_llu(m_paragraph->leaf(i).emojiU32Key()));
                    break;
                }
            default:
                {
                    throw fflpanic("invalid leaf type: {}", leafType);
                }
        }
    }
    return plainString;
}

int XMLTypeset::lineReachMaxX(int argLine, bool strict) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(lineTokenCount(argLine) == 0){
        throw fflpanic("invalie empty line: {}", argLine);
    }

    const auto tokPtr = getLineBackToken(argLine);

    if(tokPtr->box.info.w <= 0){
        throw fflpanic("invalid token width: {}", tokPtr->box.info.w);
    }

    return tokPtr->box.state.x + tokPtr->box.info.w + (strict ? 0 : tokPtr->box.state.w2) - 1;
}

int XMLTypeset::lineReachMaxY(int argLine, bool strict) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }
    return m_lineList[argLine].startY + LineMaxHk(argLine, 2, strict);
}

int XMLTypeset::lineReachMinX(int argLine, bool strict) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(lineTokenCount(argLine) == 0){
        throw fflpanic("invalie empty line: {}", argLine);
    }

    const auto tokPtr = getToken(0, argLine);
    return tokPtr->box.state.x - (strict ? 0 : tokPtr->box.state.w1);
}

int XMLTypeset::lineReachMinY(int argLine, bool strict) const
{
    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }
    return m_lineList[argLine].startY - LineMaxHk(argLine, 1, strict) + 1;
}

int XMLTypeset::LineMaxHk(int argLine, int k, bool strict) const
{
    // nHk = 1: get MaxH1
    // nHk = 2: get MaxH2

    if(!lineValid(argLine)){
        throw fflpanic("invalid line: {}", argLine);
    }

    if(k != 1 && k != 2){
        throw fflpanic("invalid argument k: {}", k);
    }

    std::optional<uint32_t> fontInfoOpt;
    int fontHeightMetric = 0;
    int currMaxHk = 0;

    for(int nIndex = 0; nIndex < lineTokenCount(argLine); ++nIndex){
        const auto tokenPtr = getToken(nIndex, argLine);
        /* */ auto tokenHk  = (k == 1) ? tokenPtr->box.state.h1 : tokenPtr->box.state.h2;

        if(!strict && !m_initArgs.compactLine && m_paragraph->leaf(tokenPtr->leaf).type() == LEAF_UTF8STR){
            const uint32_t fontInfo = utf8f::fontInfoFromU64Key(tokenPtr->utf8char.key);
            if(fontInfoOpt.has_value() && fontInfoOpt.value() == fontInfo){
                // token uses same font as last one
                // reuse the cached info
            }
            else{
                const auto [fontIndex, fontSize, _, _] = utf8f::extractU64Key(tokenPtr->utf8char.key);
                fontInfoOpt = fontInfo;

                if(k == 1){ fontHeightMetric =                   g_fontexDB->fontAscent (fontIndex, fontSize) ; }
                else      { fontHeightMetric = std::max<int>(0, -g_fontexDB->fontDescent(fontIndex, fontSize)); }
            }
            tokenHk = std::max<int>(tokenHk, fontHeightMetric);
        }

        currMaxHk = std::max<int>(currMaxHk, tokenHk);
    }
    return currMaxHk;
}

int XMLTypeset::lineAlign() const
{
    if(maxLineWidth() == 0){
        return LALIGN_LEFT;
    }
    return m_initArgs.lineAlign;
}

std::tuple<int, int> XMLTypeset::locCursor(int xOffPixel, int yOffPixel) const
{
    if(empty()){
        return {0, 0};
    }

    const auto cursorY = [this, yOffPixel]() -> int
    {
        const auto pLine = std::lower_bound(m_lineList.begin(), m_lineList.end(), yOffPixel, [](const auto &parmX, const auto &parmY)
        {
            return parmX.startY < parmY;
        });

        if(pLine == m_lineList.end()){
            return lineCount() - 1;
        }
        return to_d(std::distance(m_lineList.begin(), pLine));
    }();

    if(lineEmpty(cursorY)){
        return {0, cursorY};
    }

    const auto cursorX = [cursorY, xOffPixel, this]() -> int
    {
        const auto iter_begin = m_lineList.at(cursorY).content.begin();
        const auto iter_end   = m_lineList.at(cursorY).content.end();

        const auto pBox = std::lower_bound(iter_begin, iter_end, xOffPixel, [](const auto &parmX, const auto &parmY)
        {
            return parmX.box.state.x < parmY;
        });
        return std::distance(m_lineList.at(cursorY).content.begin(), pBox);
    }();

    return {cursorX, cursorY};
}

int XMLTypeset::cursorLoc2Off(int argCursorX, int argCursorY) const
{
    fflassert(cursorLocValid(argCursorX, argCursorY), argCursorX, argCursorY);
    int off = 0;
    for(int line = 0; line < argCursorY; ++line){
        off += lineTokenCount(line);
    }
    return off + argCursorX;
}

std::tuple<int, int> XMLTypeset::cursorOff2Loc(int argCursorOff) const
{
    if(empty()){
        fflassert(argCursorOff == 0, argCursorOff);
        return firstCursorLoc();
    }

    int line = 0;
    int tokenLeft = argCursorOff;

    for(; line < lineCount(); ++line){
        if(tokenLeft <= lineTokenCount(line)){
            return {tokenLeft, line};
        }
        else{
            tokenLeft -= lineTokenCount(line);
        }
    }

    throw fflvalue(argCursorOff);
}

bool XMLTypeset::locInToken(int xOffPixel, int yOffPixel, const TOKEN *token, bool withPadding, bool withMaxH) const
{
    fflassert(token);
    const auto &leafInfo = m_leafInfoList.at(token->leaf);

    const int startX = token->box.state.x - (withPadding ? (token->box.state.w1                      ) :                 0);
    const int startY = token->box.state.y + (withMaxH    ? (token->box.state.h1 - leafInfo.maxH1     ) :                 0);
    const int boxW   = token->box.info .w + (withPadding ? (token->box.state.w1 + token->box.state.w2) :                 0);
    const int boxH   =                      (withMaxH    ? (leafInfo.maxH1      + leafInfo.maxH2     ) : token->box.info.h);

    return mathf::pointInRectangle(xOffPixel, yOffPixel, startX, startY, boxW, boxH);
}

std::tuple<int, int> XMLTypeset::locToken(int xOffPixel, int yOffPixel, bool withPadding, bool withMaxH) const
{
    if(yOffPixel < 0 || yOffPixel >= fh()){
        return {-1, -1};
    }

    const auto [cursorX, cursorY] = locCursor(xOffPixel, yOffPixel);
    if(!cursorLocValid(cursorX, cursorY)){
        throw fflpanic("invalid cursor location: ({}, {})", cursorX, cursorY);
    }

    for(const int tokenX: {cursorX - 1, cursorX, cursorX + 1}){
        if(!tokenLocValid(tokenX, cursorY)){
            continue;
        }

        if(locInToken(xOffPixel, yOffPixel, getToken(tokenX, cursorY), withPadding, withMaxH)){
            return {tokenX, cursorY};
        }
    }
    return {-1, -1};
}

bool XMLTypeset::blankToken(int x, int y) const
{
    if(!tokenLocValid(x, y)){
        throw fflpanic("invalid token location: x = {}, y = {}", x, y);
    }

    const auto tokenPtr = getToken(x, y);
    const auto &leaf = m_paragraph->leaf(tokenPtr->leaf);

    const auto fnCheckBlank = [](uint64_t u64Key)
    {
        const auto [fontIndex, fontSize, _, codePoint] = utf8f::extractU64Key(u64Key);
        return g_fontexDB->isTransparant(fontIndex, fontSize, codePoint);
    };

    return (leaf.type() == LEAF_UTF8STR) && fnCheckBlank(u64KeyXfer(tokenPtr->utf8char.key));
}

void XMLTypeset::setLineWidth(int lineWidth, const std::array<int, 2> &lineMargin)
{
    fflassert(lineMargin[0] >= 0, lineMargin);
    fflassert(lineMargin[1] >= 0, lineMargin);

    m_initArgs.lineWidth = lineWidth;
    m_initArgs.lineMargin = lineMargin;

    updateGfx();
}

std::tuple<int, int> XMLTypeset::getDefaultFontHk() const
{
    return
    {
                          g_fontexDB->fontAscent (m_initArgs.font.id, m_initArgs.font.size),
        std::max<int>(0, -g_fontexDB->fontDescent(m_initArgs.font.id, m_initArgs.font.size)),
    };
}

std::tuple<int, int> XMLTypeset::getTokenCursorHk(int tokenX, int tokenY) const
{
    return m_leafInfoList.at(getToken(tokenX, tokenY)->leaf).maxHk();
}

int XMLTypeset::getDefaultFontHeight() const
{
    const auto [fontH1, fontH2] = getDefaultFontHk();
    return fontH1 + fontH2;
}
