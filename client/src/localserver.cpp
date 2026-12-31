#include "platform.hpp"
#include <cstdio>
#include <cstdlib>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_filesystem.h>

#if MIR2X_PLATFORM_ANDROID
#include <jni.h>
#include <SDL3/SDL_system.h>
#include <android/asset_manager_jni.h>
#endif

#include "log.hpp"
#include "mathf.hpp"
#include "sysconst.hpp"
#include "serverapi.hpp"
#include "localserver.hpp"
#include "clientargparser.hpp"

extern Log *g_mir2xLog;
extern ClientArgParser *g_clientArgParser;

#if MIR2X_PLATFORM_ANDROID
// the APK's assets, the server reads the map and the scripts from them
// the global reference to the Java AssetManager is never deleted, the AAssetManager stays valid till the process ends
static AAssetManager *getAssetManager()
{
    static AAssetManager *s_assetManager = nullptr;
    if(s_assetManager){
        return s_assetManager;
    }

    auto env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());

    if(!env || !activity){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to get the activity: %s", SDL_GetError());
        return nullptr;
    }

    jobject assets = nullptr;
    const auto activityClass = env->GetObjectClass(activity);

    if(const auto method = env->GetMethodID(activityClass, "getAssets", "()Landroid/content/res/AssetManager;")){
        assets = env->CallObjectMethod(activity, method);
    }

    env->DeleteLocalRef(activityClass);
    env->DeleteLocalRef(activity);

    if(env->ExceptionCheck()){
        env->ExceptionClear();
        assets = nullptr;
    }

    if(!assets){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to call Activity.getAssets()");
        return nullptr;
    }

    s_assetManager = AAssetManager_fromJava(env, env->NewGlobalRef(assets));
    env->DeleteLocalRef(assets);
    return s_assetManager;
}

// keeps the Android Wi-Fi multicast lock in sync with NetDriver's LAN discovery flag
// the server side calls this function from its net/actor threads, which are not attached to the JVM
class AndroidLanDiscovery final: public ServerLanDiscovery
{
    private:
        JavaVM *m_javaVM = nullptr;
        jobject m_activity = nullptr;
        jmethodID m_setLanDiscoveryActive = nullptr;
        std::string m_lanDiscoveryHostName;

    public:
        AndroidLanDiscovery()
        {
            auto env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
            auto activity = static_cast<jobject>(SDL_GetAndroidActivity());

            if(!env || !activity){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to get the activity for LAN discovery lock: %s", SDL_GetError());
                return;
            }

            if(env->GetJavaVM(&m_javaVM) == JNI_OK){
                if(const auto activityClass = env->GetObjectClass(activity)){
                    m_setLanDiscoveryActive = env->GetMethodID(activityClass, "setLanDiscoveryActive", "(Z)V");
                    if(env->ExceptionCheck()){
                        env->ExceptionClear();
                        m_setLanDiscoveryActive = nullptr;
                    }

                    if(const auto getHostName = env->GetMethodID(activityClass, "getLanDiscoveryHostName", "()Ljava/lang/String;")){
                        const auto jHostName = static_cast<jstring>(env->CallObjectMethod(activity, getHostName));
                        if(env->ExceptionCheck()){
                            env->ExceptionClear();
                        }
                        else if(jHostName){
                            if(const char *hostName = env->GetStringUTFChars(jHostName, nullptr)){
                                m_lanDiscoveryHostName = hostName;
                                env->ReleaseStringUTFChars(jHostName, hostName);
                            }
                            if(env->ExceptionCheck()){
                                env->ExceptionClear();
                            }
                        }
                        if(jHostName){
                            env->DeleteLocalRef(jHostName);
                        }
                    }
                    else if(env->ExceptionCheck()){
                        env->ExceptionClear();
                    }

                    env->DeleteLocalRef(activityClass);
                }
                else if(env->ExceptionCheck()){
                    env->ExceptionClear();
                }

                if(m_setLanDiscoveryActive){
                    m_activity = env->NewGlobalRef(activity);
                }
            }

            env->DeleteLocalRef(activity);

            if(m_lanDiscoveryHostName.empty()){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to get the Android LAN discovery host name");
            }

            if(!m_javaVM || !m_activity || !m_setLanDiscoveryActive){
                g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to set up the Android LAN discovery lock");
            }
        }

