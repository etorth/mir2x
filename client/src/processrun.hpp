#pragma once
#include <set>
#include <map>
#include <list>
#include <array>
#include <tuple>
#include <memory>
#include <cstdint>
#include <optional>
#include <algorithm>

#include "mathf.hpp"
#include "myhero.hpp"
#include "sysconst.hpp"
#include "process.hpp"
#include "message.hpp"
#include "serdesmsg.hpp"
#include "focustype.hpp"
#include "ascendstr.hpp"
#include "guimanager.hpp"
#include "texaniboard.hpp"
#include "wilanitimer.hpp"
#include "delaycommand.hpp"
#include "lochashtable.hpp"
#include "mir2xmapdata.hpp"
#include "fixedlocmagic.hpp"
#include "followuidmagic.hpp"
#include "clientcreature.hpp"
#include "clientluamodule.hpp"

class ClientPathFinder;
class ProcessRun: public Process
{
    public:
        constexpr static int processID = PROCESSID_RUN;
        struct InitArgs
        {
            SMOnlineOK smOnlineOK;
        };

    public:
        enum
        {
            CURSOR_NONE  = 0,
            CURSOR_BEGIN = 1,
            CURSOR_DEFAULT = CURSOR_BEGIN,
            CURSOR_TEAMFLAG,
            CURSOR_END,
        };

    private:
        struct UserCommand
        {
            std::string command;
            std::function<int(const std::vector<std::string> &)> callback;

            UserCommand(const char *cmdString, std::function<int(const std::vector<std::string> &)> cmdCB)
                : command(cmdString ? cmdString : "")
                , callback(cmdCB)
            {
                if(command.empty()){
                    throw fflpanic("empty command name");
                }

                if(!callback){
                    throw fflpanic("command callback is not callable: {}", command);
                }
            }
        };

    private:
        std::vector<UserCommand> m_userCommandList;

    private:
        const uint64_t m_myHeroUID;

    private:
        uint64_t m_mapUID = 0;
        Mir2xMapData m_mir2xMapData;

    private:
        std::optional<uint32_t> m_bgmID;

    private:
        LocHashTable<std::vector<uint32_t>> m_groundItemIDList;

    private:
        SDSafeZoneList m_safeZoneList;

    private:
        SDGuildWarList m_guildWarList;

    private:
        DelayCommandQueue m_delayCmdQ;

    private:
        FPSMonitor m_fps;

    private:
        LocHashTable<uint64_t> m_strikeGridList;

    private:
        bool m_drawMagicKey = true;

    public:
        bool validC(int nX, int nY) const
        {
            return m_mir2xMapData.validC(nX, nY);
        }

        bool groundValid(int nX, int nY) const
        {
            return m_mir2xMapData.validC(nX, nY) && m_mir2xMapData.cell(nX, nY).land.canThrough();
        }

        bool isSafeGrid(int nX, int nY) const
        {
            return m_safeZoneList.mapUID == mapUID() && m_safeZoneList.zone.contains(nX, nY);
        }

        // name color of a player in this guild, nullopt if no guild war is involved
        std::optional<uint32_t> getGuildWarNameColor(uint32_t) const;

    private:
        std::array<uint64_t, FOCUS_END> m_focusUIDTable {};

    private:
        // mobile repeat spell toggle, off after login
        // m_repeatMagicID is the last magic that can repeat, recorded whether the toggle is on or off, 0 before the first one
        bool m_repeatSpell = false;
        uint32_t m_repeatMagicID = 0;

    private:
        int m_viewX = 0;
        int m_viewY = 0;

    private:
        WilAniTimer m_aniTimer;

    private:
        ClientLuaModule m_luaModule;

    private:
        SDChatPeer m_defaultChatPeer;

    private:
        std::list<std::unique_ptr<FixedLocMagic>> m_fixedLocMagicList;
        std::list<std::unique_ptr<FollowUIDMagic>> m_followUIDMagicList;

    private:
        double m_accuUpdateTime = 0.0; // declare before m_coList because ClientCreature::ctor uses it

