#include <memory>
#include <cstdint>
#include "uidf.hpp"
#include "aesf.hpp"
#include "luaf.hpp"
#include "xmlf.hpp"
#include "dbpod.hpp"
#include "mathf.hpp"
#include "npchar.hpp"
#include "colorf.hpp"
#include "totype.hpp"
#include "base64f.hpp"
#include "filesys.hpp"
#include "scriptfs.hpp"
#include "dbcomid.hpp"
#include "cerealf.hpp"
#include "fflerror.hpp"
#include "serdesmsg.hpp"
#include "friendtype.hpp"
#include "server.hpp"
#include "serverconfig.hpp"
#include "auctiondb.hpp"

extern std::unique_ptr<Server> g_server;

NPChar::AESHelper::AESHelper(const NPChar *npc, uint64_t uid)
    : aesf::AES(g_server->configHolder->get().password.c_str(), reinterpret_cast<uintptr_t>(to_cvptr(npc)) ^ ~uid, npc->getXMLSeqID(uid).value_or(0)) // if nullopt then use wrong decode key (0) than throw
{}

std::string NPChar::AESHelper::encode(const char *s)
{
    fflassert(str_haschar(s), s);
    std::string buf(s);

    buf.resize((buf.size() + 15) / 16 * 16);
    encrypt(buf);

    return base64f::encode(buf);
}

std::string NPChar::AESHelper::decode(const char *s)
{
    auto buf = base64f::decode(to_sv(s));
    decrypt(buf);

    while(!(buf.empty() || buf.back() != '\0')){
        buf.pop_back();
    }
    return buf;
}

