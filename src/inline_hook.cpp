#include "inline_hook.hpp"
#include "vendor_And64InlineHook/And64InlineHook.hpp"
#include <android/log.h>

#define TAG "HK"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out) {
    if (!target || !replacement || !original_out) return false;
    A64HookFunction((void*)target, (void*)replacement, original_out);
    return (*original_out) != nullptr;
}

void InlineUnhook(uintptr_t target) {
    (void)target;
    // And64InlineHook does not provide an unhook API; a no-op is safe here.
}