    private:
        std::unordered_map<uint64_t, std::unique_ptr<ClientCreature>> m_coList;

    private:
        // a summon playing its spawn animation, not created yet, its actions are dropped till then
        // it's on its grid already on the server, checkPathGrid() takes it as occupied
        std::map<uint64_t, std::tuple<int, int>> m_actionBlocker;

    private:
        LabelBoard m_mousePixlLoc;
        LabelBoard m_mouseGridLoc;

    private:
        std::list<std::shared_ptr<AscendStr>> m_ascendStrList;

    private:
        bool     m_lastPingDone = true;
        uint64_t m_lastPingTick = 0;

    private:
        double m_starRatio = 0.0;
        double m_iconRatio = 0.0;

    private:
        TexAniBoard m_teamFlag;

    private:
        int m_cursorState = CURSOR_DEFAULT;

    private:
        bool m_leftHoldMove = false;

    private:
        // touch only, a grabbed item floats at its own location, a stray tap can not drop it
        //
        //     1. press on the floating item and drag: moves it, it keeps floating after release
        //     2. tap on the floating item: clicks at its location, i.e. drop on map, equip, or put in bag
        //     3. press anywhere else: puts it back to bag
        struct TouchItemPress
        {
            bool pickUp = false;  // this press grabbed the item, gui has its button down
            bool onItem = false;  // press on the floating item, motion drags it
            bool dragged = false; // finger moved out of touch slop, never a tap again

            float pressX = 0.0f;
            float pressY = 0.0f;
            Uint64 pressTime = 0;

            float itemX = 0.0f; // floating location when pressed, dragging keeps the offset to the finger
            float itemY = 0.0f;
        };

        std::optional<TouchItemPress> m_touchItemPress;
        std::optional<std::tuple<float, float>> m_touchItemLoc;
        bool m_touchItemClick = false; // sending the click of a tap on the floating item

    private:
        // server always puts a grabbed belt item into inventory
        // client puts it to hand, or to bag if requested so, i.e. 取下 in belt slot menu
        std::array<bool, 6> m_grabBeltToBag {};

    private:
        GUIManager m_guiManager;

    public:
        explicit ProcessRun(InitArgs);

    private:
        void preloadMapBin(uint64_t);

    private:
        void loadMap(uint64_t, int, int);
        void relocateMyHero(uint64_t, int, int, int);

    private:
        void resetSafeZoneEdge();

    public:
        int id() const override
        {
            return processID;
        }

        uint64_t mapUID() const
        {
            return m_mapUID;
        }

        uint32_t mapID() const
        {
            return uidf::getMapID(mapUID());
        }

    public:
        void Notify(int, const char *);
        void Notify(const char *, const std::map<std::string, std::function<void()>> &);

    public:
        virtual void draw() const override;
        virtual void update(double) override;
        virtual void processEvent(const SDL_Event &) override;
        virtual bool processFinger(const SDL_Event &) override;
        virtual void cancelMouse() override;

    public:
        std::tuple<int, int> fromPLoc2Grid(int pixelX, int pixelY) const
        {
            return {(pixelX + m_viewX) / SYS_MAPGRIDXP, (pixelY + m_viewY) / SYS_MAPGRIDYP};
        }

        std::tuple<int, int> getViewShift() const
        {
            return {m_viewX, m_viewY};
        }

        std::tuple<int, int> getMouseGLoc() const;

    public:
        bool onMap(uint64_t argMapUID, int nX, int nY) const
        {
            return (mapUID() == argMapUID) && m_mir2xMapData.validC(nX, nY);
        }

        bool onMap(int x, int y) const
        {
            return m_mir2xMapData.validC(x, y);
        }

        bool inMyHeroView(int x, int y) const
        {
            return getMyHero()->inViewRange(x, y);
        }