NPChar::LuaThreadRunner::LuaThreadRunner(NPChar *npc)
    : CharObject::LuaThreadRunner(npc)
{
    auto classTable = createClassTable("npchar", "charobject");

    fflassert(dynamic_cast<NPChar *>(getSO()));
    fflassert(dynamic_cast<NPChar *>(getSO()) == npc);

    bindFunction(classTable, "setNPCSell", [this](sol::as_table_t<std::vector<std::string>> itemNameList)
    {
        getNPChar()->m_npcSell.clear();
        getNPChar()->m_sellItemList.clear();

        for(const auto &itemName: itemNameList.value()){
            if(const auto itemID = DBCOM_ITEMID(itemName.c_str()); itemID && !DBCOM_ITEMRECORD(itemID).isGold()){
                getNPChar()->m_npcSell.insert(itemID);
            }
        }

        getNPChar()->fillSellItemList();
    });

    bindFunction(classTable, "addNPCSell", [this](std::string itemName)
    {
        if(const auto itemID = DBCOM_ITEMID(itemName.c_str()); itemID && !DBCOM_ITEMRECORD(itemID).isGold()){
            getNPChar()->m_npcSell.insert(itemID);
        }
    });

    bindFunction(classTable, "clearNPCSell", [this]()
    {
        getNPChar()->m_npcSell.clear();
    });

    bindFunction(classTable, "getNPCName", [this](sol::variadic_args args) -> std::string
    {
        const auto skip = [&args]() -> bool
        {
            switch(args.size()){
                case 0:
                    {
                        return true;
                    }
                case 1:
                    {
                        const sol::object obj(args[0]);
                        if(obj.is<bool>()){
                            return obj.as<bool>();
                        }
                        else{
                            throw fflpanic("invalid argument type");
                        }
                    }
                default:
                    {
                        throw fflpanic("invalid argument count: {}", args.size());
                    }
            }
        }();

        if(skip){
            return getNPChar()->getNPCName().substr(0, getNPChar()->getNPCName().find('_'));
        }
        else{
            return getNPChar()->getNPCName();
        }
    });

    bindFunction(classTable, "getNPCFullName", [this]() -> std::string
    {
        return std::string(to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name)) + "." + getNPChar()->getNPCName();
    });

    bindFunction(classTable, "getNPCMapName", [this](sol::variadic_args args) -> std::string
    {
        const auto skip = [&args]() -> bool
        {
            switch(args.size()){
                case 0:
                    {
                        return true;
                    }
                case 1:
                    {
                        const sol::object obj(args[0]);
                        if(obj.is<bool>()){
                            return obj.as<bool>();
                        }
                        else{
                            throw fflpanic("invalid argument type");
                        }
                    }
                default:
                    {
                        throw fflpanic("invalid argument count: {}", args.size());
                    }
            }
        }();

        const std::string mapName = to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name);
        if(skip){
            return mapName.substr(0, mapName.find('_'));
        }
        else{
            return mapName;
        }
    });

    bindFunction(classTable, "getSubukGuildName", []() -> std::string
    {
        return "占领沙巴克行会的名字";
    });

    bindCoop("_RSVD_NAME_addMonster", [thisptr = this](this auto, LuaCoopResumer onDone, std::string monsterName, int x, int y, std::string altName) -> corof::awaitable<>
    {
        const auto monsterID = DBCOM_MONSTERID(monsterName.c_str());
        fflassert(monsterID, monsterName);

        auto closed = std::make_shared<bool>(false);
        onDone.pushOnClose([closed](){ *closed = true; });

        const auto monsterUID = co_await thisptr->getNPChar()->postAddMonster(monsterID, x, y, std::move(altName));
        if(*closed){
            co_return;
        }

        onDone.popOnClose();
        if(monsterUID){
            onDone(monsterUID);
        }
        else{
            onDone();
        }
    });

    bindFunction(classTable, "setHidden", [this](bool hidden)
    {
        // a quest NPC on a base map is shared by all players, it only hides in an instance copy
        if(hidden && uidf::isBaseMap(getNPChar()->mapUID())){
            throw fflpanic("NPC {} can not hide on base map", to_cstr(getNPChar()->getNPCName()));
        }
        getNPChar()->setHidden(hidden);
    });

    bindFunction(classTable, "isHidden", [this]() -> bool
    {
        return getNPChar()->hidden();
    });

    bindFunction(classTable, "dbSetGKey", [this](std::string key, sol::object obj)
    {
        const auto npcDBName = str_printf("tbl_global_npcdb_%s_%s", to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name), getNPChar()->getNPCName().c_str());
        if(!g_server->dbPod->createQuery(u8R"###(select name from sqlite_master where type='table' and name='%s')###", npcDBName.c_str()).executeStep()){
            g_server->dbPod->exec(
                    u8R"###( create table %s(                         )###"
                    u8R"###(     fld_key   text not null primary key, )###"
                    u8R"###(     fld_value blob not null              )###"
                    u8R"###( );                                       )###", npcDBName.c_str());
        }

        auto query = g_server->dbPod->createQuery(u8R"###(replace into %s(fld_key, fld_value) values('%s', ?))###", npcDBName.c_str(), key.c_str());
        query.bindBlob(1, cerealf::serialize(luaf::buildLuaVar(obj)));
        query.exec();
    });

    bindFunction(classTable, "dbGetGKey", [this](std::string key, sol::this_state s) -> sol::object
    {
        fflassert(!key.empty());
        const auto npcDBName = str_printf("tbl_global_npcdb_%s_%s", to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name), getNPChar()->getNPCName().c_str());

        sol::state_view sv(s);
        if(!g_server->dbPod->createQuery(u8R"###(select name from sqlite_master where type='table' and name='%s')###", npcDBName.c_str()).executeStep()){
            return sol::lua_nil;
        }

        auto queryStatement = g_server->dbPod->createQuery(u8R"###(select fld_value from %s where fld_key='%s')###", npcDBName.c_str(), key.c_str());
        if(!queryStatement.executeStep()){
            return sol::lua_nil;
        }
        return luaf::buildLuaObj(sv, cerealf::deserialize<luaf::luaVar>(queryStatement.getColumn(0).getString()));
    });

    bindFunction(classTable, "uidDBSetKey", [this](uint64_t uid, std::string key, sol::object obj)
    {
        const auto dbid = uidf::getPlayerDBID(uid);
        const auto npcDBName = str_printf("tbl_npcdb_%s_%s", to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name), getNPChar()->getNPCName().c_str());

        if(!g_server->dbPod->createQuery(u8R"###(select name from sqlite_master where type='table' and name='%s')###", npcDBName.c_str()).executeStep()){
            g_server->dbPod->exec(
                u8R"###( create table %s(                                                           )###"
                u8R"###(     fld_dbid integer not null primary key,                                 )###"
                u8R"###(     foreign key (fld_dbid) references tbl_char(fld_dbid) on delete cascade )###"
                u8R"###( );                                                                         )###", npcDBName.c_str());
        }

        const auto colType = [&npcDBName, &key]() -> std::string
        {
            auto queryTableInfo= g_server->dbPod->createQuery(u8R"###(pragma table_info(%s))###", npcDBName.c_str());
            while(queryTableInfo.executeStep()){
                if(queryTableInfo.getColumn("name").getText() == key){
                    return queryTableInfo.getColumn("type").getText();
                }
            }
            return {};
        }();

        const auto objType = [&key, &obj]() -> std::string
        {
            if(obj.is<int>()){
                return "INTEGER";
            }
            else if(obj.is<double>()){
                return "REAL";
            }
            else if(obj.is<std::string>()){
                return "TEXT";
            }
            else{
                throw fflpanic("invalid object type: name = {}", to_cstr(key));
            }
        }();

        if(colType.empty()){
            g_server->dbPod->exec(u8R"###(alter table %s add column %s %s)###", npcDBName.c_str(), key.c_str(), objType.c_str());
        }
        else if(colType != objType){
            throw fflpanic("column {}:{} type mismatch, expected {}, get type {}", npcDBName, key, colType, objType);
        }

        if(objType == "INTEGER"){
            g_server->dbPod->exec(u8R"###(insert into %s(fld_dbid, %s) values(%llu, %d) on conflict(fld_dbid) do update set %s=%d)###", npcDBName.c_str(), key.c_str(), to_llu(dbid), obj.as<int>(), key.c_str(), obj.as<int>());
        }
        else if(objType == "REAL"){
            g_server->dbPod->exec(u8R"###(insert into %s(fld_dbid, %s) values(%llu, %f) on conflict(fld_dbid) do update set %s=%f)###", npcDBName.c_str(), key.c_str(), to_llu(dbid), obj.as<double>(), key.c_str(), obj.as<double>());
        }
        else{
            g_server->dbPod->exec(u8R"###(insert into %s(fld_dbid, %s) values(%llu, '%s') on conflict(fld_dbid) do update set %s='%s')###", npcDBName.c_str(), key.c_str(), to_llu(dbid), obj.as<std::string>().c_str(), key.c_str(), obj.as<std::string>().c_str());
        }
    });

    bindFunction(classTable, "uidDBGetKey", [this](uint64_t uid, std::string key, sol::this_state s) -> sol::object
    {
        fflassert(!key.empty());
        const auto dbid = uidf::getPlayerDBID(uid);
        const auto npcDBName = str_printf("tbl_npcdb_%s_%s", to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name), getNPChar()->getNPCName().c_str());

        sol::state_view sv(s);
        if(!g_server->dbPod->createQuery(u8R"###(select name from pragma_table_info('%s') where name='%s')###", npcDBName.c_str(), key.c_str()).executeStep()){
            return sol::lua_nil;
        }

        auto queryStatement = g_server->dbPod->createQuery(u8R"###(select %s from %s where fld_dbid=%llu)###", key.c_str(), npcDBName.c_str(), to_llu(dbid));
        if(!queryStatement.executeStep()){
            return sol::lua_nil;
        }

        switch(const auto column = queryStatement.getColumn(0); column.getType()){
            case SQLITE_INTEGER:
                {
                    return sol::object(sv, sol::in_place_type<int>, column.getInt());
                }
            case SQLITE_FLOAT:
                {
                    return sol::object(sv, sol::in_place_type<double>, column.getDouble());
                }
            case SQLITE_TEXT:
                {
                    return sol::object(sv, sol::in_place_type<std::string>, column.getText());
                }
            case SQLITE_NULL:
                {
                    return sol::lua_nil;
                }
            default:
                {
                    throw fflpanic("column type not supported: {}", column.getType());
                }
        }
    });

    bindFunction(classTable, "uidPostSell", [this](uint64_t uid)
    {
        getNPChar()->postSell(uid);
    });

    bindFunction(classTable, "uidPostAuctionItemList", [this](uint64_t uid, int category)
    {
        getNPChar()->postAuctionItemList(uid, category);
    });

    bindFunction(classTable, "uidPostStartInvOp", [this](uint64_t uid, int invOp, std::string queryTag, std::string commitTag, sol::as_table_t<std::vector<std::string>> typeTable)
    {
        fflassert(invOp >= INVOP_BEGIN);
        fflassert(invOp <  INVOP_END);

        std::set<std::u8string> typeList;
        for(const auto &type: typeTable.value()){
            typeList.insert(to_u8rawstr(type));
        }
        getNPChar()->postStartInvOp(uid, invOp, queryTag, commitTag, {typeList.begin(), typeList.end()});
    });

    bindFunction(classTable, "uidPostInvOpCost", [this](uint64_t uid, int invOp, int itemID, int seqID, int cost)
    {
        fflassert(invOp >= INVOP_BEGIN);
        fflassert(invOp <  INVOP_END);

        getNPChar()->postInvOpCost(uid, invOp, itemID, seqID, cost);
    });

    bindFunction(classTable, "uidPostStartInput", [this](uint64_t uid, std::string title, std::string commitTag, bool security)
    {
        fflassert(!title.empty());
        fflassert(!commitTag.empty());
        getNPChar()->postStartInput(uid, title, commitTag, security);
    });

    bindFunction(classTable, "uidPostXMLString", [this](uint64_t uid, std::string path, std::string xmlString)
    {
        fflassert(uid);
        fflassert(uidf::isPlayer(uid), uid, uidf::getUIDString(uid));
        getNPChar()->postXMLLayout(uid, std::move(path), std::move(xmlString));
    });

    bindFunction(classTable, "uidGetXMLSeqID", [this](uint64_t uid, sol::this_state s) -> sol::object
    {
        fflassert(uid);
        fflassert(uidf::isPlayer(uid), uid, uidf::getUIDString(uid));

        sol::state_view sv(s);
        if(const auto seqIDOpt = getNPChar()->getXMLSeqID(uid); seqIDOpt.has_value()){
            return sol::object(sv, sol::in_place_type<lua_Integer>, seqIDOpt.value());
        }
        else{
            return sol::lua_nil;
        }
    });

    constexpr static unsigned char luaScript []
    {
        #embed "npchar.lua" suffix(,)
        '\0'
    };
    pfrCheck(execRawString(to_rawcstr(luaScript)));

    if(getNPChar()->m_initScriptName.empty()){
        // spawned by servermap.addNPChar(), no script file
        // without code the spawner installs the behavior, e.g. by quest.setupInstanceNPCBehavior(), no warning for that
        if(!getNPChar()->m_initScriptCode.empty()){
            const auto chunkName = str_printf("servermap.addNPChar:%s.%s", to_cstr(DBCOM_MAPRECORD(getNPChar()->mapID()).name), getNPChar()->getNPCName().c_str());
            pfrCheck(execFile(chunkName.c_str(), getNPChar()->m_initScriptCode));
        }
    }
    else{
        pfrCheck(execFile(getNPChar()->m_initScriptName.c_str(), scriptfs::readFile(getNPChar()->m_initScriptName.c_str())));
        pfrCheck(execRawString(R"###(
            -- sanity check
            -- print warning message for NPCs that have not script installed

            if not npchar.hasEventHandler() then
                addLog(LOGTYPE_WARNING, 'No event handler installed: %s', npchar.getNPCFullName())
            end
        )###"));
    }
}

