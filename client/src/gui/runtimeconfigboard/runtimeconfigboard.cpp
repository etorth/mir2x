#include <any>
#include <memory>
#include "luaf.hpp"
#include "client.hpp"
#include "imeboard.hpp"
#include "dbcomid.hpp"
#include "progusedb.hpp"
#include "sdldevice.hpp"
#include "clientargparser.hpp"
#include "itembox.hpp"
#include "textboard.hpp"
#include "radioselector.hpp"
#include "soundeffectdb.hpp"
#include "processrun.hpp"
#include "inventoryboard.hpp"
#include "fontselector.hpp"
#include "gui/runtimeconfigboard/dropitemruleboard.hpp"

extern Client *g_client;
extern ProgUseDB *g_progUseDB;
extern SDLDevice *g_sdlDevice;
extern ClientArgParser *g_clientArgParser;

RuntimeConfigBoard::RuntimeConfigBoard(int argX, int argY, int argW, int argH, ProcessRun *proc, Widget *argParent, bool argAutoDelete)
    : Widget
      {{
           .x = argX,
           .y = argY,
           .w = argW,
           .h = argH,

           .parent
           {
               .widget = argParent,
               .autoDelete = argAutoDelete,
           }
       }}

    , m_frameBoard
      {{
          .w = argW,
          .h = argH,
          .parent{this},
      }}

    , m_leftMenuBackground
      {{
          .x = 30,
          .y = 30,
          .w = 80,
          .h = argH - 30 * 2,

          .drawFunc = [](const Widget *widgetPtr, int drawDstX, int drawDstY)
          {
              g_sdlDevice->fillRectangle(                             colorf::A_SHF(128), drawDstX, drawDstY, widgetPtr->w(), widgetPtr->h(), 10);
              g_sdlDevice->drawRectangle(colorf::RGB(231, 231, 189) + colorf::A_SHF(100), drawDstX, drawDstY, widgetPtr->w(), widgetPtr->h(), 10);
          },

          .parent{this},
      }}

    , m_leftMenu
      {{
          .dir = DIR_NONE,

          .x = m_leftMenuBackground.dx() + m_leftMenuBackground.w() / 2,
          .y = m_leftMenuBackground.dy() + m_leftMenuBackground.h() / 2,

          .lineWidth = to_dround(m_leftMenuBackground.w() * 0.7),
          .onClickText = [this](const std::unordered_map<std::string, std::string> &attrList, int event)
          {
              if(event == BEVENT_RELEASE){
                  if(const auto id = LayoutBoard::findAttrValue(attrList, "id", nullptr)){
                      for(const auto &[label, page]: std::initializer_list<std::tuple<const char8_t *, Widget *>>
                      {
                          {u8"系统", &m_pageSystem},
                          {u8"社交", &m_pageSocial},
                          {u8"游戏", &m_pageGameConfig},
                          {u8"排名", &m_pageRanking},
                      }){
                          page->setShow(to_sv(id) == to_rawcstr(label));
                      }

                      if(to_sv(id) == to_rawcstr(u8"排名")){
                          for(const auto type: {RANKING_LEVEL, RANKING_GOLD}){
                              g_client->send({CM_QUERYRANKING, CMQueryRanking{.type = static_cast<uint8_t>(type)}});
                          }
                      }
                  }
              }
          },

          .parent{this},
      }}

    , m_pageSystem_frameRate
      {{
          .label
          {
              .text = u8"刷新率",
              .w = 40,
          },

          .title
          {
              .gfxWidget
              {
                  .widget = new TextBoard
                  {{
                      .textFunc = [this]
                      {
                          return std::to_string(SDRuntimeConfig_getConfig<RTCFG_刷新率>(m_sdRuntimeConfig));
                      },
                  }},

                  .autoDelete = true,
              },

              .w = 80,
              .h = 24,
          },

          .itemList
          {
              {{new LabelBoard{{.label = u8"30       ", .attrs{.data = 30}}}, true}},
              {{new LabelBoard{{.label = u8"40       ", .attrs{.data = 40}}}, true}},
              {{new LabelBoard{{.label = u8"50       ", .attrs{.data = 50}}}, true}},
              {{new LabelBoard{{.label = u8"60       ", .attrs{.data = 60}}}, true}},
          },

          .onClick = [this](Widget *widget)
          {
              SDRuntimeConfig_setConfig<RTCFG_刷新率>(m_sdRuntimeConfig, std::any_cast<int>(widget->data()));
              reportRuntimeConfig<RTCFG_刷新率>();
          },
      }}

    , m_pageSystem_resolution
      {{
          .label
          {
              .text = u8"分辨率",
              .w = 40,
          },

          .title
          {
              .gfxWidget
              {
                  .widget = new TextBoard
                  {{
                      .textFunc = []
                      {
                          if(g_sdlDevice->getWindowFullscreen()){
                              return std::string("全屏");
                          }

                          if(g_sdlDevice->getWindowMaximized()){
                                return std::string("最大化");
                          }

                          const auto [logicalW, logicalH] = g_sdlDevice->getWindowLogicalSize();
                          return std::format("{}×{}", logicalW, logicalH);
                      },
                  }},

                  .autoDelete = true,
              },

              .w = 80,
              .h = 24,
          },

          .itemList
          {
              {{new LabelBoard{{.label = u8"800×600  ", .attrs{.data = std::tuple<int, int>( 800, 600)}}}, true}},
              {{new LabelBoard{{.label = u8"960×600  ", .attrs{.data = std::tuple<int, int>( 960, 600)}}}, true}},
              {{new LabelBoard{{.label = u8"1024×768 ", .attrs{.data = std::tuple<int, int>(1024, 768)}}}, true}},
              {{new LabelBoard{{.label = u8"1280×720 ", .attrs{.data = std::tuple<int, int>(1280, 720)}}}, true}},
              {{new LabelBoard{{.label = u8"1280×768 ", .attrs{.data = std::tuple<int, int>(1280, 768)}}}, true}},
              {{new LabelBoard{{.label = u8"1280×800 ", .attrs{.data = std::tuple<int, int>(1280, 800)}}}, true}},
          },

          .onClick = [this](Widget *widget)
          {
              if(g_sdlDevice->getWindowFullscreen() || g_sdlDevice->getWindowMaximized()){
                  return; // button should be deactivated
              }

              const auto logicalSize = std::any_cast<std::tuple<int, int>>(widget->data());

              fflassert(std::get<0>(logicalSize) >= SDLDevice::WINDOW_MIN_LOGICAL_W, logicalSize);
              fflassert(std::get<1>(logicalSize) >= SDLDevice::WINDOW_MIN_LOGICAL_H, logicalSize);

              // RTCFG_WINDOWRESOLUTION can be updated here, because SDL_SetRenderLogicalPresentation() is sync
              // delay it to onWindowChanged(), because resolution change causes window resizing which triggers SDL_SetWindowSize()
              g_sdlDevice->scaleWindow(logicalSize, SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig));
          },
      }}

    , m_pageSystem_scale
      {{
          .label
          {
              .text = u8"缩放比",
              .w = 40,
          },

          .title
          {
              .gfxWidget
              {
                  .widget = new TextBoard
                  {{
                      .textFunc = [this]
                      {
                          if(const auto scale = SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig); scale.has_value()){
                              return str_printf("%.2f", scale.value());
                          }
                          return std::string("禁用");
                      },
                  }},

                  .autoDelete = true,
              },

              .w = 80,
              .h = 24,
          },

          .itemList
          {
              // support minimal ratio 0.75, because SDLDevice::WINDOW_MIN_LOGICAL_W / SDLDevice::WINDOW_INIT_W is 0.75
              // less than this the SDL_SetWindowSize() call will be ignored

              // can support even smaller ratio but not quite useful
              // and too small windows size can trigger assertions for geometry calculation

              {{new LabelBoard{{.label = u8"禁用     ", .attrs{.data = std::optional<float>(     )}}}, true}},
              {{new LabelBoard{{.label = u8"0.75     ", .attrs{.data = std::optional<float>(0.75f)}}}, true}},
              {{new LabelBoard{{.label = u8"1.00     ", .attrs{.data = std::optional<float>(1.00f)}}}, true}},
              {{new LabelBoard{{.label = u8"1.25     ", .attrs{.data = std::optional<float>(1.25f)}}}, true}},
              {{new LabelBoard{{.label = u8"1.50     ", .attrs{.data = std::optional<float>(1.50f)}}}, true}},
              {{new LabelBoard{{.label = u8"1.75     ", .attrs{.data = std::optional<float>(1.75f)}}}, true}},
              {{new LabelBoard{{.label = u8"2.00     ", .attrs{.data = std::optional<float>(2.00f)}}}, true}},
              {{new LabelBoard{{.label = u8"2.50     ", .attrs{.data = std::optional<float>(2.50f)}}}, true}},
              {{new LabelBoard{{.label = u8"3.00     ", .attrs{.data = std::optional<float>(3.00f)}}}, true}},
              {{new LabelBoard{{.label = u8"3.50     ", .attrs{.data = std::optional<float>(3.50f)}}}, true}},
              {{new LabelBoard{{.label = u8"4.00     ", .attrs{.data = std::optional<float>(4.00f)}}}, true}},
          },

          .onClick = [this](Widget *widget)
          {
              const auto scale = g_sdlDevice->clampedScale(std::any_cast<std::optional<float>>(widget->data()));

              SDRuntimeConfig_setConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig, scale);
              reportRuntimeConfig<RTCFG_WINDOWSCALE>();

              if(g_sdlDevice->getWindowFullscreen()){
                  g_sdlDevice->scaleFullscreen(scale);
              }
              else if(g_sdlDevice->getWindowMaximized()){
                  g_sdlDevice->scaleMaximized(scale);
              }
              else{
                  g_sdlDevice->scaleWindow(g_sdlDevice->getWindowLogicalSize(), scale);
              }
          },
      }}

    , m_pageSystem_ime
      {{
          .label
          {
              .text = u8"输入法",
              .w = 40,
          },

          .title
          {
              .gfxWidget
              {
                  .widget = new TextBoard
                  {{
                      .textFunc = [this] -> const char *
                      {
                          switch(SDRuntimeConfig_getConfig<RTCFG_IME>(m_sdRuntimeConfig)){
                              case IME_DISABLE: return "禁用";
                              case IME_EMBEDED: return "使用内置输入法";
                              case IME_SYSTEM : return "使用系统输入法";
                              default         : std::unreachable();
                          }
                      },
                  }},

                  .autoDelete = true,
              },

              .w = 120,
              .h = 24,
          },

          .itemList
          {
              {{new LabelBoard{{.label = u8"禁用"          , .attrs{.data = static_cast<int>(IME_DISABLE)}}}, true}},
              {{new LabelBoard{{.label = u8"使用内置输入法", .attrs{.data = static_cast<int>(IME_EMBEDED)}}}, true}},
              {{new LabelBoard{{.label = u8"使用系统输入法", .attrs{.data = static_cast<int>(IME_SYSTEM )}}}, true}},
          },

          .onClick = [this](Widget *widget)
          {
              SDRuntimeConfig_setConfig<RTCFG_IME>(m_sdRuntimeConfig, static_cast<IMEType>(std::any_cast<int>(widget->data())));
              reportRuntimeConfig<RTCFG_IME>();
          },
      }}

    , m_pageSystem_musicSlider
      {
          DIR_UPLEFT,
          0,
          0,

          u8"音乐音量",
          60,

          1,
          80,

          [this](float val)
          {
              SDRuntimeConfig_setConfig<RTCFG_BGMVALUE>(m_sdRuntimeConfig, val);
              reportRuntimeConfig<RTCFG_BGMVALUE>();
              applyAudioConfig();
          },
      }

    , m_pageSystem_soundEffectSlider
      {
          DIR_UPLEFT,
          0,
          0,

          u8"声效音量",
          60,

          1,
          80,

          [this](float val)
          {
              SDRuntimeConfig_setConfig<RTCFG_SEFFVALUE>(m_sdRuntimeConfig, val);
              reportRuntimeConfig<RTCFG_SEFFVALUE>();
              applyAudioConfig();
          },
      }

    , m_pageSystem
      {
          DIR_UPLEFT,
          m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30,
          m_leftMenuBackground.dy() + 10,

          w() - (m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30) - 50,
          20,

          {
              {
                  u8"系统",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {&m_pageSystem_frameRate , DIR_UPLEFT, 0,   0, false},
                          {&m_pageSystem_resolution, DIR_UPLEFT, 0,  30, false},
                          {&m_pageSystem_scale     , DIR_UPLEFT, 0,  60, false},
                          {&m_pageSystem_ime       , DIR_UPLEFT, 0,  90, false},

                          {new CheckLabel
                          {{
                              .label
                              {
                                  .text=u8"全屏显示",
                              },

                              .getter=[]
                              {
                                  return g_sdlDevice->getWindowFullscreen();
                              },

                              .setter=[](bool value)
                              {
                                  g_sdlDevice->flipWindowFullscreen(value);
                              },
                          }},
                          DIR_UPLEFT, 0, 135, true},

                          {new CheckLabel
                          {{
                              .label
                              {
                                  .text=u8"显示FPS",
                              },

                              .getter=[this]
                              {
                                  return SDRuntimeConfig_getConfig<RTCFG_SHOWFPS>(m_sdRuntimeConfig);
                              },

                              .setter=[this](bool value)
                              {
                                  SDRuntimeConfig_setConfig<RTCFG_SHOWFPS>(m_sdRuntimeConfig, value);
                              },

                              .onChange=[this](bool)
                              {
                                  reportRuntimeConfig<RTCFG_SHOWFPS>();
                              },
                          }},
                          DIR_UPLEFT, 0, 160, true},

                          {new CheckLabel
                          {{
                              .label
                              {
                                  .text = u8"背景音乐",
                              },

                              .getter = [this]
                              {
                                  return SDRuntimeConfig_getConfig<RTCFG_BGM>(m_sdRuntimeConfig);
                              },

                              .setter = [this](bool value)
                              {
                                  SDRuntimeConfig_setConfig<RTCFG_BGM>(m_sdRuntimeConfig, value);
                              },

                              .onChange = [this](bool)
                              {
                                  applyAudioConfig();
                                  reportRuntimeConfig<RTCFG_BGM>();
                              },

                              .attrs
                              {
                                  .active = []{ return !g_clientArgParser->disableAudio; },
                              },
                          }},
                          DIR_UPLEFT, 0, 195, true},

                          {&m_pageSystem_musicSlider, DIR_UPLEFT, 0, 220, false},

                          {new CheckLabel
                          {{
                              .label
                              {
                                  .text = u8"动作声效",
                              },

                              .getter = [this]
                              {
                                  return SDRuntimeConfig_getConfig<RTCFG_SEFF>(m_sdRuntimeConfig);
                              },

                              .setter = [this](bool value)
                              {
                                  SDRuntimeConfig_setConfig<RTCFG_SEFF>(m_sdRuntimeConfig, value);
                              },

                              .onChange = [this](bool)
                              {
                                  applyAudioConfig();
                                  reportRuntimeConfig<RTCFG_SEFF>();
                              },

                              .attrs
                              {
                                  .active = []{ return !g_clientArgParser->disableAudio; },
                              },
                          }},
                          DIR_UPLEFT, 0, 255, true},

                          {&m_pageSystem_soundEffectSlider, DIR_UPLEFT, 0, 280, false},
                      },
                  }},
                  true,
              },

              {
                  u8"外观",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {
                              .widget = new FontSelector
                              {{
                                  .runProc = proc,
                              }},
                              .autoDelete = true,
                          }
                      },
                  }},
                  true,
              },
          },

          this,
          false,
      }

    , m_pageSocial
      {
          DIR_UPLEFT,
          m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30,
          m_leftMenuBackground.dy() + 10,

          w() - (m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30) - 50,
          20,

          {
              {
                  u8"社交",
                  new ItemBox
                  {{
                      .v = false,

                      .childList
                      {
                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"允许私聊"        }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许私聊        >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许私聊        >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许私聊>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许白字聊天"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许白字聊天    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许白字聊天    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许白字聊天>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许地图聊天"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许地图聊天    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许地图聊天    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许地图聊天>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许行会聊天"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许行会聊天    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许行会聊天    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许行会聊天>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许全服聊天"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许全服聊天    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许全服聊天    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许全服聊天>(); }}}, true},
                              },
                          }}, true},

                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"允许加入队伍"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许加入队伍    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许加入队伍    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许加入队伍>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许加入行会"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许加入行会    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许加入行会    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许加入行会>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许回生术"      }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许回生术      >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许回生术      >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许回生术>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许天地合一"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许天地合一    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许天地合一    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许天地合一>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许交易"        }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许交易        >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许交易        >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许交易>(); }}}, true},
                              },
                          }}, true},

                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"允许添加好友"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许添加好友    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许添加好友    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许添加好友>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许行会召唤"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许行会召唤    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许行会召唤    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许行会召唤>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许行会杀人提示"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许行会杀人提示>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许行会杀人提示>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许行会杀人提示>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许拜师"        }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许拜师        >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许拜师        >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许拜师>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"允许好友上线提示"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_允许好友上线提示>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_允许好友上线提示>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_允许好友上线提示>(); }}}, true},
                              },
                          }}, true},
                      },
                  }},
                  true,
              },

              {
                  u8"好友",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {new LabelBoard
                          {{
                              .label = u8"当加我为好友时：",
                              .font
                              {
                                  .id = 1,
                                  .size = 12,
                              },

                          }}, DIR_UPLEFT, 0, 0, true},

                          {new RadioSelector
                          {
                              DIR_UPLEFT, // ignored
                              0,
                              0,

                              5,
                              5,

                              {
                                  {new LabelBoard{{.label = u8"允许任何人加我微好友", .attrs{.data = to_d(FR_ACCEPT)}}}, true},
                                  {new LabelBoard{{.label = u8"拒绝任何人加我为好友", .attrs{.data = to_d(FR_REJECT)}}}, true},
                                  {new LabelBoard{{.label = u8"好友申请验证"        , .attrs{.data = to_d(FR_VERIFY)}}}, true},
                              },

                              [this](const Widget *radioSelector)
                              {
                                  const Widget *selectedWidget = nullptr;
                                  const auto val = SDRuntimeConfig_getConfig<RTCFG_好友申请>(m_sdRuntimeConfig);

                                  dynamic_cast<const RadioSelector *>(radioSelector)->foreachRadioWidget([&selectedWidget, val](const Widget *widget)
                                  {
                                      if(widget && (std::any_cast<int>(widget->data()) == val)){
                                          selectedWidget = widget;
                                          return true;
                                      }
                                      return false;
                                  });

                                  return selectedWidget;
                              },

                              [this](Widget *, Widget *radioWidget)
                              {
                                  SDRuntimeConfig_setConfig<RTCFG_好友申请>(m_sdRuntimeConfig, std::any_cast<int>(radioWidget->data()));
                                  reportRuntimeConfig<RTCFG_好友申请>();
                              },

                          }, DIR_UPLEFT, 0, 20, true},
                      },
                  }},
                  true,
              },
          },

          this,
          false,
      }

    , m_pageGameConfig
      {
          DIR_UPLEFT,
          m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30,
          m_leftMenuBackground.dy() + 10,

          w() - (m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30) - 50,
          20,

          {
              {
                  u8"常用",
                  new ItemBox
                  {{
                      .v = false,

                      .childList
                      {
                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"强制攻击"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_强制攻击    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_强制攻击    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_强制攻击    >(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"显示体力变化"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示体力变化>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示体力变化>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示体力变化>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"满血隐藏血条"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_满血隐藏血条>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_满血隐藏血条>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_满血隐藏血条>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"显示血条"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示血条    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示血条    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示血条    >(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"数字显血"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_数字显血    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_数字显血    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_数字显血    >(); }}}, true},
                              },
                          }}, true},

                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"综合数字显示"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_综合数字显示>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_综合数字显示>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_综合数字显示>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"标记攻击目标"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_标记攻击目标>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_标记攻击目标>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_标记攻击目标>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"单击解除锁定"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_单击解除锁定>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_单击解除锁定>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_单击解除锁定>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"显示BUFF图标"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示BUFF图标>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示BUFF图标>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示BUFF图标>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"显示BUFF计时"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示BUFF计时>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示BUFF计时>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示BUFF计时>(); }}}, true},
                              },
                          }}, true},

                          {new ItemBox
                          {{
                              .fixed = 136,
                              .itemSpace = 8,

                              .childList
                              {
                                  {new CheckLabel{{.label{.text=u8"显示角色名字"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示角色名字>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示角色名字>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示角色名字>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"关闭组队血条"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_关闭组队血条>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_关闭组队血条>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_关闭组队血条>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"队友染色"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_队友染色    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_队友染色    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_队友染色    >(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"显示队友位置"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_显示队友位置>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_显示队友位置>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_显示队友位置>(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"平滑移动"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_平滑移动    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_平滑移动    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_平滑移动    >(); }}}, true},
                                  {new CheckLabel{{.label{.text=u8"点击右键移动"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_点击右键移动>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_点击右键移动>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_点击右键移动>(); }, .attrs{.active = !SDRuntimeConfig_isMandatory<RTCFG_点击右键移动>()}}}, true},
                              },
                          }}, true},
                      },
                  }},
                  true,
              },

              {
                  u8"辅助",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {new CheckLabel{{.label{.text=u8"持续盾"      }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_持续盾      >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_持续盾      >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_持续盾      >(); }}}, DIR_UPLEFT, 0,   0, true},
                          {new CheckLabel{{.label{.text=u8"持续移花接木"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_持续移花接木>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_持续移花接木>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_持续移花接木>(); }}}, DIR_UPLEFT, 0,  25, true},
                          {new CheckLabel{{.label{.text=u8"持续金刚"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_持续金刚    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_持续金刚    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_持续金刚    >(); }}}, DIR_UPLEFT, 0,  50, true},
                          {new CheckLabel{{.label{.text=u8"持续破血"    }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_持续破血    >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_持续破血    >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_持续破血    >(); }}}, DIR_UPLEFT, 0, 100, true},
                          {new CheckLabel{{.label{.text=u8"持续铁布衫"  }, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_持续铁布衫  >(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_持续铁布衫  >(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_持续铁布衫  >(); }}}, DIR_UPLEFT, 0, 125, true},
                      },
                  }},
                  true,
              },

              {
                  u8"保护",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {new CheckLabel{{.label{.text=u8"自动喝红"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_自动喝红>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_自动喝红>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_自动喝红>(); }}}, DIR_UPLEFT, 0,  0, true},
                          {new CheckLabel{{.label{.text=u8"保持满血"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_保持满血>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_保持满血>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_保持满血>(); }}}, DIR_UPLEFT, 0, 25, true},
                          {new CheckLabel{{.label{.text=u8"自动喝蓝"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_自动喝蓝>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_自动喝蓝>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_自动喝蓝>(); }}}, DIR_UPLEFT, 0, 50, true},
                          {new CheckLabel{{.label{.text=u8"保持满蓝"}, .getter=[this]{ return SDRuntimeConfig_getConfig<RTCFG_保持满蓝>(m_sdRuntimeConfig); }, .setter=[this](bool value){ SDRuntimeConfig_setConfig<RTCFG_保持满蓝>(m_sdRuntimeConfig, value); }, .onChange=[this](bool){ reportRuntimeConfig<RTCFG_保持满蓝>(); }}}, DIR_UPLEFT, 0, 75, true},

                          {new TextInput{{.labelFirst=u8"等待", .labelSecond=u8"秒", .inputSize{50, 20}}}, DIR_UPLEFT, 0, 110, true},
                      },
                  }},
                  true,
              },

              {
                  u8"掉落",
                  new Widget
                  {{
                      .w = std::nullopt,
                      .h = std::nullopt,

                      .childList
                      {
                          {new DropItemRuleBoard(this), DIR_UPLEFT, 0, 0, true},
                      },
                  }},
                  true,
              },
          },

          this,
          false,
      }

    , m_rankLevel(RANKING_LEVEL)
    , m_rankGold (RANKING_GOLD)

    , m_pageRanking
      {
          DIR_UPLEFT,
          m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30,
          m_leftMenuBackground.dy() + 10,

          w() - (m_leftMenuBackground.dx() + m_leftMenuBackground.w() + 30) - 50,
          20,

          {
              {u8"等级", &m_rankLevel, false},
              {u8"金币", &m_rankGold , false},
          },

          this,
          false,
      }

    , m_processRun([proc]()
      {
          fflassert(proc); return proc;
      }())
{
    m_leftMenu.loadXML(
        R"###( <layout>                                                 )###""\n"
        R"###(     <par><event id="系统">系 统</event></par><par></par> )###""\n"
        R"###(     <par><event id="社交">社 交</event></par><par></par> )###""\n"
        R"###(     <par><event id="网络">网 络</event></par><par></par> )###""\n"
        R"###(     <par><event id="游戏">游 戏</event></par><par></par> )###""\n"
        R"###(     <par><event id="排名">排 名</event></par><par></par> )###""\n"
        R"###(     <par><event id="帮助">帮 助</event></par><par></par> )###""\n"
        R"###( </layout>                                                )###""\n"
    );

    m_pageSystem_resolution.setActive([]{ return !g_sdlDevice->getWindowFullscreen() && !g_sdlDevice->getWindowMaximized(); });

    m_pageSystem_musicSlider      .setActive([this]{ return SDRuntimeConfig_getConfig<RTCFG_BGM >(m_sdRuntimeConfig); });
    m_pageSystem_soundEffectSlider.setActive([this]{ return SDRuntimeConfig_getConfig<RTCFG_SEFF>(m_sdRuntimeConfig); });

    setConfig({}); // setup to default value

    m_pageSystem    .setShow(true );
    m_pageSocial    .setShow(false);
    m_pageGameConfig.setShow(false);
    m_pageRanking   .setShow(false);

    setShow(false);
}

