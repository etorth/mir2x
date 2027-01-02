#include <utility>
#include "widget.hpp"
#include "colorf.hpp"
#include "utf8f.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "gui/controlboard/controlboard.hpp"
#include "inputstringboard.hpp"

extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;

InputStringBoard::InputStringBoard(InputStringBoard::InitArgs args)
    : Widget
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),

          .attrs
          {
              .inst = std::move(args.attrs),
          },
          .parent = std::move(args.parent),
      }}

    , m_bg
      {{
          .texLoadFunc = [](const Widget *)
          {
              return g_progUseDB->retrieve(0X07000000);
          },

          .blendMode = SDL_BLENDMODE_BLEND,
      }}

    , m_bgUp
      {{
          .getter = &m_bg,
          .vr
          {
              0,
              0,
              358,
              90,
          },

          .parent{this},
      }}

    , m_bgMiddle
      {{
          .y = [this]{ return m_bgUp.dy() + m_bgUp.h(); },

          .w = 358,
          .h = 0, // setup after m_flex is initialized

          .getter = &m_bg,
          .vro
          {
              0,
              90,
              358,
              80,
          },

          .parent{this},
      }}

    , m_bgDown
      {{
          .y = [this]{ return m_bgMiddle.dy() + m_bgMiddle.h(); },

          .getter = &m_bg,
          .vr
          {
              0,
              170,
              358,
              98,
          },

          .parent{this},
      }}

    , m_textInfo
      {{
          .lineWidth = 300,
          .lineAlign = LALIGN_JUSTIFY,
      }}

    , m_textInfoInk
      {{
          .w = [this]{ return m_textInfo.pw(); },
          .h = [this]{ return m_textInfo. h(); },

          .childList
          {
              {
                  .widget = &m_textInfo,
                  .x = [this]{ return -m_textInfo.px(); },
              },
          },

          .attrs
          {
              .inst
              {
                  .show = [this]{ return !m_textInfo.empty(); },
              },
          },
      }}

    , m_flex
      {{
          .dir = DIR_NONE,

          .x = [this]{ return w() / 2; },
          .y = [this]{ return m_bgMiddle.dy() + m_bgMiddle.h() / 2; }, // the dark area of 0X07000000

          .v = true,
          .align = ItemAlign::CENTER,

          .itemSpace = 10,
          .childList
          {
              {&m_textInfoInk, false},
          },

          .parent{this},
      }}

    , m_inputBg
      {{
          .x = 22,
          .y = [this]{ return m_bgDown.dy() + 55; },

          .w = 315,
          .h = 23,

          .drawFunc = [](const Widget *self, int drawDstX, int drawDstY)
          {
              g_sdlDevice->fillRectangle(colorf::WHITE + colorf::A_SHF(32), drawDstX, drawDstY, self->w(), self->h());
          },

          .parent{this},
      }}

    , m_input
      {{
          .x = [this]{ return m_inputBg.dx(); },
          .y = [this]{ return m_inputBg.dy(); },

          .w = [this]{ return m_inputBg.w(); },
          .h = [this]{ return m_inputBg.h(); },

          .align = DIR_NONE,
          .enableIME = [this]{ return m_ime; },

          .onCR = [this]
          {
              setShow(false); // before the callback, it may open the next prompt
              acceptInput();
          },

          .codeXfer = [security = args.security, codeMask = utf8f::str2code("*")](uint32_t codePoint)
          {
              return security ? codeMask : codePoint;
          },

          .parent{this},
      }}

    , m_yesButton
      {{
          .texAniOpt = 0X07000001,
          .onTrigger = [this](Widget *, int)
          {
              setShow(false); // before the callback, it may open the next prompt
              acceptInput();
          },
      }}

    , m_nopButton
      {{
          .texAniOpt = 0X07000004,
          .onTrigger = [this](Widget *, int)
          {
              setShow(false); // before the callback, it may open the next prompt
              rejectInput();
          },
      }}

    , m_buttonFlex
      {{
          .dir = DIR_UP,

          .x = [this]{ return w() / 2; },
          .y = [this]{ return m_bgDown.dy() + 20; },

          .v = false,
          .align = ItemAlign::CENTER,
          .itemSpace = 60,

          .childList
          {
              {&m_yesButton, false},
              {&m_nopButton, false},
          },

          .parent{this},
      }}
{
    setShow(false);
    setSize([this]{ return m_bg.w(); },
            [this]{ return m_bgDown.dy() + m_bgDown.h(); });

    m_bgMiddle.setH([this]{ return std::max<int>(m_flex.h(), 80); });

    m_yesButton.setShow([this]{ return static_cast<bool>(m_onAccept) || !m_onReject; });
    m_nopButton.setShow([this]{ return static_cast<bool>(m_onReject)               ; });

    m_inputBg.setShow([this]
    {
        return m_input.focus();
    });
}

void InputStringBoard::acceptInput()
{
    const std::string fullInput = m_input.getRawString();
    const auto inputPos = fullInput.find_first_not_of(" \n\r\t");
    const std::string realInput = (inputPos == std::string::npos) ? "" : fullInput.substr(inputPos);

    // reset before the callback
    // it may open the next prompt, which should not cancel the one just answered

    const auto onAccept = std::exchange(m_onAccept, nullptr);
    resetPrompt();

    if(onAccept){
        onAccept(to_u8rawstr(realInput));
    }
}