NPChar::NPChar(const SDInitNPChar &sdINPC)
    : CharObject
      {
          uidf::buildNPCUID(sdINPC.lookID, 0),
          sdINPC.mapUID,

          sdINPC.x,
          sdINPC.y,
          sdINPC.gfxDir + DIR_BEGIN, // NPC gfx dir, may not be the 8-dir, but should be in DIR_BEGIN + [0, 8)
      }
    , m_npcName(sdINPC.npcName)
    , m_initScriptName(sdINPC.scriptName)
    , m_initScriptCode(sdINPC.scriptCode)
{}

uint64_t NPChar::rollXMLSeqID(uint64_t uid)
{
    const auto added = static_cast<uint64_t>(mathf::rand());
    if(auto p = m_xmlLayoutSeqIDList.find(uid); p != m_xmlLayoutSeqIDList.end()){
        return p->second += added;
    }
    else{
        return m_xmlLayoutSeqIDList.emplace(uid, m_xmlLayoutSeqID += added).first->second;
    }
}

std::optional<uint64_t> NPChar::getXMLSeqID(uint64_t uid) const
{
    if(auto p = m_xmlLayoutSeqIDList.find(uid); p != m_xmlLayoutSeqIDList.end()){
        return p->second;
    }
    else{
        return std::nullopt;
    }
}