void RuntimeConfigBoard::drawDefault(Widget::ROIMap m) const
{
    for(const auto p:
    {
        static_cast<const Widget *>(&m_frameBoard),
        static_cast<const Widget *>(&m_leftMenuBackground),
        static_cast<const Widget *>(&m_leftMenu),
        static_cast<const Widget *>(&m_pageSystem),
        static_cast<const Widget *>(&m_pageSocial),
        static_cast<const Widget *>(&m_pageGameConfig),
        static_cast<const Widget *>(&m_pageRanking),
    }){
        if(p->show()){
            drawChild(p, m);
        }
    }
}

bool RuntimeConfigBoard::processEventDefault(const SDL_Event &event, bool valid, Widget::ROIMap m)
{
    if(!m.calibrate(this)){
        return false;
    }

    if(!valid){
        return consumeFocus(false);
    }

    if(m_leftMenu      .processEventParent(event, valid, m)){ return true; }
    if(m_frameBoard    .processEventParent(event, valid, m)){ return true; }
    if(m_pageSystem    .processEventParent(event, valid, m)){ return true; }
    if(m_pageSocial    .processEventParent(event, valid, m)){ return true; }
    if(m_pageGameConfig.processEventParent(event, valid, m)){ return true; }
    if(m_pageRanking   .processEventParent(event, valid, m)){ return true; }

    switch(event.type){
        case SDL_EVENT_KEY_DOWN:
            {
                if(event.key.key == SDLK_ESCAPE){
                    setShow(false);
                    return consumeFocus(false);
                }
                return consumeFocus(true);
            }
        case SDL_EVENT_MOUSE_MOTION:
            {
                if((event.motion.state & SDL_BUTTON_LMASK) && (m.in(to_d(event.motion.x), to_d(event.motion.y)) || focus())){
                    if(const auto par = parent()){
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), par->roi());
                    }
                    else{
                        moveBy(to_d(event.motion.xrel), to_d(event.motion.yrel), Widget::makeROI(0, 0, g_sdlDevice->getWindowLogicalSize()));
                    }
                    return consumeFocus(true);
                }
                return false;
            }
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                return consumeFocus(m.in(to_d(event.button.x), to_d(event.button.y)));
            }
        default:
            {
                return false;
            }
    }
}