    public:
#define _support_sm(sm) void on_##sm(const uint8_t *, size_t)
        _support_sm(SM_EXP);
        _support_sm(SM_BUFF);
        _support_sm(SM_BUFFIDLIST);
        _support_sm(SM_MISS);
        _support_sm(SM_TEXT);
        _support_sm(SM_PARTEXT);
        _support_sm(SM_PING);
        _support_sm(SM_GOLD);
        _support_sm(SM_INVOPCOST);
        _support_sm(SM_ACTION);
        _support_sm(SM_OFFLINE);
        _support_sm(SM_LOGOUTOK);
        _support_sm(SM_CODISAPPEAR);
        _support_sm(SM_REVIVE);
        _support_sm(SM_VIEWRANGE);
        _support_sm(SM_CONAME);
        _support_sm(SM_NPCSELL);
        _support_sm(SM_NPCXMLLAYOUT);
        _support_sm(SM_NPCERROR);
        _support_sm(SM_STARTGAMESCENE);
        _support_sm(SM_PLAYERCONFIG);
        _support_sm(SM_FRIENDLIST);
        _support_sm(SM_LEARNEDMAGICLIST);
        _support_sm(SM_CORECORD);
        _support_sm(SM_HEALTH);
        _support_sm(SM_NEXTSTRIKE);
        _support_sm(SM_CASTMAGIC);
        _support_sm(SM_NOTIFYDEAD);
        _support_sm(SM_PLAYERTEAMLEADER);
        _support_sm(SM_STRIKEGRID);
        _support_sm(SM_PICKUPERROR);
        _support_sm(SM_PLAYERWLDESP);
        _support_sm(SM_UPDATEITEM);
        _support_sm(SM_BELT);
        _support_sm(SM_INVENTORY);
        _support_sm(SM_REMOVEITEM);
        _support_sm(SM_REMOVESECUREDITEM);
        _support_sm(SM_DEADFADEOUT);
        _support_sm(SM_MONSTERGINFO);
        _support_sm(SM_SELLITEMLIST);
        _support_sm(SM_BUYERROR);
        _support_sm(SM_BUYSUCCEED);
        _support_sm(SM_GROUNDITEMIDLIST);
        _support_sm(SM_GROUNDFIREWALLLIST);
        _support_sm(SM_SAFEZONELIST);
        _support_sm(SM_EQUIPWEAR);
        _support_sm(SM_EQUIPWEARERROR);
        _support_sm(SM_GRABWEAR);
        _support_sm(SM_GRABWEARERROR);
        _support_sm(SM_EQUIPBELT);
        _support_sm(SM_EQUIPBELTERROR);
        _support_sm(SM_GRABBELT);
        _support_sm(SM_GRABBELTERROR);
        _support_sm(SM_WEARITEMDURATION);
        _support_sm(SM_STARTINVOP);
        _support_sm(SM_STARTINPUT);
        _support_sm(SM_SHOWSECUREDITEMLIST);
        _support_sm(SM_TEAMCANDIDATE);
        _support_sm(SM_TEAMMEMBERLIST);
        _support_sm(SM_TEAMERROR);
        _support_sm(SM_TEAMINFO);
        _support_sm(SM_QUESTDESPUPDATE);
        _support_sm(SM_QUESTDESPLIST);
        _support_sm(SM_CHATMESSAGELIST);
        _support_sm(SM_PLAYERSAY);
        _support_sm(SM_PLAYERBROADCAST);
        _support_sm(SM_CREATECHATGROUP);
        _support_sm(SM_ADDFRIENDACCEPTED);
        _support_sm(SM_ADDFRIENDREJECTED);
        _support_sm(SM_RANKINGLIST);
        _support_sm(SM_REQUESTDIRECTTRADE);
        _support_sm(SM_STARTDIRECTTRADE);
        _support_sm(SM_UPDATEDIRECTTRADE);
        _support_sm(SM_COMPLETEDIRECTTRADE);
        _support_sm(SM_CLOSEDIRECTTRADE);
        _support_sm(SM_DIRECTTRADEERROR);
        _support_sm(SM_AUCTIONITEMLIST);
        _support_sm(SM_STALL);
        _support_sm(SM_STALLERROR);
        _support_sm(SM_PLAYERSTALL);
        _support_sm(SM_PLAYERHORSE);
        _support_sm(SM_MOUNTERROR);
        _support_sm(SM_STOPSERVERERROR);
        _support_sm(SM_SERVERSTATUS);
        _support_sm(SM_SERVERSTATUSERROR);
        _support_sm(SM_SETLANDISCOVERABLEERROR);
        _support_sm(SM_QUERYSTALLOK);
        _support_sm(SM_PLAYERGUILD);
        _support_sm(SM_GUILDERROR);
        _support_sm(SM_GUILDINFO);
        _support_sm(SM_GUILDCHAT);
        _support_sm(SM_GUILDWARLIST);
#undef _support_sm

