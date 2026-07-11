#include "il2cpp.hpp"
#include <dlfcn.h>
#include <string>
#include <android/log.h>
#include <cstring>
#include "Il2CppResolver.h"   // AndroidUnityResolve (mihkel2)
#include "log_tags.hpp"

#define L_TAG "LETHAL"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, L_TAG, __VA_ARGS__)

using namespace Resolver;

// We no longer use the raw C-API dlsym approach. AndroidUnityResolve resolves
// classes via domain -> assemblies -> image -> class_from_name(image,...), which
// is the correct IL2CPP resolution path (the old code passed a domain where an
// image was expected, causing the null+0x135 crash).

bool il2cpp::Init() {
    if (!Resolver::Init()) { LOG("Resolver::Init failed (libil2cpp symbols missing?)"); return false; }
    MLOG("eglSwapBuffers: IL2CPP ready");
    return true;
}

void* il2cpp::GetLib() {
    // AndroidUnityResolve keeps the handle private; expose nullptr-safe.
    return nullptr;
}

Il2CppDomain* il2cpp::Domain() {
    return nullptr; // not used by the wrapper anymore
}

Il2CppClass* il2cpp::FindClass(const char* name, const char* ns) {
    // Most game classes live in Assembly-CSharp.dll. Try it first, then a few
    // common fallbacks so callers don't have to know the assembly name.
    static const char* asms[] = {
        "Assembly-CSharp.dll",
        "Assembly-CSharp-firstpass.dll",
        "UnityEngine.CoreModule.dll",
        ""  // empty = try any image (GetClass with "" won't match; handled below)
    };
    for (const char* a : asms) {
        if (a[0] == '\0') continue;
        Il2CppClass* k = Resolver::GetClass(a, ns, name);
        if (k) return k;
    }
    // Last resort: walk all images by trying common assemblies is enough; if
    // still null, return nullptr (caller logs "class not found").
    return nullptr;
}

MethodInfo* il2cpp::FindMethod(Il2CppClass* klass, const char* name, int paramCount) {
    if (!klass) return nullptr;
    uintptr_t p = Resolver::GetMethod(klass, name, paramCount);
    return (MethodInfo*)p;
}

void* il2cpp::GetMethodPointer(Il2CppClass* klass, const char* name, int paramCount) {
    if (!klass) return nullptr;
    return (void*)Resolver::GetMethod(klass, name, paramCount);
}

uintptr_t il2cpp::GetFieldOffset(Il2CppClass* klass, const char* name) {
    // AndroidUnityResolve resolves fields by name at runtime (SetFieldValue),
    // so we don't need fixed offsets. Return 0; features use Resolver directly
    // via field name instead of raw offset when needed.
    (void)klass; (void)name;
    return 0;
}

Il2CppClass* il2cpp::ObjectGetClass(Il2CppObject* obj) {
    return Resolver::GetObjectClass((Il2CppObject*)obj);
}

Il2CppObject* il2cpp::Invoke(MethodInfo* method, Il2CppObject* obj, void** params) {
    if (!method) return nullptr;
    // Auto-reward / one-shot methods we call take no parameters, so invoke with
    // just the instance. (Resolver::CallMethod reads the native pointer directly.)
    (void)params;
    return Resolver::CallMethod<Il2CppObject*>((uintptr_t)method, obj);
}

Il2CppObject* il2cpp::GetCameraMain() {
    return Resolver::Camera_GetMain();
}

bool il2cpp::WorldToScreen(float wx, float wy, float wz, float& outX, float& outY) {
    Vector3 world{ wx, wy, wz };
    Vector3 screen;
    if (!Resolver::WorldToScreen(world, screen)) return false;
    outX = screen.x; outY = screen.y;
    return true;
}

bool il2cpp::GetObjectPosition(Il2CppObject* obj, float& x, float& y, float& z) {
    if (!obj) return false;
    Vector3 p = Resolver::Component_GetPosition((Il2CppObject*)obj);
    x = p.x; y = p.y; z = p.z;
    return true;
}
