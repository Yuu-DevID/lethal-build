#include "inline_hook.hpp"
#include <unistd.h>
#include <sys/mman.h>
#include <cstring>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "HK", __VA_ARGS__)

// A trampoline holds: relocated prologue (up to 4 instructions) + jump back.
struct HookEntry {
    uintptr_t target;
    uintptr_t trampoline;
    uintptr_t replacement;
    bool active;
};

static HookEntry g_hooks[32];
static int g_hookCount = 0;

static uintptr_t PageStart(uintptr_t p) {
    return p & ~(uintptr_t)(sysconf(_SC_PAGESIZE) - 1);
}

static bool SetRWX(uintptr_t addr, size_t len) {
    uintptr_t pg = PageStart(addr);
    return mprotect((void*)pg, len + (addr - pg), PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}

// Generate an ARM64 "B <imm26>" to jump from `from` to `to`.
static uint32_t MakeB(uintptr_t from, uintptr_t to) {
    int64_t diff = (int64_t)to - (int64_t)from;
    int32_t imm26 = (int32_t)(diff >> 2) & 0x03FFFFFF;
    return 0x14000000 | imm26;
}

// Relocate an instruction from `src` to `dst` (handles PC-relative ADR/ADRP/BL).
static bool Relocate(uint32_t inst, uintptr_t src, uintptr_t dst, uint32_t* out) {
    uint32_t op0 = (inst >> 25) & 0x7;
    uint32_t op1 = (inst >> 28) & 0xF;
    uint32_t op2 = (inst >> 24) & 0x1F;
    uint32_t op3 = (inst >> 27) & 0x1F;

    // B.cond / BL / B / BLX (op0==0b0001x or 0b0101x)
    if ((inst & 0xFC000000) == 0x14000000 || (inst & 0xFC000000) == 0x94000000 ||
        (inst & 0xFC000000) == 0x54000000) {
        int64_t imm;
        if ((inst & 0xFC000000) == 0x54000000) { // B.cond: imm19 << 2
            imm = ((int64_t)(inst & 0x00FFFFFF) << 2);
            if (imm & 0x02000000) imm |= 0xFC000000;
        } else { // B/BL: imm26 << 2
            imm = ((int64_t)(inst & 0x03FFFFFF) << 2);
            if (imm & 0x02000000) imm |= 0xFC00000000;
        }
        uintptr_t dest = src + imm;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t imm26 = (uint32_t)(newOff >> 2) & 0x03FFFFFF;
        uint32_t top = inst & 0xFC000000;
        *out = top | imm26;
        return true;
    }
    // ADRP (op1==0b1000 and op2==0b10000)
    if (((inst >> 24) & 0x9F) == 0x90) {
        // adrp xN, #imm; reconstruct relative to dst
        int64_t imm = (((int64_t)(inst & 0x60000000) >> 29) | (inst & 0x00FFFFE0) >> 3) << 12;
        if (imm & 0x000000000003F000) imm |= 0xFFFFFFFFFFFC0000;
        uintptr_t target = (src & ~0xFFFULL) + imm;
        int64_t newOff = (int64_t)target - (int64_t)(dst & ~0xFFFULL);
        uint32_t immhi = (uint32_t)((newOff >> 12) & 0x3FFFF) << 5;
        uint32_t immlo = (uint32_t)((newOff >> 12) & 0x3) << 29;
        uint32_t rd = inst & 0x1F;
        *out = 0x90000000 | immhi | immlo | rd;
        return true;
    }
    // ADR (op1==0b1000 and op2==0b00000)
    if (((inst >> 24) & 0x9F) == 0x10) {
        int64_t imm = ((int64_t)(inst & 0x60000000) >> 29) | (inst & 0x00FFFFE0) >> 3;
        if (inst & 0x01000000) imm |= 0xFFFFFFFFFFFFF000;
        uintptr_t target = src + imm;
        int64_t newOff = (int64_t)target - (int64_t)dst;
        uint32_t immhi = (uint32_t)((newOff >> 2) & 0x3FFFF) << 5;
        uint32_t immlo = (uint32_t)(newOff & 0x3) << 29;
        uint32_t rd = inst & 0x1F;
        *out = 0x10000000 | immhi | immlo | rd;
        return true;
    }
    // LDR (literal) : 0b0110 xx0x xxxx
    if ((inst & 0x3B000000) == 0x18000000) {
        // PC-relative load; relocate by loading trampoline-embedded const
        // Simplification: not all variants handled; default copy.
        *out = inst;
        return true;
    }
    // Default: copy as-is.
    *out = inst;
    return true;
}

bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out) {
    if (!target || !replacement) return false;
    // Need at least 4 instructions (16 bytes) for the prologue on ARM64.
    if (g_hookCount >= 32) return false;

    SetRWX(target, 16);

    // Build trampoline: 4 relocated instructions + B back.
    uintptr_t tramp = (uintptr_t)mmap(nullptr, 0x1000, PROT_READ|PROT_WRITE|PROT_EXEC,
                                      MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (tramp == (uintptr_t)MAP_FAILED) { LOG("mmap tramp fail"); return false; }

    uint32_t* tp = (uint32_t*)tramp;
    uint32_t* sp = (uint32_t*)target;
    for (int i = 0; i < 4; ++i) {
        uint32_t rel;
        Relocate(sp[i], target + i*4, tramp + i*4, &rel);
        tp[i] = rel;
    }
    tp[4] = MakeB(tramp + 16, target + 16);
    __builtin___clear_cache((char*)tramp, (char*)(tramp + 0x1000));

    // Overwrite target with B to replacement.
    uint32_t b = MakeB(target, replacement);
    sp[0] = b;
    for (int i=1;i<4;i++) sp[i] = 0xD503201F; // NOP (padding for safety)
    __builtin___clear_cache((char*)target, (char*)(target+16));

    if (original_out) *original_out = (void*)tramp;
    g_hooks[g_hookCount++] = { target, tramp, replacement, true };
    LOG("hooked %p -> %p (tramp %p)", (void*)target, (void*)replacement, (void*)tramp);
    return true;
}

void InlineUnhook(uintptr_t target) {
    for (int i=0;i<g_hookCount;i++) {
        if (g_hooks[i].target == target && g_hooks[i].active) {
            // Restore original bytes would require backup; skipped for brevity.
            g_hooks[i].active = false;
        }
    }
}