        ~AndroidLanDiscovery() override
        {
            if(!m_javaVM || !m_activity){
                return;
            }

            JNIEnv *env = nullptr;
            bool attached = false;
            if(m_javaVM->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_EDETACHED){
                if(m_javaVM->AttachCurrentThread(&env, nullptr) == JNI_OK){
                    attached = true;
                }
            }

            if(env){
                env->DeleteGlobalRef(m_activity);
                if(attached){
                    m_javaVM->DetachCurrentThread();
                }
            }
        }

    public:
        std::string getLanDiscoveryHostName() const override
        {
            return m_lanDiscoveryHostName;
        }

        void setLanDiscoveryActive(bool active) override
        {
            if(!m_javaVM || !m_activity || !m_setLanDiscoveryActive){
                return;
            }

            JNIEnv *env = nullptr;
            bool attached = false;
            const jint status = m_javaVM->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6);
            if(status == JNI_EDETACHED){
                if(m_javaVM->AttachCurrentThread(&env, nullptr) != JNI_OK){
                    return;
                }
                attached = true;
            }
            else if(status != JNI_OK || !env){
                return;
            }

            env->CallVoidMethod(m_activity, m_setLanDiscoveryActive, active ? JNI_TRUE : JNI_FALSE);
            if(env->ExceptionCheck()){
                env->ExceptionClear();
                g_mir2xLog->addLog(LOGTYPE_WARNING, "MainActivity.setLanDiscoveryActive() failed");
            }

            if(attached){
                m_javaVM->DetachCurrentThread();
            }
        }
};
#endif

LocalServer::~LocalServer()
{
    try{
        stop();
    }
    catch(const std::exception &e){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to stop local server in destructor: %s", e.what());
    }
    catch(...){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Failed to stop local server in destructor: unknown error");
    }
}

void LocalServer::onLog(int logType, const std::vector<std::string> &lines)
{
    // the server writes all lines to its own log file too
    // Android: its own log is logcat with its own tag, the client's log is logcat too
    if(MIR2X_PLATFORM_ANDROID || (logType == Log::LOGTYPEV_TRACE)){
        return;
    }

    for(const auto &line: lines){
        g_mir2xLog->addLog({static_cast<Log::LogType>(logType), __FILE__, __LINE__, __PRETTY_FUNCTION__}, "[server] %s", line.c_str());
    }
}

bool LocalServer::start(int port, bool discoverable)
{
    if(running()){
        return false;
    }

    // an aborted server is kept with its threads, it can't start again
    if(getServerHandle()->queryStatus() == SVRSTAT_ABORTED){
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Local server can't start again after it aborted");
        return false;
    }

#if MIR2X_PLATFORM_ANDROID
    const auto assetManager = getAssetManager();
    if(!assetManager){
        return false;
    }

    if(!m_lanDiscovery){
        m_lanDiscovery = std::make_unique<AndroidLanDiscovery>();
    }
#endif

    // the database is the only file the server writes besides its log, the install dir may be read-only
    // Android: the app's files directory, iOS: the app's Application Support directory
    std::string dbPath = "mir2x.db3";
    if(char *prefPath = SDL_GetPrefPath("mir2x", "mir2x")){
        dbPath = std::string(prefPath) + dbPath;
        SDL_free(prefPath);
    }
    else{
        g_mir2xLog->addLog(LOGTYPE_WARNING, "SDL_GetPrefPath() failed: %s, local server uses %s", SDL_GetError(), dbPath.c_str());
    }

    // the client's resources pack the server's map too, the scripts are installed in server/script
    // Android: both are asset paths inside the APK, a res directory in the app's files directory isn't used
    // iOS: both are in the app bundle, SDL makes it the working directory
    m_adminKey = mathf::randstr(SYS_ADMINKEYSIZE);

    m_args =
    {
        "server",
        "--client-port=" + std::to_string(port),
#if MIR2X_PLATFORM_ANDROID
        "--map-path=res/map/mapbin.zsdb",
#else
        "--map-path=" + g_clientArgParser->resPath + "/map/mapbin.zsdb",
#endif
        "--script-path=server/script",
        "--db-path=" + dbPath,
        "--admin-key=" + m_adminKey,
    };

    if(!g_clientArgParser->localServerPassword.empty()){
        m_args.push_back("--password=" + g_clientArgParser->localServerPassword);
    }

    if(!g_clientArgParser->logDir.empty()){
        m_args.push_back("--log-dir=" + g_clientArgParser->logDir);
    }
#if MIR2X_PLATFORM_IOS
    // the server's default log dir, /tmp/, isn't writable, log to Documents like the client, see SDL_AppInit()
    else if(const char *logDir = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)){
        m_args.push_back(std::string("--log-dir=") + logDir);
    }
    else{
        g_mir2xLog->addLog(LOGTYPE_WARNING, "SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS) failed: %s", SDL_GetError());
        return false;
    }
