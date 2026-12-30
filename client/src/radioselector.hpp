#pragma once
#include <cstdint>
#include <optional>
#include <functional>
#include <initializer_list>
#include "widget.hpp"
#include "imageboard.hpp"
#include "trigfxbutton.hpp"

    // |<------width------->|
    //        gap
    //     ->|   |<-
    // +-----+---+----------+              -
    // |     |   |          |              ^
    // | ( ) |   |  Widget  | |            |
    // |     |   |          | v            |
    // +-----+---+----------+ -            |
    // |                    | item space   +- height
    // +-----+---+----------+ -            |
    // |     |   |          | ^            |
    // |     |   |          | |            |
    // | (x) |   |  Widget  |              |
    // |     |   |          |              |
    // |     |   |          |              v
    // +-----+---+----------+              -
    //
    // size in auto-scaling mode
    //

class RadioSelector: public Widget
{
    public:
        using ValGetter   = std::function<const Widget *(const Widget * /* self */                                           )>;
        using ValSetter   = std::function<void          (      Widget * /* self */, Widget * /* child */                     )>;
        using ValOnChange = std::function<void          (      Widget * /* self */, Widget * /* child */, bool /* selected */)>;

    public:
        struct InitArgs final
        {
            Widget::VarDir dir = DIR_UPLEFT;

            Widget::VarInt x = 0;
            Widget::VarInt y = 0;

            int gap       = 5;
            int itemSpace = 5;

            std::initializer_list<Widget::WADPair> itemList {};

            RadioSelector::ValGetter   getter   = nullptr;
            RadioSelector::ValSetter   setter   = nullptr;
            RadioSelector::ValOnChange onChange = nullptr;

            Widget::InstAttrs attrs {};
            Widget::WADPair  parent {};
        };

    private:
        class InternalRadioButton: public TrigfxButton
        {
            using TrigfxButton::TrigfxButton;
        };

    private:
        const int m_gap;
        const int m_itemSpace;

    private:
        Widget *m_selected = nullptr;

    private:
        RadioSelector::ValGetter   m_valGetter;
        RadioSelector::ValSetter   m_valSetter;
        RadioSelector::ValOnChange m_valOnChange;

    private:
        ImageBoard m_imgOff;
        ImageBoard m_imgOn;
        ImageBoard m_imgDown;

    public:
        RadioSelector(RadioSelector::InitArgs);

    public:
        void append(Widget *, bool);

    public:
        const Widget *getter(        ) const;
        void          setter(Widget *);

    public:
        std::optional<size_t> selectedIndex() const;

    public:
        auto foreachRadioButton(std::invocable<Widget *> auto f)
        {
            constexpr bool hasBoolResult = std::is_same_v<std::invoke_result_t<decltype(f), Widget *>, bool>;
            if constexpr (hasBoolResult){
                return foreachChild([&f](Widget *child, bool)
                {
                    if(dynamic_cast<RadioSelector::InternalRadioButton *>(child)){
                        if(f(child)){
                            return true;
                        }
                    }
                    return false;
                });
            }
            else{
                foreachChild([&f](Widget *child, bool)
                {
                    if(dynamic_cast<RadioSelector::InternalRadioButton *>(child)){
                        f(child);
                    }
                });
            }
        }

        auto foreachRadioButton(std::invocable<const Widget *> auto f) const
        {
            constexpr bool hasBoolResult = std::is_same_v<std::invoke_result_t<decltype(f), const Widget *>, bool>;
            if constexpr (hasBoolResult){
                return foreachChild([&f](const Widget *child, bool)
                {
                    if(dynamic_cast<const RadioSelector::InternalRadioButton *>(child)){
                        if(f(child)){
                            return true;
                        }
                    }
                    return false;
                });
            }
            else{
                foreachChild([&f](const Widget *child, bool)
                {
                    if(dynamic_cast<const RadioSelector::InternalRadioButton *>(child)){
                        f(child);
                    }
                });
            }
        }

        auto foreachRadioWidget(std::invocable<Widget *> auto f)
        {
            constexpr bool hasBoolResult = std::is_same_v<std::invoke_result_t<decltype(f), Widget *>, bool>;
            if constexpr (hasBoolResult){
                return foreachRadioButton([&f](Widget *button)
                {
                    return f(getRadioWidget(button));
                });
            }
            else{
                foreachRadioButton([&f](Widget *button)
                {
                    f(getRadioWidget(button));
                });
            }
        }

        auto foreachRadioWidget(std::invocable<const Widget *> auto f) const
        {
            constexpr bool hasBoolResult = std::is_same_v<std::invoke_result_t<decltype(f), const Widget *>, bool>;
            if constexpr (hasBoolResult){
                return foreachRadioButton([&f](const Widget *button)
                {
                    return f(getRadioWidget(button));
                });
            }
            else{
                foreachRadioButton([&f](const Widget *button)
                {
                    f(getRadioWidget(button));
                });
            }
        }

    public:
        static Widget *getRadioWidget(Widget *button)
        {
            fflassert(button);
            fflassert(dynamic_cast<RadioSelector::InternalRadioButton *>(button));
            return button->data().has_value() ? std::any_cast<Widget *>(button->data()) : nullptr;
        }

        static const Widget *getRadioWidget(const Widget *button)
        {
            fflassert(button);
            fflassert(dynamic_cast<const RadioSelector::InternalRadioButton *>(button));
            return button->data().has_value() ? std::any_cast<Widget *>(button->data()) : nullptr;
        }
};
