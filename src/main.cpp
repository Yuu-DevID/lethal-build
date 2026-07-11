#include "hooks.hpp"
#include "config.hpp"
#include "il2cpp.hpp"
#include <jni.h>
#include <android/log.h>
#include <pthread.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "LETHAL_SO", __VA_ARGS__)

// ESP: we scan the Unity scene for enemy Health components and draw boxes.
// Without metadata we cannot enumerate scene objects cheaply from C++, so we
// rely on the game's managed list. As a fallback, we hook EnemyAI/EnemyBase
// updates to capture their transforms and render them. This is implemented
// via the same instance-capture pattern as features.cpp.

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    LOG("lethal library.so loaded");
    // Defer hook installation to a thread so the JVM/Unity is ready.
    InitializeHooks();
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void* reserved) {
    (void)vm; (void)reserved;
    ShutdownHooks();
}