void InputStringBoard::rejectInput()
{
    const auto onReject = std::exchange(m_onReject, nullptr);
    resetPrompt();

    if(onReject){
        onReject();
    }
}

void InputStringBoard::resetPrompt()
{
    m_input.clear();
    m_input.setFocus(false);
    m_input.setValidateFunc({});

    m_modal = false;
    m_ownerID = 0;

    m_onAccept = nullptr;
    m_onReject = nullptr;
    m_onCancel = nullptr;
    m_onChoiceChange = nullptr;
}

void InputStringBoard::cancelPending()
{
    const auto onCancel = std::exchange(m_onCancel, nullptr);
    resetPrompt();

    if(onCancel){
        m_cancelling = true;
        onCancel();
        m_cancelling = false;
    }
}

void InputStringBoard::dismiss(const Widget *owner)
{
    fflassert(owner);
    if(m_ownerID == owner->id()){
        setShow(false);
        cancelPending();
    }
}

void InputStringBoard::resetChoice()
{
    if(m_choice){
        m_flex.removeItem(m_choice->id(), true);
        m_choice = nullptr;
    }
}

void InputStringBoard::buildChoice(const std::vector<std::u8string> &choiceList, std::optional<size_t> selectedIndex)
{
    resetChoice();
    if(choiceList.empty()){
        return;
    }

    if(selectedIndex){
        selectedIndex = std::min<size_t>(*selectedIndex, choiceList.size() - 1);
    }

    m_choice = new RadioSelector
    {{
        .onChange = [this](Widget *, Widget *child, bool selected)
        {
            if(!selected){
                return;
            }

            size_t index = 0;
            bool found = false;
            m_choice->foreachRadioWidget([&index, &found, child](const Widget *widget)
            {
                if(widget == child){
                    found = true;
                    return true;
                }
                index++;
                return false;
            });

            if(found && m_onChoiceChange){
                m_onChoiceChange(index);
            }
        },

        .attrs
        {
            .moveOnFocus = false,
        },
    }};

    for(size_t i = 0; i < choiceList.size(); ++i){
        auto choiceBoard = new LayoutBoard
        {{
            .initXML = to_cstr(choiceList[i]),
        }};

        m_choice->append(choiceBoard, true);
        if(selectedIndex && i == *selectedIndex){
            m_choice->setter(choiceBoard);
        }
    }
    m_flex.addItem(m_choice, true);
}

void InputStringBoard::waitInput(InputStringBoard::WaitInputArgs args)
{
    fflassert(!m_cancelling, "onCancel can't open a prompt");
    cancelPending();

    resetChoice();
    m_textInfo.loadXML(to_cstr(args.layoutString), 0);
    m_onAccept = std::move(args.onAccept);
    m_onReject = std::move(args.onReject);
    m_onCancel = std::move(args.onCancel);
    m_ownerID = args.owner ? args.owner->id() : 0;
    m_modal = args.modal;
    m_ime = args.security ? IME_DISABLE : args.ime;

    m_input.setShow(true);
    m_input.setActive(true);
    m_input.setValidateFunc(std::move(args.validate));
    if(args.security){
        m_input.setCodeXferFunc([maskCode = utf8f::str2code("*")](uint32_t){ return maskCode; });
    } else {
        m_input.setCodeXferFunc(nullptr);
    }

    clear();
    setShow(true);

    // focus the input line, not the board
    // otherwise the keys typed before the player clicks the line go to the game, e.g. a digit consumes a quick access item
    m_input.setFocus(true);
}

void InputStringBoard::waitChoice(InputStringBoard::WaitChoiceArgs args)
{
    fflassert(!args.layoutString.empty() || !args.choiceList.empty());

    fflassert(!m_cancelling, "onCancel can't open a prompt");
    cancelPending();

    if(args.layoutString.empty()){
        m_textInfo.clear();
    }
    else{
        m_textInfo.loadXML(to_cstr(args.layoutString), 0);
    }

    buildChoice(args.choiceList, args.selectedIndex);

    if(args.onAccept){
        m_onAccept = [onAccept = std::move(args.onAccept), this](std::u8string)
        {
            if(m_choice){
                if(const auto selectedIndex = m_choice->selectedIndex()){
                    onAccept(*selectedIndex);
                }
            }
            else{
                onAccept(0);
            }
        };
    }
    else{
        m_onAccept = nullptr;
    }
    m_onReject = std::move(args.onReject);
    m_onCancel = std::move(args.onCancel);
    m_onChoiceChange = std::move(args.onChoiceChange);
    m_ownerID = args.owner ? args.owner->id() : 0;
    m_modal = args.modal;

    clear();
    m_input.setFocus(false);
    m_input.setActive(false);
    m_input.setShow(false);
    m_input.setValidateFunc({});

    setShow(true);
    setFocus(true);
}

void InputStringBoard::updateChoices(std::vector<std::u8string> choiceList, std::optional<size_t> selectedIndex)
{
    buildChoice(choiceList, selectedIndex);
}
