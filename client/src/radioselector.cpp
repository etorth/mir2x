#include "progusedb.hpp"
#include "trigfxbutton.hpp"
#include "radioselector.hpp"

extern ProgUseDB *g_progUseDB;

RadioSelector::RadioSelector(RadioSelector::InitArgs args)
    : Widget
      {{
          .dir = std::move(args.dir),

          .x = std::move(args.x),
          .y = std::move(args.y),
          .w = std::nullopt,
          .h = std::nullopt,

          .attrs
          {
              .inst = std::move(args.attrs),
          },
          .parent = std::move(args.parent),
      }}

    , m_gap(std::max<int>(0, args.gap))
    , m_itemSpace(std::max<int>(0, args.itemSpace))

    , m_valGetter(std::move(args.getter))
    , m_valSetter(std::move(args.setter))
    , m_valOnChange(std::move(args.onChange))

    , m_imgOff  {{.w=16, .h=16, .texLoadFunc=[](const Widget *){ return g_progUseDB->retrieve(0X00000370, 0); }, .modColor=colorf::WHITE_A255}}
    , m_imgOn   {{.w=16, .h=16, .texLoadFunc=[](const Widget *){ return g_progUseDB->retrieve(0X00000370, 1); }, .modColor=colorf::  RED_A255}}
    , m_imgDown {{.w=16, .h=16, .texLoadFunc=[](const Widget *){ return g_progUseDB->retrieve(0X00000370, 2); }, .modColor=colorf::WHITE_A255}}

{
    for(const auto &[widget, autoDelete]: args.itemList){
        append(widget, autoDelete);
    }
}

void RadioSelector::append(Widget *widget, bool autoDelete)
{
    // compute before creating the button
    // it is created with .parent{this}, so it would count in hasChild() and h()
    const auto offsetY = hasChild() ? (h() + m_itemSpace) : 0;

    auto button = new RadioSelector::InternalRadioButton
    {{
        .gfxList
        {
            &m_imgOff,
            &m_imgOn,
            &m_imgDown,
        },

        .onTrigger = [this](Widget *selfButton, int)
        {
            setter(getRadioWidget(selfButton));
            foreachRadioButton([selfButton, this](Widget *button)
            {
                if(selfButton != button){
                    dynamic_cast<TrigfxButton *>(button)->setOff();
                }

                if(m_valOnChange){
                    m_valOnChange(this, getRadioWidget(button), selfButton == button);
                }
            });
        },

        .onClickDone = false,
        .radioMode = true,

        .attrs
        {
            .data = std::make_any<Widget *>(widget),
        },
        .parent{this},
    }};

    if(getter() == widget){
        button->setDown();
    }
    else{
        button->setOff();
    }

    const auto startX = 0;
    const auto startY = offsetY + std::max<int>(button->h(), widget->h()) / 2;

    addChildAt(button, DIR_LEFT, startX                      , startY, true);
    addChildAt(widget, DIR_LEFT, startX + button->w() + m_gap, startY, autoDelete);
}

const Widget *RadioSelector::getter() const
{
    if(m_valGetter){
        return m_valGetter(this);
    }
    else{
        return m_selected;
    }
}

void RadioSelector::setter(Widget *selected)
{
    if(!m_valGetter){
        m_selected = selected;
    }

    if(m_valSetter){
        m_valSetter(this, selected);
    }

    const auto selectedWidget = getter();
    foreachRadioButton([selectedWidget](Widget *button)
    {
        if(getRadioWidget(button) == selectedWidget){
            dynamic_cast<TrigfxButton *>(button)->setDown();
        }
        else{
            dynamic_cast<TrigfxButton *>(button)->setOff();
        }
    });
}

std::optional<size_t> RadioSelector::selectedIndex() const
{
    const auto selectedWidget = getter();
    if(!selectedWidget){
        return std::nullopt;
    }

    std::optional<size_t> selected;
    size_t index = 0;

    foreachRadioWidget([&index, &selected, selectedWidget](const Widget *widget)
    {
        if(widget == selectedWidget){
            selected = index;
            return true;
        }

        index++;
        return false;
    });
    return selected;
}