void NPChar::reportCO(uint64_t)
{
}

corof::awaitable<> NPChar::onActivate()
{
    co_await CharObject::onActivate();
    m_luaRunner = std::make_unique<NPChar::LuaThreadRunner>(this);
}

void NPChar::postSell(uint64_t uid)
{
    forwardNetPackage(uid, SM_NPCSELL, cerealf::serialize(SDNPCSell
    {
        .npcUID = UID(),
        .itemList = std::vector<uint32_t>(getSellList().begin(), getSellList().end()),
    }));
}

void NPChar::postAuctionItemList(uint64_t uid, int category)
{
    fflassert(uidf::isPlayer(uid), uid, uidf::getUIDString(uid));
    fflassert(category >= AUCTIONCAT_BEGIN && category < AUCTIONCAT_END, category);
    forwardNetPackage(uid, SM_AUCTIONITEMLIST, cerealf::serialize(dbQueryAuctionItemList(category), true));
}

void NPChar::postInvOpCost(uint64_t uid, int invOp, uint32_t itemID, uint32_t seqID, size_t cost)
{
    fflassert(invOp >= INVOP_BEGIN);
    fflassert(invOp <  INVOP_END);

    SMInvOpCost smIOPC;
    std::memset(&smIOPC, 0, sizeof(smIOPC));

    smIOPC.invOp = invOp;
    smIOPC.itemID = itemID;
    smIOPC.seqID = seqID;
    smIOPC.cost = to_u32(cost);

    forwardNetPackage(uid, SM_INVOPCOST, smIOPC);
}

