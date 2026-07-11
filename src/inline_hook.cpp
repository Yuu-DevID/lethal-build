#include "inline_hook.hpp"
#include <unistd.h>
#include <sys/mman.h>
#include <cstring>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "HK", __VA_ARGS__)

// A trampoline holds: relocated prologue instructions + jump back to original+off.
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

// Emit an absolute indirect jump (LDR x16,[PC+8]; BR x16; <8-byte target>) at `from`.
static void EmitAbsJump(uint32_t* code, uintptr_t from, uintptr_t to) {
    code[0] = 0x58000050;            // LDR x16, [PC, #8]
    code[1] = 0xD61F0200;            // BR x16
    *reinterpret_cast<uintptr_t*>(code + 2) = to;
}

// Sign-extend `bits`-bit value.
static int64_t SX(uint64_t v, int bits) {
    uint64_t m = (uint64_t)1 << (bits - 1);
    if (v & m) v |= ~((((uint64_t)1 << bits) - 1));
    return (int64_t)v;
}

// Relocate one instruction from `src` (its real address) to `dst` (new address).
// For PC-relative loads we may need to stash a constant; `dataPtr` grows downward
// from `dataEnd` inside the trampoline. Returns true on success.
static bool Relocate(uint32_t inst, uintptr_t src, uintptr_t dst,
                     uint32_t* out, uint8_t*& dataPtr) {
    uint32_t top = inst & 0xFC000000;

    // ---- Unconditional/link branch: B (0x14), BL (0x94) ----
    if (top == 0x14000000 || top == 0x94000000) {
        uint32_t imm26 = inst & 0x03FFFFFF;
        int64_t off = SX(imm26, 26) << 2;
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x03FFFFFF;
        *out = (inst & 0xFC000000) | n;
        return true;
    }

    // ---- Conditional branch: B.cond (0x54) ----
    if (top == 0x54000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = SX(imm19, 19) << 2;
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x7FFFF;
        *out = (inst & 0xFF00001F) | (n << 5);
        return true;
    }

    // ---- CBZ / CBNZ (0x34 / 0x35): imm19 layout identical to B.cond ----
    if (top == 0x34000000 || top == 0x35000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = SX(imm19, 19) << 2;
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x7FFFF;
        *out = (inst & 0xFF00001F) | (n << 5);
        return true;
    }

    // ---- TBZ / TBNZ (0x36 / 0x37): imm14 = b5(31) | bits[18:5] ----
    if (top == 0x36000000 || top == 0x37000000) {
        uint32_t imm14 = ((inst >> 5) & 0x3FFF) | (((inst >> 31) & 1) << 14);
        int64_t off = SX(imm14, 14) << 2;
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x3FFF;
        uint32_t b5 = ((newOff >> 2) >> 14) & 1;
        *out = (inst & 0xFD00001F) | (n << 5) | (b5 << 31);
        return true;
    }

    // ---- ADRP (0x90): page = (src & ~0xFFF) + SX(immhi<<14 | immlo<<12, 21) ----
    if ((inst & 0x9F000000) == 0x90000000) {
        uint32_t immlo = (inst >> 29) & 0x3;
        uint32_t immhi = (inst >> 5) & 0x7FFFF;
        uint64_t imm = ((uint64_t)immhi << 14) | ((uint64_t)immlo << 12);
        if (immhi & 0x40000) imm |= ~((uint64_t(1) << 21) - 1);
        uintptr_t page = (src & ~0xFFFULL) + imm;
        int64_t newOff = (int64_t)page - (int64_t)(dst & ~0xFFFULL);
        uint32_t nImmhi = (uint32_t)((newOff >> 14) & 0x7FFFF);
        uint32_t nImmlo = (uint32_t)((newOff >> 12) & 0x3);
        *out = 0x90000000 | (inst & 0x1F) | (nImmhi << 5) | (nImmlo << 29);
        return true;
    }

    // ---- ADR (0x10): dest = src + SX(immhi<<14 | immlo<<12, 21) ----
    if ((inst & 0x9F000000) == 0x10000000) {
        uint32_t immlo = (inst >> 29) & 0x3;
        uint32_t immhi = (inst >> 5) & 0x7FFFF;
        uint64_t imm = ((uint64_t)immhi << 14) | ((uint64_t)immlo << 12);
        if (immhi & 0x40000) imm |= ~((uint64_t(1) << 21) - 1);
        uintptr_t dest = src + imm;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t nImmhi = (uint32_t)((newOff >> 14) & 0x7FFFF);
        uint32_t nImmlo = (uint32_t)((newOff >> 12) & 0x3);
        *out = 0x10000000 | (inst & 0x1F) | (nImmhi << 5) | (nImmlo << 29);
        return true;
    }

    // ---- LDR (literal) / LDRSW (0x18 / 0x58 / 0x98 / 0x1C..): PC-relative load ----
    if ((inst & 0x3B000000) == 0x18000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = SX(imm19, 19) << 2;
        uintptr_t constAddr = src + off;
        int width = ((inst >> 30) & 0x3) == 1 ? 8 : 4; // opc==01 -> 64-bit
        if (dataPtr - width < (uint8_t*)0) { *out = inst; return true; }
        dataPtr -= width;
        memcpy(dataPtr, (void*)constAddr, width);
        int64_t newOff = (int64_t)dataPtr - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x7FFFF;
        *out = (inst & 0xFF00001F) | (n << 5);
        return true;
    }

    // Default: copy as-is (non-PC-relative instructions are position-independent).
    *out = inst;
    return true;
}

bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out) {
    if (!target || !replacement) return false;
    if (g_hookCount >= 32) return false;

    SetRWX(target, 16);

    // Trampoline: 4 relocated instructions + B back + data area.
    uintptr_t tramp = (uintptr_t)mmap(nullptr, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tramp == (uintptr_t)MAP_FAILED) { LOG("mmap tramp fail"); return false; }

    uint8_t* dataPtr = (uint8_t*)(tramp + 0x900); // data area grows down from here
    uint32_t* tp = (uint32_t*)tramp;
    uint32_t* sp = (uint32_t*)target;
    for (int i = 0; i < 4; ++i) {
        uint32_t rel;
        Relocate(sp[i], target + i * 4, tramp + i * 4, &rel, dataPtr);
        tp[i] = rel;
    }
    // Absolute indirect jump back to target+16 (mmap may be >128MB away).
    EmitAbsJump(tp + 4, tramp + 16, target + 16);
    __builtin___clear_cache((char*)tramp, (char*)(tramp + 0x1000));

    // Overwrite target: absolute indirect jump to replacement (handles >128MB).
    EmitAbsJump(sp, target, replacement);
    __builtin___clear_cache((char*)target, (char*)(target + 16));

    if (original_out) *original_out = (void*)tramp;
    g_hooks[g_hookCount++] = { target, tramp, replacement, true };
    LOG("hooked %p -> %p (tramp %p)", (void*)target, (void*)replacement, (void*)tramp);
    return true;
}

void InlineUnhook(uintptr_t target) {
    for (int i = 0; i < g_hookCount; i++) {
        if (g_hooks[i].target == target && g_hooks[i].active) {
            g_hooks[i].active = false;
        }
    }
}
