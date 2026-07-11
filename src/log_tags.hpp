#pragma once
#include <android/log.h>

// Unified log tags so the user can simply run:
//   adb logcat -s FBK Mod_Menu
//   (info-level events go to "Mod_Menu", debug/trace to "FBK")
#define MLOG(...)  __android_log_print(ANDROID_LOG_INFO,  "Mod_Menu", __VA_ARGS__)
#define MDBG(...)  __android_log_print(ANDROID_LOG_DEBUG, "FBK",      __VA_ARGS__)