void NPChar::postStartInvOp(uint64_t uid, int invOp, std::string queryTag, std::string commitTag, std::vector<std::u8string> typeList)
{
    fflassert(invOp >= INVOP_BEGIN);
    fflassert(invOp <  INVOP_END);

    fflassert(getXMLSeqID(uid).has_value(), uidf::getUIDString(uid));
    forwardNetPackage(uid, SM_STARTINVOP, cerealf::serialize(SDStartInvOp
    {
        .invOp = invOp,
        .uid= UID(),
        .queryTag = AESHelper(this, uid).encode(queryTag.c_str()),
        .commitTag = AESHelper(this, uid).encode(commitTag.c_str()),
        .typeList = typeList,
    }));
}

void NPChar::postStartInput(uint64_t uid, std::string title, std::string commitTag, bool security)
{
    fflassert(getXMLSeqID(uid).has_value(), uidf::getUIDString(uid));
    forwardNetPackage(uid, SM_STARTINPUT, cerealf::serialize(SDStartInput
    {
        .uid = UID(),
        .title = title,
        .commitTag = AESHelper(this, uid).encode(commitTag.c_str()),
        .security = security,
    }));
}

void NPChar::postXMLLayout(uint64_t uid, std::string path, std::string xmlString)
{
    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    if(xmlDoc.Parse(xmlString.c_str()) != tinyxml2::XML_SUCCESS){
        throw fflpanic("parse xml failed: {}", to_cstr(xmlString));
    }

    fflassert(xmlDoc.RootElement(), xmlString);
    fflassert(str_tolower(xmlDoc.RootElement()->Name()) == "layout", xmlString);

    auto fnXMLTran = [uid, npc = this](this auto &&self, tinyxml2::XMLNode *node)
    {
        if(!node){
            return;
        }
        if(auto elem = node->ToElement()){
            if(str_tolower(elem->Name()) == "event"){
                for(auto attr = elem->FirstAttribute(); attr; attr = attr->Next()){
                    if(str_tolower(attr->Name()) == "id"){
                        const_cast<tinyxml2::XMLAttribute *>(attr)->SetAttribute(AESHelper(npc, uid).encode(attr->Value()).c_str());
                        break;
                    }
                }
            }
        }

        for(auto child = node->FirstChild(); child; child = child->NextSibling()){
            self(child);
        }
    };

    rollXMLSeqID(uid);
    fnXMLTran(xmlDoc.RootElement());
    forwardNetPackage(uid, SM_NPCXMLLAYOUT, cerealf::serialize(SDNPCXMLLayout
    {
        .npcUID = UID(),
        .eventPath = std::move(path),
        .xmlLayout = xmlf::toString(xmlDoc.RootElement()),
    }));
}

