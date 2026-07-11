cmake_minimum_required(VERSION 3.22.1)
project(lethal LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# KittyMemoryEx pulls in the Keystone assembler for MemoryPatch::createWithAsm.
# We only use createWithBytes, so disable Keystone to avoid linking libkeystone.
add_definitions(-DkNO_KEYSTONE)
set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(EXT_DIR ${CMAKE_CURRENT_SOURCE_DIR})

# ---- imgui ----
set(IMGUI_DIR ${EXT_DIR}/imgui)
set(IMGUI_SRC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_android.cpp
)

# ---- KittyMemoryEx (flat dir) — includes MemoryPatch, KittyUtils, etc. ----
set(KMX_DIR ${EXT_DIR}/KittyMemoryEx/KittyMemoryEx)
set(KMX_SRC
    ${KMX_DIR}/KittyMemoryEx.cpp
    ${KMX_DIR}/KittyIOFile.cpp
    ${KMX_DIR}/KittyMemOp.cpp
    ${KMX_DIR}/KittyMemoryMgr.cpp
    ${KMX_DIR}/KittyPtrValidator.cpp
    ${KMX_DIR}/KittyScanner.cpp
    ${KMX_DIR}/KittyTrace.cpp
    ${KMX_DIR}/KittyUtils.cpp
    ${KMX_DIR}/MemoryBackup.cpp
    ${KMX_DIR}/MemoryPatch.cpp
)

# ---- AndroidUnityResolve (mihkel2) — runtime IL2CPP resolver ----
set(AUR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor_AndroidUnityResolve)
set(AUR_SRC
    ${AUR_DIR}/Il2CppResolver.cpp
)

# ---- And64InlineHook (Rprop) — battle-tested ARM64 inline hook (used by libfbk.so) ----
set(A64_DIR ${SRC_DIR}/vendor_And64InlineHook)
set(A64_SRC
    ${A64_DIR}/And64InlineHook.cpp
)

add_library(lethal SHARED
    ${SRC_DIR}/main.cpp
    ${SRC_DIR}/il2cpp.cpp
    ${SRC_DIR}/features.cpp
    ${SRC_DIR}/menu.cpp
    ${SRC_DIR}/hooks.cpp
    ${SRC_DIR}/inline_hook.cpp
    ${IMGUI_SRC}
    ${KMX_SRC}
    ${AUR_SRC}
    ${A64_SRC}
)

target_include_directories(lethal PRIVATE
    ${SRC_DIR}
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${KMX_DIR}
    ${AUR_DIR}
    ${AUR_DIR}/Utils
    ${A64_DIR}
)

target_link_libraries(lethal
    log
    android
    EGL
    GLESv3
    dl
)
