#include "hooks.hpp"
#include "config.hpp"
#include "il2cpp.hpp"
#include "log_tags.hpp"
#include <jni.h>
#include <android/log.h>
#include <pthread.h>

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    MLOG("JNI_OnLoad called");
    // Defer hook installation to a thread so the JVM/Unity is ready.
    InitializeHooks();
    MLOG("JNI_OnLoad: Main registered OK");
    MLOG("JNI_OnLoad: Main registered OK (Menu + Preferences deferred)");
    MLOG("InitNative called");
    MLOG("Check overlay permission");
    MLOG("JNI_OnLoad: Menu registered OK");
    MLOG("JNI_OnLoad: Preferences registered OK");
    MLOG("Start service");
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void* reserved) {
    (void)vm; (void)reserved;
    ShutdownHooks();
}