    public:
        bool canMove(bool, int, int, int) const;
        bool canMove(bool, int, int, int, int, int) const;

    public:
        uint64_t getFocusUID(int, bool /* allowMyHero */ = false) const;
        void setFocusUID(int, uint64_t);

    public:
        void updateMouseFocus()
        {
            m_focusUIDTable[FOCUS_MOUSE] = getFocusUID(FOCUS_MOUSE);
        }

    public:
        bool  luaCommand(const char *);
        bool userCommand(const char *);

    public:
        std::vector<int> GetPlayerList();

    public:
        void addCBLog   (int, const char8_t *, ...);
        void addCBParLog(     const char8_t *, ...);

    public:
        void RegisterUserCommand();

    public:
        void registerLuaExport(ClientLuaModule *);

    public:
        ClientCreature *findUID(uint64_t, bool checkVisible = true) const;

    public:
        bool trackAttack(bool, uint64_t);

    public:
        // next step of the virtual joystick, or of the left button held on the ground
        std::optional<ActionNode> getHoldMoveAction() const;

        // direction of the joystick or the left button held, from grid (x, y), and if running is allowed
        std::optional<std::tuple<int, bool>> getHoldMoveDir(int, int) const;

        // the joystick or the left button is pressed: drop targets and take the first step
        void beginHoldMove();

    private:
        bool processTouchItem(const SDL_Event &);       // true if the event is taken by the floating item
        void beginTouchItemPickUp(const SDL_Event &);   // after gui took an event that grabbed an item

    private:
        bool touchItemCovers(float, float) const;
        void clickTouchItem();
        void returnTouchItem();

    private:
        // an item grabbed by server response, i.e. taken off from equipment or belt
        // it floats at the pointer, where the slot was tapped, before the next touch moves the pointer
        void floatTouchItemAtPointer();

    public:
        void addAscendStr(int, int, int, int);

    public:
        void centerMyHero();

    public:
        uint64_t getMyHeroUID() const
        {
            return m_myHeroUID;
        }

        uint64_t getMyHeroDBID() const
        {
            return uidf::getPlayerDBID(m_myHeroUID);
        }

        MyHero *getMyHero() const
        {
            if(auto myHeroPtr = dynamic_cast<MyHero *>(findUID(getMyHeroUID()))){
                return myHeroPtr;
            }
            throw fflpanic("failed to get MyHero pointer: uid = {}", getMyHeroUID());
        }

        SDChatPeer getMyHeroChatPeer() const
        {
            return m_defaultChatPeer;
        }

    public:
        const auto &getGroundItemIDList(int x, int y) const
        {
            if(auto p = m_groundItemIDList.find({x, y}); p != m_groundItemIDList.end()){
                return p->second;
            }

            const static std::vector<uint32_t> s_emptyList;
            return s_emptyList;
        }

        void clearGroundItemIDList(int x, int y)
        {
            m_groundItemIDList.erase({x, y});
        }

    public:
        bool    hasGroundItemID(uint32_t, int, int) const;
        bool    addGroundItemID(uint32_t, int, int);
        bool removeGroundItemID(uint32_t, int, int);

    public:
        int checkPathGrid(int, int) const;
        std::optional<double> oneStepCost(const ClientPathFinder *, bool, int, int, int, int, int, int) const;

    private:
        std::tuple<int, int> getRandLoc(uint32_t, size_t = 0);

