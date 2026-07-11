#include "hooks.hpp"
#include "config.hpp"
#include "menu.hpp"
#include "features.hpp"
#include "il2cpp.hpp"
#include "log_tags.hpp"
#include <imgui.h>
#include <backends/imgui_impl_opengl3.h>
#include "inline_hook.hpp"
#include <android/log.h>
#include <android/native_activity.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>

extern Config cfg;
extern Touch g_touch;

// ---- EGL / GLES ----
typedef EGLBoolean (*t_eglSwapBuffers)(EGLDisplay dpy, EGLSurface surface);
static t_eglSwapBuffers orig_eglSwapBuffers = nullptr;

static bool g_imguiReady = false;
static int  g_width = 0, g_height = 0;
static EGLDisplay g_dpy = nullptr;
static EGLSurface g_surf = nullptr;

// Touch input via AInputQueue
static AInputQueue* g_inputQueue = nullptr;
static bool g_hasInputQueue = false;

extern "C" void ANativeActivity_onInputQueueCreated(ANativeActivity* activity, AInputQueue* queue) {
    (void)activity;
    g_inputQueue = queue;
    g_hasInputQueue = true;
}
extern "C" void ANativeActivity_onInputQueueDestroyed(ANativeActivity* activity, AInputQueue* queue) {
    (void)activity; (void)queue;
    g_inputQueue = nullptr;
    g_hasInputQueue = false;
}

static void PollInput() {
    g_touch.consumed = false;
    if (!g_hasInputQueue || !g_inputQueue) return;
    AInputEvent* ev = nullptr;
    while (AInputQueue_hasEvents(g_inputQueue) == 1) {
        if (AInputQueue_getEvent(g_inputQueue, &ev) < 0) break;
        int type = AInputEvent_getType(ev);
        if (type != AINPUT_EVENT_TYPE_MOTION) { AInputQueue_finishEvent(g_inputQueue, ev, 1); continue; }
        int action = AMotionEvent_getAction(ev);
        g_touch.action = action & AMOTION_EVENT_ACTION_MASK;
        g_touch.x = AMotionEvent_getX(ev, 0);
        g_touch.y = AMotionEvent_getY(ev, 0);
        g_touch.down = (g_touch.action == AMOTION_EVENT_ACTION_DOWN ||
                        g_touch.action == AMOTION_EVENT_ACTION_MOVE);
        AInputQueue_finishEvent(g_inputQueue, ev, 1);
        if (g_touch.action == AMOTION_EVENT_ACTION_UP) g_touch.down = false;
        break; // one event per frame is enough for the menu
    }
    // Map to ImGui
    ImGuiIO& io = ImGui::GetIO();
    io.MousePos = ImVec2(g_touch.x, g_touch.y);
    io.MouseDown[0] = g_touch.down;
}

static EGLBoolean hook_eglSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    g_dpy = dpy; g_surf = surface;

    if (!g_imguiReady) {
        eglQuerySurface(dpy, surface, EGL_WIDTH, &g_width);
        eglQuerySurface(dpy, surface, EGL_HEIGHT, &g_height);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2((float)g_width, (float)g_height);
        InitMenuStyle();
        ImGui_ImplOpenGL3_Init("#version 300 es");
        g_imguiReady = true;
        MLOG("ImGui backend initialized %dx%d", g_width, g_height);
    }

    // Lazily install IL2CPP instance hooks once a GL frame is up (libil2cpp
    // is guaranteed fully initialized by now).
    static bool g_hooksInstalled = false;
    if (!g_hooksInstalled) {
        MLOG("eglSwapBuffers: starting lazy IL2CPP init...");
        InstallInstanceHooks();
        MLOG("eglSwapBuffers: lazy init done");
        g_hooksInstalled = true;
    }

    PollInput();

    // Run feature logic each frame.
    FeaturesTick();
    AutoRewardTick();
    // --- Render overlay ---
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();

    BuildMenu();
    DrawFAB();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    return orig_eglSwapBuffers(dpy, surface);
}

static void* HookThread(void*) {
    MDBG("Worker: waiting for libil2cpp...");
    void* libil2cpp = nullptr;
    for (int i = 0; i < 200 && !libil2cpp; ++i) {
        libil2cpp = dlopen("libil2cpp.so", RTLD_NOW);
        if (!libil2cpp) usleep(50000);
    }
    if (libil2cpp) {
        MDBG("Worker: dlopen libil2cpp...");
        MLOG("Worker: libil2cpp handle acquired");
    } else {
        MDBG("Worker: libil2cpp not found after timeout");
    }

    void* target = dlsym(RTLD_DEFAULT, "eglSwapBuffers");
    for (int i = 0; i < 100 && !target; ++i) {
        usleep(100000); // 100ms
        target = dlsym(RTLD_DEFAULT, "eglSwapBuffers");
    }
    if (!target) { MLOG("eglSwapBuffers not found"); return nullptr; }
    MDBG("Worker: hook eglSwapBuffers...");
    InlineHook((uintptr_t)target, (uintptr_t)hook_eglSwapBuffers, (void**)&orig_eglSwapBuffers);
    MLOG("eglSwapBuffers hooked");
    // NOTE: instance hooks are installed lazily inside the first rendered frame
    // (in hook_eglSwapBuffers), because libil2cpp must be fully initialized
    // before we resolve classes.
    return nullptr;
}

void InitializeHooks() {
    pthread_t t;
    pthread_create(&t, nullptr, HookThread, nullptr);
    pthread_detach(t);
}

void InitializeImGuiBackends(int w, int h) {
    (void)w; (void)h;
    // Lazily initialized inside the first eglSwapBuffers call once we have
    // a valid GL context. Kept for API completeness.
}

void ShutdownHooks() {
    if (g_imguiReady) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext();
        g_imguiReady = false;
    }
}