void RuntimeConfigBoard::fixConfig(bool save)
{
    if(g_clientArgParser->disableAudio){
        SDRuntimeConfig_setConfig<RTCFG_BGM >(m_sdRuntimeConfig, false);
        SDRuntimeConfig_setConfig<RTCFG_SEFF>(m_sdRuntimeConfig, false);

        if(save){
            reportRuntimeConfig<RTCFG_BGM >();
            reportRuntimeConfig<RTCFG_SEFF>();
        }
    }

    switch(SDRuntimeConfig_getConfig<RTCFG_WINDOWMODE>(m_sdRuntimeConfig)){
        case WMT_FULLSCREEN: break;
        case WMT_MAXIMIZED : break;
        default:
            {
                SDRuntimeConfig_setConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig, g_sdlDevice->clampedScale(SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig)));
                if(save){
                    reportRuntimeConfig<RTCFG_WINDOWSCALE>();
                }
                break;
            }
    }
}

void RuntimeConfigBoard::setConfig(const SDRuntimeConfig &config)
{
    m_sdRuntimeConfig = config;
    fixConfig(false); // only save if user explicitly update

    m_pageSystem_musicSlider      .getSlider()->setValue(SDRuntimeConfig_getConfig<RTCFG_BGMVALUE >(m_sdRuntimeConfig), false);
    m_pageSystem_soundEffectSlider.getSlider()->setValue(SDRuntimeConfig_getConfig<RTCFG_SEFFVALUE>(m_sdRuntimeConfig), false);

    applyAudioConfig();

    switch(SDRuntimeConfig_getConfig<RTCFG_WINDOWMODE>(m_sdRuntimeConfig)){
        case WMT_FULLSCREEN: g_sdlDevice->flipWindowFullscreen(true); break;
        case WMT_MAXIMIZED : g_sdlDevice->flipWindowMaximized (true); break;
        default:
            {
                g_sdlDevice->flipWindowFullscreen(false);
                g_sdlDevice->flipWindowMaximized (false);
                break;
            }
    }

    const auto resolution = SDRuntimeConfig_getConfig<RTCFG_WINDOWRESOLUTION>(m_sdRuntimeConfig);
    const auto scale      = SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE     >(m_sdRuntimeConfig);

    updateWindowGeometry(SDLDeviceHelper::fromWindowLogicalSize(resolution, scale));
}

