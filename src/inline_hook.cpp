#include "inline_hook.hpp"
#include <unistd.h>
#include <sys/mman.h>
#include <cstring>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "HK", __VA_ARGS__)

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

// Emit an absolute indirect jump: LDR x16,[PC,#8]; BR x16; <8-byte target>
static uint32_t* EmitAbsJump(uint32_t* code, uintptr_t to) {
    code[0] = 0x58000050;              // LDR x16, [PC, #8]
    code[1] = 0xD61F0200;              // BR x16
    *reinterpret_cast<uintptr_t*>(code + 2) = to;
    return code + 4;
}

// Emit an absolute 64-bit load: LDR Xreg,[PC,#8]; <8-byte value>
// (layout: code[0]=LDR, code[1..2]=pad, code[3..4]=value => value at PC+8)
static uint32_t* EmitAbsLoad(uint32_t* code, uint32_t reg, uint64_t value) {
    code[0] = 0x58000000 | reg;                      // LDR Xreg, [PC, #8]  (Rt = bits[4:0])
    code[1] = 0; code[2] = 0;                        // padding to reach PC+8
    *reinterpret_cast<uint64_t*>(code + 3) = value; // 8-byte value at offset 12 (= PC+8)
    return code + 5;
}

// Relocate `inst` (located at `src`) into `*dst` (located at `dst`).
// For PC-relative loads we emit an absolute 64-bit load so distance never
// matters. Returns number of 4-byte slots consumed in the trampoline.
static int Relocate(uint32_t inst, uintptr_t src, uintptr_t dst,
                    uint32_t* out, uint8_t* dataEnd) {
    uint32_t top = inst & 0xFC000000;

    // ---- Unconditional/link branch: B (0x14), BL (0x94) ----
    if (top == 0x14000000 || top == 0x94000000) {
        // Keep relative; B/BL range ±128MB covers libil2cpp<->trampoline usually.
        // If it does not, this would need absolute — but mmap is typically close.
        uint32_t imm26 = inst & 0x03FFFFFF;
        int64_t off = (((int64_t)imm26 << 38) >> 36); // sign-extend 26 bits
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x03FFFFFF;
        *out = (inst & 0xFC000000) | n;
        return 1;
    }

    // ---- Conditional branch: B.cond (0x54) ----
    if (top == 0x54000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = (((int64_t)imm19 << 45) >> 43); // sign-extend 19 bits
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x7FFFF;
        *out = (inst & 0xFF00001F) | (n << 5);
        return 1;
    }

    // ---- CBZ / CBNZ (0x34 / 0x35) ----
    if (top == 0x34000000 || top == 0x35000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = (((int64_t)imm19 << 45) >> 43);
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x7FFFF;
        *out = (inst & 0xFF00001F) | (n << 5);
        return 1;
    }

    // ---- TBZ / TBNZ (0x36 / 0x37) ----
    if (top == 0x36000000 || top == 0x37000000) {
        uint32_t imm14 = ((inst >> 5) & 0x3FFF) | (((inst >> 31) & 1) << 14);
        int64_t off = (((int64_t)imm14 << 50) >> 48); // sign-extend 14 bits
        uintptr_t dest = src + off;
        int64_t newOff = (int64_t)dest - (int64_t)dst;
        uint32_t n = (uint32_t)(newOff >> 2) & 0x3FFF;
        uint32_t b5 = ((newOff >> 2) >> 14) & 1;
        *out = (inst & 0xFD00001F) | (n << 5) | (b5 << 31);
        return 1;
    }

    // ---- ADRP (0x90) / ADR (0x10): emit absolute load of the page/base ----
    if (((inst & 0x9F000000) == 0x90000000) || ((inst & 0x9F000000) == 0x10000000)) {
        uint32_t immlo = (inst >> 29) & 0x3;
        uint32_t immhi = (inst >> 5) & 0x7FFFF;
        uint64_t imm = ((uint64_t)immhi << 14) | ((uint64_t)immlo << 12);
        if (imm & 0x100000) imm |= ~(uint64_t)((1ULL << 21) - 1); // sign-extend 21 bits
        int64_t simm = (int64_t)imm;
        uint64_t value;
        if (inst & 0x01000000) { // ADRP: result is page-aligned
            value = (src & ~0xFFFULL) + (simm & ~0xFFFLL);
        } else {                 // ADR: result is PC + offset
            value = src + simm;
        }
        uint32_t reg = inst & 0x1F;
        EmitAbsLoad(out, reg, value);
        return 5; // LDR + 2 pad + 8-byte value = 5 slots
    }

    // ---- LDR (literal) / LDRSW / etc: PC-relative load ----
    if ((inst & 0x3B000000) == 0x18000000) {
        uint32_t imm19 = (inst >> 5) & 0x7FFFF;
        int64_t off = (((int64_t)imm19 << 45) >> 43);
        uintptr_t constAddr = src + off;
        uint32_t reg = inst & 0x1F;
        int width = 8;
        if (((inst >> 30) & 0x3) == 0) width = 4;      // 32-bit
        else if (((inst >> 30) & 0x3) == 1) width = 8; // 64-bit
        // 128-bit (opc==10) handled as 8 for safety; rare in ctors.
        uint64_t val = 0;
        memcpy(&val, (void*)constAddr, width);
        EmitAbsLoad(out, reg, val);
        return 5;
    }

    // Default: copy as-is (position-independent).
    *out = inst;
    return 1;
}

bool InlineHook(uintptr_t target, uintptr_t replacement, void** original_out) {
    if (!target || !replacement) return false;
    if (g_hookCount >= 32) return false;

    SetRWX(target, 16);

    uintptr_t tramp = (uintptr_t)mmap(nullptr, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC,
                                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tramp == (uintptr_t)MAP_FAILED) { LOG("mmap tramp fail"); return false; }

    uint32_t* code = (uint32_t*)tramp;
    uint8_t*  dataEnd = (uint8_t*)(tramp + 0x3F00);
    uint32_t* sp = (uint32_t*)target;

    int slots = 0;
    uintptr_t srcAddr = target;
    // Relocate the first 4 instructions (16 bytes we will overwrite).
    for (int i = 0; i < 4; ++i) {
        int used = Relocate(sp[i], srcAddr, (uintptr_t)(code + slots),
                             code + slots, dataEnd);
        slots += used;
        srcAddr += 4;
    }
    // Absolute jump back to target + 16 (after the overwritten prologue).
    EmitAbsJump(code + slots, target + 16);
    __builtin___clear_cache((char*)tramp, (char*)(tramp + 0x1000));

    // Overwrite target with absolute jump to replacement.
    EmitAbsJump(sp, replacement);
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
