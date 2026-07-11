#pragma once
#include <cstdint>
#include <cstddef>

// Thin wrapper around And64InlineHook (Rprop) — the same battle-tested ARM64
// inline-hook engine used by libfbk.so. Our previous hand-rolled relocator
// crashed on PC-relative (ADRP/LDR-literal) prologues; A64HookFunction handles
// all of that correctly.
//
// Usage: void* orig; InlineHook(target, my_func, &orig);
bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out);
void InlineUnhook(uintptr_t target);