void RuntimeConfigBoard::setRankingList(const SDRankingList &rankingList)
{
    switch(rankingList.type){
        case RANKING_GOLD : m_rankGold .setRankingList(rankingList); break;
        case RANKING_LEVEL: m_rankLevel.setRankingList(rankingList); break;
        default: break;
    }
}

void RuntimeConfigBoard::applyAudioConfig()
{
    const float  bgmGain = SDRuntimeConfig_getConfig<RTCFG_BGM >(m_sdRuntimeConfig) ? SDRuntimeConfig_getConfig<RTCFG_BGMVALUE >(m_sdRuntimeConfig) : 0.0f;
    const float seffGain = SDRuntimeConfig_getConfig<RTCFG_SEFF>(m_sdRuntimeConfig) ? SDRuntimeConfig_getConfig<RTCFG_SEFFVALUE>(m_sdRuntimeConfig) : 0.0f;

    g_sdlDevice->setBGMVolume(bgmGain);
    g_sdlDevice->setSoundEffectVolume(seffGain);
}

void RuntimeConfigBoard::doReportRuntimeConfig(int rtCfg, std::string key)
{
    fflassert(rtCfg >= RTCFG_BEGIN, rtCfg);
    fflassert(rtCfg <  RTCFG_END  , rtCfg);

    CMSetRuntimeConfig cmSRC;
    std::memset(&cmSRC, 0, sizeof(cmSRC));

    cmSRC.type = rtCfg;
    cmSRC.keyBuf  .assign(key);
    cmSRC.valueBuf.assign(m_sdRuntimeConfig.getConfig(key).value_or(std::string()));

    g_client->send({CM_SETRUNTIMECONFIG, cmSRC});
}