corof::awaitable<uint64_t> NPChar::postAddMonster(uint32_t monsterID, int x, int y, std::string altName)
{
    SDInitCharObject sdICO = SDInitMonster
    {
        .monsterID = monsterID,
        .altName = std::move(altName),

        .mapUID = mapUID(),
        .x = x,
        .y = y,

        .strictLoc = false,
        .direction = DIR_BEGIN,
    };

    switch(const auto rmpk = co_await m_actorPod->send(uidf::getPeerCoreUID(uidf::peerIndex(mapUID())), {AM_ADDCO, cerealf::serialize(sdICO)}); rmpk.type()){
        case AM_UID:
            {
                co_return rmpk.conv<AMUID>().uid;
            }
        default:
            {
                co_return 0;
            }
    }
}

corof::awaitable<> NPChar::onActorMsg(const ActorMsgPack &mpk)
{
    switch(mpk.type()){
        case AM_QUERYCONAME:
            {
                return on_AM_QUERYCONAME(mpk);
            }
        case AM_FORCEOFF:
            {
                return on_AM_FORCEOFF(mpk);
            }
        case AM_OFFLINE:
        case AM_CODISAPPEAR:
            {
                return {};
            }
        case AM_BUY:
            {
                return on_AM_BUY(mpk);
            }
        case AM_ATTACK:
            {
                return on_AM_ATTACK(mpk);
            }
        case AM_ACTION:
            {
                return on_AM_ACTION(mpk);
            }
        case AM_NPCEVENT:
            {
                return on_AM_NPCEVENT(mpk);
            }
        case AM_OBSERVE:
            {
                return on_AM_OBSERVE(mpk);
            }
        case AM_NOTIFYDEAD:
            {
                return on_AM_NOTIFYDEAD(mpk);
            }
        case AM_QUERYCORECORD:
            {
                return on_AM_QUERYCORECORD(mpk);
            }
        case AM_QUERYLOCATION:
            {
                return on_AM_QUERYLOCATION(mpk);
            }
        case AM_QUERYSELLITEMLIST:
            {
                return on_AM_QUERYSELLITEMLIST(mpk);
            }
        case AM_REMOTECALL:
            {
                return on_AM_REMOTECALL(mpk);
            }
        case AM_BADACTORPOD:
            {
                return on_AM_BADACTORPOD(mpk);
            }
        default:
            {
                throw fflvalue(mpkName(mpk.type()));
            }
    }
}

std::vector<SDCostItem> NPChar::getCostItemList(const SDItem &item) const
{
    return
    {
        SDCostItem
        {
            .itemID = DBCOM_ITEMID(u8"金币"),
            .count  = std::max<size_t>(DBCOM_ITEMRECORD(item.itemID).price, 1), // zero price actually means not-sellable
        },
    };
}

std::set<uint32_t> NPChar::getDefaultSellItemIDList() const
{
    std::set<uint32_t> itemIDList;
    for(uint32_t itemID = 1; itemID < 1000; ++itemID){
        if(const auto &ir = DBCOM_ITEMRECORD(itemID); ir && !ir.isGold() && (std::u8string_view(ir.name) != u8"未知")){
            itemIDList.insert(itemID);
        }
    }
    return itemIDList;
}