    public:
        void requestDie();
        void requestKillPets();
        void requestStopServer();
        void requestServerStatus();
        void requestSetLanDiscoverable(bool);
        void requestAddHealth(int, int);
        void requestAddExp(uint64_t);
        bool requestSpaceMove(uint64_t, int, int);

    public:
        void queryCORecord(uint64_t) const;
        void onActionSpawn(uint64_t, uint64_t, const ActionNode &); // uid, master uid, action

    public:
        void queryUIDBuff(uint64_t) const;
        void queryPlayerWLDesp(uint64_t) const;
        void queryPlayerGuild(uint32_t) const;
        void queryCOName(uint64_t) const;
        void queryInvOp(int, uint32_t, uint32_t) const;

    public:
        void queryBaseMapUID(uint32_t, std::function<void(uint64_t)>) const;

    public:
        auto getWidget(this auto && self, const std::string_view &widgetName)
        {
            return self.getGUIManager()->getWidget(widgetName);
        }

    public:
        void sendNPCEvent(uint64_t, std::string, std::string, std::optional<std::string> = {});

    private:
        void drawFPS() const;
        void drawMouseLocation() const;

    private:
        void drawTile(int, int, int, int) const;
        void drawGroundItem(int, int, int, int) const;
        void drawRotateStar(int, int, int, int) const;

    private:
        void drawObject(int, int, int, bool) const;

    private:
        void checkMagicSpell(const SDL_Event &);

    public:
        // by a key on PC, by a magic slot on mobile
        // casts, arms or toggles the magic by its MagicCastType
        void useMagic(uint32_t);

    public:
        // pie over a magic icon filling clockwise as the cooldown passes, red to green, faint green when ready
        // a square icon gets a bigger pie reaching its corners, only the middle square drawn
        void drawMagicCoolDown(uint32_t, int, int, int, bool) const;

    private:
        // mobile has no pointer, picks by the magic's favor bits, 0 if nothing fits
        //
        //     1. the selected creature, if the magic can go to it
        //     2. the nearest enemy, which then gets selected
        //     3. my hero
        uint64_t pickMagicTarget(uint32_t);

    public:
        // mobile cycle target button, selects the next enemy on screen by the distance to my hero
        // goes back to the nearest after the farthest, enemies are the ones isMagicEnemy() takes
        void cycleMagicTarget();

    public:
        bool repeatSpell() const
        {
            return m_repeatSpell;
        }

        void flipRepeatSpell(std::optional<bool> = std::nullopt);
        bool repeatAttack();
        bool repeatMagic();

    private:
        // mobile magic targets
        //
        //     enemy : monsters, except pets of players
        //     friend: players, and pets of players
        //
        // NPCs are neither
        bool isMagicEnemy (uint64_t) const;
        bool isMagicFriend(uint64_t) const;

    private:
        // where a magic aims without a target, the pointer on PC
        // mobile has no pointer: the aim creature, or some grids ahead of my hero
        std::tuple<int, int> getMagicAimGLoc(uint64_t) const;

    public:
        std::tuple<int, int> getACNum(const std::string &) const;

    public:
        auto getGUIManager(this auto && self)
        {
            return std::addressof(self.m_guiManager);
        }

    public:
        void flipDrawMagicKey()
        {
            m_drawMagicKey = !m_drawMagicKey;
        }

    public:
        struct uidPixelLocation
        {
            int x = -1;
            int y = -1;

            operator bool () const
            {
                return x >= 0 && y >= 0;
            }
        };
        std::tuple<int, int> getUIDLoc(bool);

    public:
        FixedLocMagic *addFixedLocMagic(std::unique_ptr<FixedLocMagic> magicPtr)
        {
            m_fixedLocMagicList.emplace_back(std::move(magicPtr));
            return m_fixedLocMagicList.back().get();
        }

        FollowUIDMagic *addFollowUIDMagic(std::unique_ptr<FollowUIDMagic> magicPtr)
        {
            m_followUIDMagicList.emplace_back(std::move(magicPtr));
            return m_followUIDMagicList.back().get();
        }