int RuntimeConfigBoard::cycleAttackMode()
{
    const auto currMode = SDRuntimeConfig_getConfig<RTCFG_ATTACKMODE>(m_sdRuntimeConfig);
    const auto nextMode = [currMode]() -> int
    {
        if((currMode >= ATKMODE_BEGIN) && (currMode < ATKMODE_END - 1)){
            return currMode + 1;
        }
        return ATKMODE_BEGIN;
    }();

    SDRuntimeConfig_setConfig<RTCFG_ATTACKMODE>(m_sdRuntimeConfig, nextMode);
    reportRuntimeConfig<RTCFG_ATTACKMODE>();
    return nextMode;
}

uint32_t RuntimeConfigBoard::dropItemRule(uint32_t itemID) const
{
    return SDRuntimeConfig_getConfig<RTCFG_DROPITEMRULE>(m_sdRuntimeConfig, itemID);
}

void RuntimeConfigBoard::setDropItemRule(uint32_t itemID, uint32_t flag, bool enabled)
{
    fflassert(DBCOM_ITEMRECORD(itemID), itemID);
    fflassert(flag == DIRF_HIGHLIGHT || flag == DIRF_FILTER, flag);

    uint32_t rule = SDRuntimeConfig_getConfig<RTCFG_DROPITEMRULE>(m_sdRuntimeConfig, itemID);
    if(enabled){
        rule |= flag;
        if(flag == DIRF_HIGHLIGHT){
            rule &= ~DIRF_FILTER;
        }
        else if(flag == DIRF_FILTER){
            rule &= ~DIRF_HIGHLIGHT;
        }
    }
    else{
        rule &= ~flag;
    }

    SDRuntimeConfig_setConfig<RTCFG_DROPITEMRULE>(m_sdRuntimeConfig, itemID, rule);
    reportRuntimeConfig<RTCFG_DROPITEMRULE>(itemID);
}