#endif

    if(g_clientArgParser->disableProfiler){
        m_args.push_back("--disable-profiler");
    }

    if(!discoverable){
        m_args.push_back("--disable-lan-discoverable");
    }

    std::string cmdLine;
    m_argv.clear();

    for(auto &arg: m_args){
        const auto showArg = [&arg]() -> std::string
        {
            if(arg.starts_with("--admin-key=")){
                return "--admin-key=***";
            }
            if(arg.starts_with("--password=")){
                return "--password=***";
            }
            return arg;
        }();

        cmdLine += (cmdLine.empty() ? "" : " ") + showArg;
        m_argv.push_back(arg.data());
    }
    m_argv.push_back(nullptr);

    g_mir2xLog->addLog(LOGTYPE_INFO, "Start local server: %s", cmdLine.c_str());

    m_result = SVRERR_NONE;
    m_threadDone = false;

#if MIR2X_PLATFORM_ANDROID
    m_thread = std::thread([assetManager, this]
#else
    m_thread = std::thread([this]
#endif
    {
        int rc = SVRERR_FAILED;
        try{
            const auto handle = getServerHandle();
            rc = handle->initialize(static_cast<int>(m_args.size()), m_argv.data(), ServerHandle::InitArgs
            {
                .observer = this,
                .lanDiscovery = m_lanDiscovery.get(),
#if MIR2X_PLATFORM_ANDROID
                .assetManager = assetManager,
#endif
            });

            if(rc == SVRERR_NONE){
                const int launchRc = handle->launch();
                const int   waitRc = handle->  wait();
                rc = (waitRc != SVRERR_NONE) ? waitRc : launchRc;
            }
        }
        catch(const std::exception &e){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Local server failed: %s", e.what());
        }
        catch(...){
            g_mir2xLog->addLog(LOGTYPE_WARNING, "Local server failed: unknown error");
        }

        m_result = rc;
        m_threadDone = true;
    });
    return true;
}

void LocalServer::joinThread()
{
    m_thread.join();
    if(m_result == SVRERR_NONE){
        g_mir2xLog->addLog(LOGTYPE_INFO, "Local server stopped");
    }
    else{
        g_mir2xLog->addLog(LOGTYPE_WARNING, "Local server failed: %s", getServerHandle()->lastError().c_str());
    }
}

bool LocalServer::running()
{
    if(m_thread.joinable() && m_threadDone.load()){
        joinThread();
    }
    return m_thread.joinable();
}

int LocalServer::status() const
{
    return getServerHandle()->queryStatus();
}

bool LocalServer::failed()
{
    return !running() && (m_result != SVRERR_NONE);
}

void LocalServer::stop()
{
    // a request with no run on would stop the next run at once
    if(running()){
        g_mir2xLog->addLog(LOGTYPE_INFO, "Stopping local server");
        getServerHandle()->requestStop();
        joinThread();
    }

    if(getServerHandle()->queryStatus() == SVRSTAT_ABORTED){
        // its actor threads may still run and use the server, returning from main() would destroy it under them
        g_mir2xLog->addLog(LOGTYPE_FATAL, "Local server aborted, exit at once");
        std::fflush(nullptr);
        std::_Exit(EXIT_FAILURE);
    }
}
