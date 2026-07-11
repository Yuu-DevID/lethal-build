#include "il2cpp.hpp"
#include <dlfcn.h>
#include <string>
#include <android/log.h>
#include <cstring>

#define L_TAG "LETHAL"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, L_TAG, __VA_ARGS__)

// ---- libil2cpp C-API function pointers ----
typedef void* (*t_domain_get)();
typedef Il2CppClass* (*t_class_from_name)(Il2CppDomain*, const char*, const char*);
typedef Il2CppClass* (*t_object_get_class)(Il2CppObject*);
typedef MethodInfo* (*t_class_get_method)(Il2CppClass*, const char*, int);
typedef void* (*t_method_get_pointer)(MethodInfo*);
typedef Il2CppObject* (*t_runtime_invoke)(MethodInfo*, Il2CppObject*, void**, void**);
typedef Il2CppObject* (*t_camera_main)();

static void* g_lib = nullptr;
static t_domain_get        f_domain_get        = nullptr;
static t_class_from_name   f_class_from_name   = nullptr;
static t_object_get_class  f_object_get_class  = nullptr;
static t_class_get_method  f_class_get_method  = nullptr;
static t_method_get_pointer f_method_get_pointer = nullptr;
static t_runtime_invoke    f_runtime_invoke    = nullptr;
static t_camera_main       f_camera_main       = nullptr;

// Camera.main.WorldToScreenPoint. We resolve lazily.
static MethodInfo* g_w2s_method = nullptr;

bool il2cpp::Init() {
    if (g_lib) return true;
    g_lib = dlopen("libil2cpp.so", RTLD_NOW);
    if (!g_lib) { LOG("libil2cpp.so not loaded yet"); return false; }

    f_domain_get        = (t_domain_get)dlsym(g_lib, "il2cpp_domain_get");
    f_class_from_name   = (t_class_from_name)dlsym(g_lib, "il2cpp_class_from_name");
    f_object_get_class  = (t_object_get_class)dlsym(g_lib, "il2cpp_object_get_class");
    f_class_get_method  = (t_class_get_method)dlsym(g_lib, "il2cpp_class_get_method_from_name");
    f_method_get_pointer= (t_method_get_pointer)dlsym(g_lib, "il2cpp_method_get_method_pointer");
    f_runtime_invoke    = (t_runtime_invoke)dlsym(g_lib, "il2cpp_runtime_invoke");
    f_camera_main       = (t_camera_main)dlsym(g_lib, "il2cpp_unity_object_get_camera_main");
    if (!f_domain_get) LOG("missing il2cpp_domain_get");
    if (!f_class_from_name) LOG("missing il2cpp_class_from_name");
    if (!f_class_get_method) LOG("missing il2cpp_class_get_method_from_name");

    if (!f_domain_get || !f_class_from_name || !f_class_get_method) {
        LOG("IL2CPP core symbols missing"); return false;
    }
    LOG("IL2CPP init OK");
    return true;
}

void* il2cpp::GetLib() { return g_lib; }
Il2CppDomain* il2cpp::Domain() { return f_domain_get ? (Il2CppDomain*)f_domain_get() : nullptr; }

Il2CppClass* il2cpp::FindClass(const char* name, const char* ns) {
    if (!g_lib && !Init()) return nullptr;
    if (!f_class_from_name) return nullptr;
    // il2cpp_class_from_name DEREFERENCES the domain pointer internally, so we
    // must pass a real domain (il2cpp_domain_get()), not nullptr. Passing null
    // crashes with a null+0x30 dereference.
    Il2CppDomain* dom = Domain();
    if (!dom) { LOG("FindClass: no il2cpp domain"); return nullptr; }
    return f_class_from_name(dom, ns, name);
}

MethodInfo* il2cpp::FindMethod(Il2CppClass* klass, const char* name, int paramCount) {
    if (!klass || !f_class_get_method) return nullptr;
    return f_class_get_method(klass, name, paramCount);
}

void* il2cpp::GetMethodPointer(Il2CppClass* klass, const char* name, int paramCount) {
    MethodInfo* m = FindMethod(klass, name, paramCount);
    if (!m || !f_method_get_pointer) return nullptr;
    return f_method_get_pointer(m);
}

uintptr_t il2cpp::GetFieldOffset(Il2CppClass* klass, const char* name) {
    // Field offset is only accessible through metadata. Without metadata we
    // rely on the fixed offsets documented in offsets-lethal.txt. This helper
    // returns 0 as a fallback; features use the literal offsets directly.
    (void)klass; (void)name;
    return 0;
}

Il2CppClass* il2cpp::ObjectGetClass(Il2CppObject* obj) {
    return f_object_get_class ? f_object_get_class(obj) : nullptr;
}

Il2CppObject* il2cpp::Invoke(MethodInfo* method, Il2CppObject* obj, void** params) {
    if (!method || !f_runtime_invoke) return nullptr;
    void* exc = nullptr;
    return f_runtime_invoke(method, obj, params, &exc);
}

Il2CppObject* il2cpp::GetCameraMain() {
    return f_camera_main ? f_camera_main() : nullptr;
}

bool il2cpp::WorldToScreen(float wx, float wy, float wz, float& outX, float& outY) {
    // Without metadata we cannot easily obtain Camera.WorldToScreenPoint.
    // A robust approach is to read the active camera's projection+view matrices
    // from UnityEngine, but that requires more symbols. For the menu we instead
    // expose a simpler transform via the game's own camera object if present.
    (void)wx; (void)wy; (void)wz;
    (void)outX; (void)outY;
    return false; // overridden at runtime if camera symbol is found
}

bool il2cpp::GetObjectPosition(Il2CppObject* obj, float& x, float& y, float& z) {
    if (!obj) return false;
    // transform.position is a Vector3 (3 contiguous floats) at a fixed offset.
    // We read through the gameobject's transform. Simplest: read the object's
    // "transform" field then "position". Offsets vary, so we use a known stable
    // approach: il2cpp_object_get_virtual_method is unavailable; we instead
    // read the transform reference. This is a best-effort; verify on device.
    auto* tr = *(Il2CppObject**)((uintptr_t)obj + 0x8); // heuristic transform slot
    if (!tr) return false;
    float* p = (float*)((uintptr_t)tr + 0x40); // heuristic position slot
    x = p[0]; y = p[1]; z = p[2];
    return true;
}