void RuntimeConfigBoard::updateWindowGeometry(std::optional<std::tuple<int, int>> pixelSize)
{
    const auto scale = SDRuntimeConfig_getConfig<RTCFG_WINDOWSCALE>(m_sdRuntimeConfig);
    if(scale.has_value()){
        fflassert(scale.value() > 0, scale);
    }

    const auto minPixelSize = SDLDeviceHelper::fromWindowLogicalSize({SDLDevice::WINDOW_MIN_LOGICAL_W, SDLDevice::WINDOW_MIN_LOGICAL_H}, scale);
    const auto [pixelW, pixelH] = pixelSize.value_or(g_sdlDevice->getWindowSize());

    fflassert(pixelW >= std::get<0>(minPixelSize), pixelW, pixelH, minPixelSize);
    fflassert(pixelH >= std::get<1>(minPixelSize), pixelW, pixelH, minPixelSize);

    if(g_sdlDevice->getWindowFullscreen()){
        g_sdlDevice->scaleFullscreen(scale);
    }
    else if(g_sdlDevice->getWindowMaximized()){
        g_sdlDevice->scaleMaximized(scale);
    }
    else{
        g_sdlDevice->scaleWindow(SDLDeviceHelper::fromWindowPixelSize({pixelW, pixelH}, scale), scale);
    }
}

