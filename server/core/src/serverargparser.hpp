#pragma once
#include <thread>
#include <cstdint>
#include "totype.hpp"
#include "fflerror.hpp"
#include "argf.hpp"
#include "dbcomid.hpp"
#include "serdesmsg.hpp"

class ServerArgParser
{
    public:
        // ** specified by master and slave
        // ** both sides need

        const bool slave;                               // "--slave"
        const bool disableProfiler;                     // "--disable-profiler"
        const bool disableRandomPushPending;            // "--disable-random-push-pending"

        const int actorPoolThread;                      // "--actor-pool-thread"
        const int actorPoolThreadSteal;                 // "--actor-pool-thread-steal"
        const std::pair<int, bool> peerPort;            // "--peer-port"
        const std::string bindAddress;                  // "--bind-address", for the client port and the peer port, e.g. 127.0.0.1 for a local server
        const std::string logDir;                       // "--log-dir"

    public:
        struct SlaveOnlyConfig
        {
            // ** specified by slave only
            // ** master doesn't need

            const std::string masterIP;                 // "--master-ip"
            const std::pair<int, bool> masterPort;      // "--master-port"
        };

        struct MasterOnlyConfig
        {
            // ** specified by master only
            // ** slave doesn't need

            const int textFont;                         // "--text-font"
            const bool autoLaunch;                      // "--auto-launch"
            const bool disableQuestScript;              // "--disable-quest-script"
            const bool disableLanDiscoverable;          // "--disable-lan-discoverable", replies no LAN discovery requests at launch

            const std::pair<int, bool> clientPort;      // "--client-port"
            const std::string dbPath;                   // "--db-path", the database, the only file the server writes

            // fill ServerConfig, the configure window starts from them
            const std::string mapPath;                  // "--map-path"
            const std::string scriptPath;               // "--script-path"
            const std::string password;                 // "--password", the launch password, empty by default as --auto-launch uses
            const std::string adminKey;                 // "--admin-key", 16-byte key for server admin operations, empty disables

            const int maxPlayerCount;                   // "--max-player-count"

            const double experienceRate;                // "--experience-rate"
            const double dropRate;                      // "--drop-rate"
            const double goldRate;                      // "--gold-rate"

            const int simulateNetworkDelay;             // "--simulate-network-delay"
            const int simulateNetworkJitter;            // "--simulate-network-jitter"

            const std::pair<int, bool> preloadMap;      // "--preload-map"
            const std::string          loadSingleQuest; // "--load-single-quest"

            bool preloadMapCheck(uint32_t mapID) const
            {
                if(preloadMap.second){
                    return false;
                }

                if(preloadMap.first){
                    return preloadMap.first == to_d(mapID);
                }

                return true;
            }
        };

        struct MasterSharedConfig
        {
            // ** specified by master only
            // ** forward to slave side, slave needs

            int logicalFPS;                             // "--logical-fps"
            int summonCount;                            // "--summon-count", max live pets per player, 0 means no limit
            int maxActionQueueSize;                     // "--max-action-queue-size"

            bool lightMasterServer;                     // "--light-master-server"

            bool disableLearnMagicCheckJob;             // "--disable-learn-magic-check-job"
            bool disableLearnMagicCheckLevel;           // "--disable-learn-magic-check-level"
            bool disableLearnMagicCheckPrior;           // "--disable-learn-magic-check-prior"

            bool traceActorMessage;                     // "--trace-actor-message"
            bool traceActorMessageCount;                // "--trace-actor-message-count"
            bool tracePlayerPullback;                   // "--trace-player-pullback"
            bool enableUniqueActorMessageID;            // "--enable-unique-actor-message-id"

            bool disablePetSpawn;                       // "--disable-pet-spawn"
            bool disableGuardSpawn;                     // "--disable-guard-spawn"
            bool disableMonsterSpawn;                   // "--disable-monster-spawn"
            bool disableNPCSpawn;                       // "--disable-npc-spawn"

            bool disableMapScript;                      // "--disable-map-script"
            bool disableNextMoveTime;                   // "--disable-next-move-time"
            bool disableMonsterIdleWait;                // "--disable-monster-idle-wait"

            bool showStrikeGrid;                        // "--show-strike-grid"

            template<typename Archive> void serialize(Archive & ar)
            {
                ar(logicalFPS, summonCount, maxActionQueueSize, lightMasterServer, disableLearnMagicCheckJob, disableLearnMagicCheckLevel, disableLearnMagicCheckPrior, traceActorMessage, traceActorMessageCount, tracePlayerPullback, enableUniqueActorMessageID, disablePetSpawn, disableGuardSpawn, disableMonsterSpawn, disableNPCSpawn, disableMapScript, disableNextMoveTime, disableMonsterIdleWait, showStrikeGrid);
            }
        };

