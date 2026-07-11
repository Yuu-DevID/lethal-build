#pragma once
#include <cstdint>
#include <cstddef>

// Minimal IL2CPP C-API bindings used to resolve classes / methods / fields
// at runtime from libil2cpp.so (no metadata headers needed).

struct Il2CppClass;
struct Il2CppObject;
struct Il2CppDomain;
struct Il2CppAssembly;
struct Il2CppImage;
struct FieldInfo;
struct MethodInfo;
struct Il2CppString;

namespace il2cpp {

// Call once after libil2cpp.so is loaded.
bool Init();
void* GetLib();

Il2CppDomain* Domain();
Il2CppClass* FindClass(const char* name, const char* ns = "");
MethodInfo* FindMethod(Il2CppClass* klass, const char* name, int paramCount = -1);
// Native code pointer of a method (what Dobby hooks). May be null if not JITed yet.
void* GetMethodPointer(Il2CppClass* klass, const char* name, int paramCount = -1);
uintptr_t GetFieldOffset(Il2CppClass* klass, const char* name);

Il2CppClass* ObjectGetClass(Il2CppObject* obj);

// Invoke a method on an object (or static if obj==nullptr). Returns the object result.
Il2CppObject* Invoke(MethodInfo* method, Il2CppObject* obj, void** params);

Il2CppObject* GetCameraMain();
// Project a world (x,y,z) to screen (outX,outY). Returns true if in front of camera.
bool WorldToScreen(float wx, float wy, float wz, float& outX, float& outY);

// Read a Vector3 (3 floats) field/property by invoking a getter returning Vector3.
bool GetObjectPosition(Il2CppObject* obj, float& x, float& y, float& z);

} // namespace il2cpp
