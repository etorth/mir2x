// Android only, LocalServerService runs the server in its own process ":server" through this entry
// the server reads its map and scripts from the APK through Server::assetManager, see ZSDBAssetReader and scriptfs

#include <jni.h>
#include <ctime>
#include <cstdlib>
#include <string>
#include <vector>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include "servermain.hpp"

// runs the server till it ends, returns its exit code
// the service kills its process after, the actor threads can't be joined
extern "C" JNIEXPORT jint JNICALL Java_org_mir2x_client_LocalServerService_nativeRun(JNIEnv *env, jclass, jobject assetManager, jobjectArray args)
{
    // the AAssetManager stays valid as long as the Java AssetManager does, never released, the process ends with the server
    const auto assetManagerPtr = AAssetManager_fromJava(env, env->NewGlobalRef(assetManager));

    std::vector<std::string> argList{"server"};
    for(jsize i = 0; i < env->GetArrayLength(args); ++i){
        const auto arg = static_cast<jstring>(env->GetObjectArrayElement(args, i));
        const char *chars = env->GetStringUTFChars(arg, nullptr);

        argList.emplace_back(chars);
        env->ReleaseStringUTFChars(arg, chars);
        env->DeleteLocalRef(arg);
    }

    std::vector<char *> argv;
    for(auto &arg: argList){
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    std::srand((unsigned int)std::time(nullptr));

    const auto handle = getServerHandle();
    handle->setAssetManager(assetManagerPtr);

    int rc = handle->start(static_cast<int>(argList.size()), argv.data());
    if(rc == SVRERR_NONE){
        const int launchRc = handle->launch();
        const int waitRc = handle->wait();
        rc = (waitRc != SVRERR_NONE) ? waitRc : launchRc;
    }
    return (rc == SVRERR_NONE) ? EXIT_SUCCESS : EXIT_FAILURE;
}