void NPChar::fillSellItemList()
{
    for(const uint32_t itemID: getSellList()){
        const auto &ir = DBCOM_ITEMRECORD(itemID);
        if(!ir){
            throw fflpanic("selling invalid item: itemID = {}", itemID);
        }

        auto &itemListRef = m_sellItemList[itemID];
        if(ir.canStack()){
            // refresh the price for stackable item
            // always use seqID = 0 for stackable item in the list

            const auto item = createSellItem(itemID, 0);
            const auto cost = getCostItemList(item);

            itemListRef[0] = NPChar::SellItem
            {
                .item = item,
                .locked = false,
                .costList = cost,
            };

            if(itemListRef.size() != 1){
                throw fflpanic("failed to reset stackable item");
            }
        }
        else{
            const auto fillSize = std::max<size_t>(itemListRef.size(), 20 + mathf::rand() % 5);
            while(itemListRef.size() < fillSize){
                const uint32_t seqID = itemListRef.empty() ? 1 : (itemListRef.rbegin()->first + 1);
                const auto item = createSellItem(itemID, seqID);
                const auto cost = getCostItemList(item);
                itemListRef[seqID] = NPChar::SellItem
                {
                    .item = item,
                    .locked = false,
                    .costList = cost,
                };
            }
        }
    }
}

SDItem NPChar::createSellItem(uint32_t itemID, uint32_t seqID) const
{
    const auto &ir = DBCOM_ITEMRECORD(itemID);
    fflassert(ir);

    if(ir.isDress()){
        return SDItem
        {
            .itemID = itemID,
            .seqID = seqID,
            .count = 1,
            .duration = {mathf::rand<size_t>(0, ir.equip.duration + 1), to_uz(ir.equip.duration)},
            .extAttrList
            {
                SDItem::build_EA_COLOR(colorf::RGBA(mathf::rand(100, 256), mathf::rand(100, 256), mathf::rand(100, 256), 0XFF)),
            },
        };
    }
    else if(ir.isWeapon()){
        return SDItem
        {
            .itemID = itemID,
            .seqID = seqID,
            .count = 1,
            .duration = {mathf::rand<size_t>(0, ir.equip.duration + 1), to_uz(ir.equip.duration)},
            .extAttrList
            {
                SDItem::build_EA_DC(1 + mathf::rand<int>(0, 5)),
                SDItem::build_EA_MC(1 + mathf::rand<int>(0, 5)),
                SDItem::build_EA_SC(1 + mathf::rand<int>(0, 5)),

                SDItem::build_EA_BUFFID([itemID]() -> uint32_t
                {
                    switch(itemID){
                        case DBCOM_ITEMID(u8"龙纹剑"): return DBCOM_BUFFID(u8"龙纹圣光");
                        default                      : return DBCOM_BUFFID(u8"死亡威慑");
                    }
                }()),
            },
        };
    }
    else if(ir.isRing()){
        return SDItem
        {
            .itemID = itemID,
            .seqID = seqID,
            .count = 1,
            .duration = {mathf::rand<size_t>(0, ir.equip.duration + 1), to_uz(ir.equip.duration)},
            .extAttrList
            {
                SDItem::build_EA_DC(1 + mathf::rand<int>(0, 5)),
                SDItem::build_EA_BUFFID(DBCOM_BUFFID(u8"吸血鬼的诅咒")),
            },
        };
    }
    else if(ir.isHelmet()){
        return SDItem
        {
            .itemID = itemID,
            .seqID = seqID,
            .count = 1,
            .duration = {mathf::rand<size_t>(0, ir.equip.duration + 1), to_uz(ir.equip.duration)},
            .extAttrList
            {
                SDItem::build_EA_AC(1 + mathf::rand<int>(0, 5)),
                SDItem::build_EA_MAC(1 + mathf::rand<int>(0, 5)),
            },
        };
    }
    else if(to_u8sv(ir.type) == u8"矿石" || to_u8sv(ir.type) == u8"肉"){
        auto item = SDItem::buildItemList(itemID, 1).front();
        item.seqID = seqID;
        return item;
    }
    else{
        return SDItem
        {
            .itemID = itemID,
            .seqID = seqID,
            .count = 1,
            .extAttrList = {},
        };
    }
}