void RuntimeConfigBoard::onWindowChanged()
{
    // SDL_SetWindowSize() and SDL_SetWindowFullscreen() are async, calling them does not guarantee the window size and fullscreen state are updated immediately
    // need to comfirm by the scheduled events, then update the runtime config accordingly

    // SDL_SetRenderLogicalPresentation() is sync, calling it immediately updates the logical size of the window
    // it won't schedule event, so save WINDOWSCALE at the calling site

    // switch to fullscreen won't change scale
    // only change resolution based on scale and window size

    if(g_sdlDevice->getWindowFullscreen()){
        SDRuntimeConfig_setConfig<RTCFG_WINDOWMODE>(m_sdRuntimeConfig, WMT_FULLSCREEN);
    }
    else if(g_sdlDevice->getWindowMaximized()){
        SDRuntimeConfig_setConfig<RTCFG_WINDOWMODE>(m_sdRuntimeConfig, WMT_MAXIMIZED);
    }
    else{
        SDRuntimeConfig_setConfig<RTCFG_WINDOWMODE>(m_sdRuntimeConfig, WMT_WINDOWED);
    }

    reportRuntimeConfig<RTCFG_WINDOWMODE>();
    updateWindowGeometry(std::nullopt);

    SDRuntimeConfig_setConfig<RTCFG_WINDOWRESOLUTION>(m_sdRuntimeConfig, g_sdlDevice->getWindowLogicalSize());
    reportRuntimeConfig<RTCFG_WINDOWRESOLUTION>();
}