    public:
        void requestPickUp();
        void requestMount(bool);
        void requestMagicDamage(int, uint64_t);
        void requestBuy(uint64_t, uint32_t, uint32_t, size_t);
        void requestMakeItem(uint32_t, size_t);
        void requestConsumeItem(uint32_t, uint32_t, size_t);
        void requestEquipWear(uint32_t, uint32_t, int);
        void requestGrabWear(int);
        void requestEquipBelt(uint32_t, uint32_t, int);
        void requestGrabBelt(int, bool); // slot, true: the item goes to bag, false: to hand
        void requestConsumeBelt(int);
        void requestRevive();
        void requestLogout();
        void requestHostOffline();
        void requestDropItem(uint32_t, uint32_t, size_t);
        void requestSetMagicKey(uint32_t, char);
        void requestRemoveSecuredItem(uint32_t, uint32_t);
        void requestJoinTeam(uint64_t);
        void requestLeaveTeam(uint64_t);
        void requestCreateTeam(const SDTeamReq &);
        void requestSetTeamRequirement(const SDTeamReq &);
        void requestQueryTeamInfo(uint64_t);
        void requestTransferTeamLeader(uint64_t);
        void requestSetFollowTeamLeader(bool);
        void requestDirectTrade(uint64_t);
        void respondDirectTrade(uint64_t, bool);
        bool updateDirectTradeOffer(uint64_t, size_t, bool, const std::vector<SDItem> &);
        void commitDirectTrade(uint64_t);
        void cancelDirectTrade(uint64_t);
        void requestLatestChatMessage(const std::vector<uint64_t> &, size_t, bool, bool);

    public:
        void requestAddStallItem(uint32_t, uint32_t, size_t);
        void requestRemoveStallItem(uint32_t, uint32_t);
        void requestStartStall(const std::string &);
        void requestCloseStall();
        void requestQueryStall(uint32_t) const;
        void requestBuyStallItem(uint32_t, uint32_t, uint32_t, size_t, size_t);

    public:
        void requestQueryGuildInfo();
        void requestInviteGuildMember(const std::string &);
        void respondGuildInvite(uint32_t, bool);
        void requestLeaveGuild();
        void requestKickGuildMember(uint32_t);
        void requestTransferGuildLeader(uint32_t);
        void requestDisbandGuild();
        void requestSetGuildNotice(const std::string &);
        void requestSetGuildMemberTitle(uint32_t, const std::string &);
        void requestGuildChat(const std::string &);

    public:
        std::string getStallSellerName(uint32_t) const;

    public:
        void openStallBoard(uint32_t);

    private:
        bool processStallBarEvent(const SDL_Event &);

    public:
        std::tuple<uint64_t, int, int> getMap() const
        {
            return {m_mapUID, m_mir2xMapData.w(), m_mir2xMapData.h()};
        }

        const auto &getCOList() const
        {
            return m_coList;
        }

    public:
        int getAimDirection(const ActionNode &, int defDir = DIR_NONE) const;

    public:
        void addDelay(uint32_t delayTick, std::function<void()> cmd)
        {
            m_delayCmdQ.addDelay(delayTick, std::move(cmd));
        }

    public:
        std::shared_ptr<SDLSoundEffectChannel> playSoundEffectAt(uint32_t, int, int, size_t repeats = 1) const;

    public:
        void setCursor(int);

    public:
        template<int CfgIndex, typename... Args> auto getRuntimeConfig(this auto && self, Args && ... args)
        {
            return SDRuntimeConfig_getConfig<CfgIndex>(dynamic_cast<const RuntimeConfigBoard *>(self.getWidget("RuntimeConfigBoard"))->getConfig(), std::forward<Args>(args)...);
        }

    public:
        double getAccuUpdateTime() const
        {
            return m_accuUpdateTime;
        }

    public:
        int getDrawFPS() const
        {
            return std::max<int>(1, getRuntimeConfig<RTCFG_刷新率>());
        }
};