    private:
        const SlaveOnlyConfig m_slaveOnlyConfig;
        const MasterOnlyConfig m_masterOnlyConfig;
        std::unique_ptr<const MasterSharedConfig> m_masterSharedConfig;

    public:
        const auto &masterConfig() const
        {
            if(this->slave){
                throw fflpanic("master config is not available in slave mode");
            }
            return m_masterOnlyConfig;
        }

        const auto &slaveConfig() const
        {
            if(!this->slave){
                throw fflpanic("slave config is not available in master mode");
            }
            return m_slaveOnlyConfig;
        }

        const auto &sharedConfig() const
        {
            if(!m_masterSharedConfig){
                throw fflpanic("master shared config is not available");
            }
            return *m_masterSharedConfig;
        }

    public:
        ServerArgParser(const argf::parser &parser)
            // master & slave
            : slave                   (argf::parseInteger<bool>(parseString(parser, "--slave",                       true,        argf::BAN, argf::OPT, true, true), "slave",                       argf::checkPass<bool>,           false, true).first)
            , disableProfiler         (argf::parseInteger<bool>(parseString(parser, "--disable-profiler",            this->slave, argf::OPT, argf::OPT, true, true), "disable-profiler",            argf::checkPass<bool>,           false, true).first)
            , disableRandomPushPending(argf::parseInteger<bool>(parseString(parser, "--disable-random-push-pending", this->slave, argf::OPT, argf::OPT, true, true), "disable-random-push-pending", argf::checkPass<bool>,           false, true).first)
            , actorPoolThread         (argf::parseInteger<int> (parseString(parser, "--actor-pool-thread",           this->slave, argf::OPT, argf::OPT            ), "actor-pool-thread",           argf::checkPositive,             cpuCount() ).first)
            , actorPoolThreadSteal    (argf::parseInteger<int> (parseString(parser, "--actor-pool-thread-steal",     this->slave, argf::OPT, argf::OPT            ), "actor-pool-thread-steal",     argf::checkNonNegative,          32         ).first)
            , peerPort                (argf::parseInteger<int> (parseString(parser, "--peer-port",                   this->slave, argf::OPT, argf::OPT            ), "peer-port",                   argf::checkUserListenPort(true), this->slave ? 0 : argf::defVal::masterPeerPort))
            , bindAddress             (                         parseString(parser, "--bind-address",                this->slave, argf::OPT, argf::OPT            ).value_or(std::string("0.0.0.0")))
            , logDir                  (                         parseString(parser, "--log-dir",                     this->slave, argf::OPT, argf::OPT            ).value_or(std::string{}))

            // slave only
            , m_slaveOnlyConfig
              {
                  .masterIP   = (                        parseString(parser, "--master-ip",   this->slave, argf::BAN, argf::REQ).value_or(std::string{})),
                  .masterPort = (argf::parseInteger<int>(parseString(parser, "--master-port", this->slave, argf::BAN, argf::OPT), "master-port", argf::checkUserListenPort(false), argf::defVal::masterPeerPort)),
              }

