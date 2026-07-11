#pragma once
#include <cstdint>
#include <cstddef>

// Minimal ARM64 inline hook (no external dependency).
// Hooks a function, returns the trampoline (original) pointer.
// Usage: void* orig; InlineHook(target, my_func, &orig);
bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out);
void InlineUnhook(uintptr_t target);
