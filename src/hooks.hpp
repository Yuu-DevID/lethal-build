#pragma once
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/input.h>
#include <android/native_activity.h>

// Initializes EGL hook (eglSwapBuffers) + input handling + imgui backend.
void InitializeHooks();
void InitializeImGuiBackends(int w, int h);
void ShutdownHooks();