            // master only
            , m_masterOnlyConfig
              {
                  .textFont              = (argf::parseInteger<int>   (parseString(parser, "--text-font",               this->slave, argf::OPT, argf::BAN            ), "text-font",               argf::checkNonNegative, 0          ).first),
                  .autoLaunch            = (argf::parseInteger<bool>  (parseString(parser, "--auto-launch",             this->slave, argf::OPT, argf::BAN, true, true), "auto-launch",             argf::checkPass<bool>,  false, true).first),
                  .disableQuestScript    = (argf::parseInteger<bool>  (parseString(parser, "--disable-quest-script",    this->slave, argf::OPT, argf::BAN, true, true), "disable-quest-script",    argf::checkPass<bool>,  false, true).first),
                  .disableLanDiscoverable= (argf::parseInteger<bool>  (parseString(parser, "--disable-lan-discoverable", this->slave, argf::OPT, argf::BAN, true, true), "disable-lan-discoverable", argf::checkPass<bool>, false, true).first),
                  .clientPort            = (argf::parseInteger<int>   (parseString(parser, "--client-port",             this->slave, argf::OPT, argf::BAN            ), "client-port",             argf::checkUserListenPort(false), argf::defVal::clientPort)),
                  .dbPath                = (                           parseString(parser, "--db-path",                 this->slave, argf::OPT, argf::BAN            ).value_or(std::string("mir2x.db3"))),
                  .mapPath               = (                           parseString(parser, "--map-path",                this->slave, argf::OPT, argf::BAN            ).value_or(std::string("map/mapbin.zsdb"))),
                  .scriptPath            = (                           parseString(parser, "--script-path",             this->slave, argf::OPT, argf::BAN            ).value_or(std::string("script"))),
                  .password              = (                           parseString(parser, "--password",                this->slave, argf::OPT, argf::BAN, true      ).value_or(std::string{})),
                  .adminKey              = (argf::checkAdminKey("admin-key", parseString(parser, "--admin-key",          this->slave, argf::OPT, argf::BAN            ).value_or(std::string{}))),
                  .maxPlayerCount        = (argf::parseInteger<int>   (parseString(parser, "--max-player-count",        this->slave, argf::OPT, argf::BAN            ), "max-player-count",        argf::checkPositive,        5000).first),
                  .experienceRate        = (argf::parseDecimal<double>(parseString(parser, "--experience-rate",         this->slave, argf::OPT, argf::BAN            ), "experience-rate",         argf::checkNonNegativeReal, 1.0 ).first),
                  .dropRate              = (argf::parseDecimal<double>(parseString(parser, "--drop-rate",               this->slave, argf::OPT, argf::BAN            ), "drop-rate",               argf::checkNonNegativeReal, 1.0 ).first),
                  .goldRate              = (argf::parseDecimal<double>(parseString(parser, "--gold-rate",               this->slave, argf::OPT, argf::BAN            ), "gold-rate",               argf::checkNonNegativeReal, 1.0 ).first),
                  .simulateNetworkDelay  = (argf::parseInteger<int>   (parseString(parser, "--simulate-network-delay",  this->slave, argf::OPT, argf::BAN            ), "simulate-network-delay",  argf::checkNonNegative, 0       ).first),
                  .simulateNetworkJitter = (argf::parseInteger<int>   (parseString(parser, "--simulate-network-jitter", this->slave, argf::OPT, argf::BAN            ), "simulate-network-jitter", argf::checkNonNegative, 0       ).first),
                  .preloadMap            = (argf::parseMapIDString    (parseString(parser, "--preload-map",             this->slave, argf::OPT, argf::BAN, true      ), "preload-map",             true, 0, 0)),
                  .loadSingleQuest       = (                           parseString(parser, "--load-single-quest",       this->slave, argf::OPT, argf::BAN            ).value_or(std::string{})),
              }

            // master only, forward to slave
            , m_masterSharedConfig([&parser, this]() -> std::unique_ptr<const MasterSharedConfig>
              {
                  // always parse even it's slave mode
                  // this helps to report errors

                  std::unique_ptr<const MasterSharedConfig> configPtr(new MasterSharedConfig
                  {
                      .logicalFPS                  = (argf::parseInteger<int> (parseString(parser, "--logical-fps",                     this->slave, argf::OPT, argf::BAN            ), "logical-fps",                     argf::checkPositive,             1).first),
                      .summonCount                 = (argf::parseInteger<int> (parseString(parser, "--summon-count",                    this->slave, argf::OPT, argf::BAN            ), "summon-count",                    argf::checkNonNegative,          1).first),
                      .maxActionQueueSize          = (argf::parseInteger<int> (parseString(parser, "--max-action-queue-size",           this->slave, argf::OPT, argf::BAN            ), "max-action-queue-size",           argf::checkNonNegative,          0).first),
                      .lightMasterServer           = (argf::parseInteger<bool>(parseString(parser, "--light-master-server",             this->slave, argf::OPT, argf::BAN, true, true), "light-master-server",             argf::checkPass<bool>, false, true).first),
                      .disableLearnMagicCheckJob   = (argf::parseInteger<bool>(parseString(parser, "--disable-learn-magic-check-job",   this->slave, argf::OPT, argf::BAN, true, true), "disable-learn-magic-check-job",   argf::checkPass<bool>, false, true).first),
                      .disableLearnMagicCheckLevel = (argf::parseInteger<bool>(parseString(parser, "--disable-learn-magic-check-level", this->slave, argf::OPT, argf::BAN, true, true), "disable-learn-magic-check-level", argf::checkPass<bool>, false, true).first),
                      .disableLearnMagicCheckPrior = (argf::parseInteger<bool>(parseString(parser, "--disable-learn-magic-check-prior", this->slave, argf::OPT, argf::BAN, true, true), "disable-learn-magic-check-prior", argf::checkPass<bool>, false, true).first),
                      .traceActorMessage           = (argf::parseInteger<bool>(parseString(parser, "--trace-actor-message",             this->slave, argf::OPT, argf::BAN, true, true), "trace-actor-message",             argf::checkPass<bool>, false, true).first),
                      .traceActorMessageCount      = (argf::parseInteger<bool>(parseString(parser, "--trace-actor-message-count",       this->slave, argf::OPT, argf::BAN, true, true), "trace-actor-message-count",       argf::checkPass<bool>, false, true).first),
                      .tracePlayerPullback         = (argf::parseInteger<bool>(parseString(parser, "--trace-player-pullback",           this->slave, argf::OPT, argf::BAN, true, true), "trace-player-pullback",           argf::checkPass<bool>, false, true).first),
                      .enableUniqueActorMessageID  = (argf::parseInteger<bool>(parseString(parser, "--enable-unique-actor-message-id",  this->slave, argf::OPT, argf::BAN, true, true), "enable-unique-actor-message-id",  argf::checkPass<bool>, false, true).first),
                      .disablePetSpawn             = (argf::parseInteger<bool>(parseString(parser, "--disable-pet-spawn",               this->slave, argf::OPT, argf::BAN, true, true), "disable-pet-spawn",               argf::checkPass<bool>, false, true).first),
                      .disableGuardSpawn           = (argf::parseInteger<bool>(parseString(parser, "--disable-guard-spawn",             this->slave, argf::OPT, argf::BAN, true, true), "disable-guard-spawn",             argf::checkPass<bool>, false, true).first),
                      .disableMonsterSpawn         = (argf::parseInteger<bool>(parseString(parser, "--disable-monster-spawn",           this->slave, argf::OPT, argf::BAN, true, true), "disable-monster-spawn",           argf::checkPass<bool>, false, true).first),
                      .disableNPCSpawn             = (argf::parseInteger<bool>(parseString(parser, "--disable-npc-spawn",               this->slave, argf::OPT, argf::BAN, true, true), "disable-npc-spawn",               argf::checkPass<bool>, false, true).first),
                      .disableMapScript            = (argf::parseInteger<bool>(parseString(parser, "--disable-map-script",              this->slave, argf::OPT, argf::BAN, true, true), "disable-map-script",              argf::checkPass<bool>, false, true).first),
                      .disableNextMoveTime         = (argf::parseInteger<bool>(parseString(parser, "--disable-next-move-time",          this->slave, argf::OPT, argf::BAN, true, true), "disable-next-move-time",          argf::checkPass<bool>, false, true).first),
                      .disableMonsterIdleWait      = (argf::parseInteger<bool>(parseString(parser, "--disable-monster-idle-wait",       this->slave, argf::OPT, argf::BAN, true, true), "disable-monster-idle-wait",       argf::checkPass<bool>, false, true).first),
                      .showStrikeGrid              = (argf::parseInteger<bool>(parseString(parser, "--show-strike-grid",                this->slave, argf::OPT, argf::BAN, true, true), "show-strike-grid",                argf::checkPass<bool>, false, true).first),
                  });

                  if(this->slave){
                      return nullptr; // drop the parsed result, report error only
                  }
                  else{
                      return configPtr;
                  }
              }())
        {}

    public:
        const char *runMode(bool cap = false) const
        {
            return slave ? (cap ? "Slave" : "slave") : (cap ? "Master" : "master");
        }

        void setSharedConfig(ServerArgParser::MasterSharedConfig sharedConfig)
        {
            if(m_masterSharedConfig){
                throw fflpanic("overwriting shared config is not allowed");
            }
            else{
                m_masterSharedConfig = std::make_unique<MasterSharedConfig>(std::move(sharedConfig));
            }
        }

    private:
        static int cpuCount()
        {
            if(const auto c = std::thread::hardware_concurrency(); c > 0){
                return static_cast<int>(c);
            }
            else{
                return 16;
            }
        }

        static std::optional<std::string> parseString(const argf::parser &parser, const std::string &opt,
                bool slave,         // current mode

                int optInMaster,    // req/opt/ban in master
                int optInSlave,     // req/opt/ban in slave

                bool allowEmptyInMaster = false, // option value can be empty in master
                bool allowEmptyInSlave  = false) // option value can be empty in slave
        {
            fflassert(str_haschar(opt));
            const auto optVal = parser.get_option(opt);

            switch(slave ? optInSlave : optInMaster){
                case argf::REQ:
                    {
                        if(!optVal.has_value()){
                            throw fflpanic("missing required option in {} mode: {}", slave ? "slave" : "master", opt);
                        }
                        break;
                    }
                case argf::BAN:
                    {
                        if(optVal.has_value()){
                            throw fflpanic("invalid option in {} mode: {}", slave ? "slave" : "master", opt);
                        }
                        break;
                    }
                default:
                    {
                        break;
                    }
            }

            if(optVal.has_value() && optVal.value().empty() && !(slave ? allowEmptyInSlave : allowEmptyInMaster)){
                throw fflpanic("invalid empty option value in {} mode: {}", slave ? "slave" : "master", opt);
            }
            return optVal;
        }
};
