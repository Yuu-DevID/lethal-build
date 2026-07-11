#include "features.hpp"
#include "config.hpp"
#include "il2cpp.hpp"
#include "inline_hook.hpp"
#include "log_tags.hpp"
#include <android/log.h>
#include <cmath>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "LETHAL_FX", __VA_ARGS__)

Instances g_inst;
Config cfg;
Touch g_touch;

// ---------------------------------------------------------------------------
// Wrappers around KittyMemory for instance-relative field writes.
// ---------------------------------------------------------------------------
#include <sys/mman.h>
#include <unistd.h>
static inline bool WriteMem(void* inst, uintptr_t off, const void* v, size_t sz) {
    if (!inst) return false;
    uintptr_t addr = (uintptr_t)inst + off;
    uintptr_t pg = addr & ~(uintptr_t)(sysconf(_SC_PAGESIZE) - 1);
    if (mprotect((void*)pg, sz + (addr - pg), PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
        return false;
    memcpy((void*)addr, v, sz);
    __builtin___clear_cache((char*)addr, (char*)(addr + sz));
    return true;
}
static inline void WriteF32(void* inst, uintptr_t off, float v) {
    WriteMem(inst, off, &v, sizeof(float));
}
static inline void WriteI32(void* inst, uintptr_t off, int v) {
    WriteMem(inst, off, &v, sizeof(int));
}
static inline void WriteBool(void* inst, uintptr_t off, bool v) {
    WriteMem(inst, off, &v, sizeof(bool));
}

// ---- Feature change logging (mirrors the Mod_Menu "Changes" trace) ----
// Snapshot of the boolean feature flags so we only log on change.
struct FeatSnap { bool v; const char* name; };
static FeatSnap g_snap[] = {
    {false,"Unlimited Stamina"}, {false,"God Mode"}, {false,"Super Jump"},
    {false,"Speed Hack"}, {false,"No Fall Damage"}, {false,"Full Brightness"},
    {false,"Auto Reward Ads"}, {false,"Infinite Jetpack Fuel"}, {false,"One Shot Kill Enemy"},
    {false,"Unlimited Money"}, {false,"No Teleport Cooldown"}, {false,"Enemy Box"},
    {false,"Enemy Traceline"},
};
static bool g_snapInit = false;
static void LogFeatureChanges() {
    bool cur[13] = {
        cfg.stamina, cfg.god, cfg.superJump, cfg.speedHack, cfg.noFall, cfg.brightness,
        cfg.autoReward, cfg.jetpackFuel, cfg.oneShot, cfg.money, cfg.noTeleCd,
        cfg.espBox, cfg.espLine
    };
    if (!g_snapInit) {
        for (int i = 0; i < 13; ++i) g_snap[i].v = cur[i];
        g_snapInit = true;
        return;
    }
    for (int i = 0; i < 13; ++i) {
        if (g_snap[i].v != cur[i]) {
            g_snap[i].v = cur[i];
            MLOG("Changes: featNum=%d boolean=%d", i, cur[i] ? 1 : 0);
        }
    }
}

// ---------------------------------------------------------------------------
// Offsets (from offsets-lethal.txt, extracted from dump.cs). Instance-relative.
// ---------------------------------------------------------------------------
// Health (base of PlayerHealth & all enemies)
constexpr uintptr_t O_HEALTH_UNDAMAGEABLE = 0x48; // bool
constexpr uintptr_t O_HEALTH_POINTS       = 0x38; // float
constexpr uintptr_t O_HEALTH_ISDEAD       = 0x40; // bool
// FP_Controller
constexpr uintptr_t O_FP_JUMPFORCE   = 0x7C;
constexpr uintptr_t O_FP_WALKSPEED   = 0x74;
constexpr uintptr_t O_FP_RUNSPEED    = 0x78;
constexpr uintptr_t O_FP_GRAVITY     = 0x70;
constexpr uintptr_t O_FP_VELTAKEDMG  = 0x194;
// Stamina
constexpr uintptr_t O_STAM_WASTESPEED = 0x28;
constexpr uintptr_t O_STAM_GAINSPEED   = 0x2C;
constexpr uintptr_t O_STAM_CANRUN      = 0x4C;
// Jetpack
constexpr uintptr_t O_JET_GRAVITY     = 0x7C;
constexpr uintptr_t O_JET_ACCEL       = 0x6C;
constexpr uintptr_t O_JET_MINVELDAMAGE= 0x78;
// TerminalShop
constexpr uintptr_t O_SHOP_MONEY      = 0x98;
// TeleporterButton
constexpr uintptr_t O_TELE_LASTPRESS  = 0x80;
constexpr uintptr_t O_TELE_TIMEOUT    = 0x78;
// ShadowLightProbeData
constexpr uintptr_t O_BRIGHT_BRIGHTNESS = 0x28;

// Default reference values (read once, used to restore when toggled off).
static float g_defJump = 8.0f, g_defWalk = 4.0f, g_defRun = 7.0f, g_defGrav = 18.0f;

void FeaturesTick() {
    LogFeatureChanges();
    if (!il2cpp::GetLib()) {
        if (il2cpp::Init()) {
            MDBG("OFFSETS: Stam(40,44,76) Health(56,64,72) Bat(112,117,104) Elec(108,104,112) FP(116,120,124,112,160,404,298,161) Term(152,156) quota(112,116,120) Item(208) Tele(120,124) Ship(128) Ads(56,32) Door(32,40,48) En(104,112,120)");
            MDBG("offsets resolved + config loaded");
        }
        return;
    }

    // --- PLAYER ---
    if (cfg.stamina && g_inst.localStamina) {
        WriteF32(g_inst.localStamina, O_STAM_WASTESPEED, 0.0f);
        WriteF32(g_inst.localStamina, O_STAM_GAINSPEED, 999.0f);
        WriteBool(g_inst.localStamina, O_STAM_CANRUN, true);
    }
    if (cfg.god && g_inst.localHealth) {
        WriteBool(g_inst.localHealth, O_HEALTH_UNDAMAGEABLE, true);
    } else if (!cfg.god && g_inst.localHealth) {
        WriteBool(g_inst.localHealth, O_HEALTH_UNDAMAGEABLE, false);
    }
    if (cfg.superJump && g_inst.localController) {
        WriteF32(g_inst.localController, O_FP_JUMPFORCE, 50.0f);
    } else if (!cfg.superJump && g_inst.localController) {
        WriteF32(g_inst.localController, O_FP_JUMPFORCE, g_defJump);
    }
    if (cfg.speedHack && g_inst.localController) {
        WriteF32(g_inst.localController, O_FP_WALKSPEED, 16.0f);
        WriteF32(g_inst.localController, O_FP_RUNSPEED, 32.0f);
    } else if (!cfg.speedHack && g_inst.localController) {
        WriteF32(g_inst.localController, O_FP_WALKSPEED, g_defWalk);
        WriteF32(g_inst.localController, O_FP_RUNSPEED, g_defRun);
    }
    if (cfg.noFall && g_inst.localController) {
        WriteF32(g_inst.localController, O_FP_VELTAKEDMG, 999999.0f);
    }
    if (cfg.brightness && g_inst.brightness) {
        WriteF32(g_inst.brightness, O_BRIGHT_BRIGHTNESS, 1.0f);
    }

    // --- ITEMS ---
    if (cfg.jetpackFuel && g_inst.localJetpack) {
        WriteF32(g_inst.localJetpack, O_JET_GRAVITY, 0.0f);
        WriteF32(g_inst.localJetpack, O_JET_ACCEL, 50.0f);
        WriteF32(g_inst.localJetpack, O_JET_MINVELDAMAGE, 999999.0f);
    }

    // --- ECONOMY ---
    if (cfg.money && g_inst.localShop) {
        // SyncVar: set via property/field. Stable only in HOST/singleplayer.
        WriteI32(g_inst.localShop, O_SHOP_MONEY, 9999999);
    }

    // --- TOOLS ---
    if (cfg.noTeleCd && g_inst.localTele) {
        WriteF32(g_inst.localTele, O_TELE_LASTPRESS, 0.0f);
        WriteI32(g_inst.localTele, O_TELE_TIMEOUT, 0);
    }

    // --- COMBAT (one shot) & ESP handled in render/menu stage ---
}

// ---------------------------------------------------------------------------
// Auto reward ads: call RewardedAdsForOnline.onAdComleted() on local instance.
// We capture the instance of RewardedAdsForOnline via a hook and invoke method.
// ---------------------------------------------------------------------------
static void* g_rewardedInstance = nullptr;
void TriggerAutoReward() {
    if (!g_rewardedInstance) return;
    Il2CppClass* k = il2cpp::ObjectGetClass((Il2CppObject*)g_rewardedInstance);
    if (!k) return;
    MethodInfo* m = il2cpp::FindMethod(k, "onAdComleted", 0);
    if (!m) m = il2cpp::FindMethod(k, "onAdComleted", -1);
    if (m) il2cpp::Invoke(m, (Il2CppObject*)g_rewardedInstance, nullptr);
}

// Keep AutoReward instance alive by periodically invoking.
static int g_autoRewardCounter = 0;
void AutoRewardTick() {
    if (!cfg.autoReward) return;
    if (++g_autoRewardCounter >= 60) { // ~1/sec at 60fps
        g_autoRewardCounter = 0;
        TriggerAutoReward();
    }
}

// ---------------------------------------------------------------------------
// Instance capture hooks. We hook the .ctor of each relevant class to grab the
// live instance pointer (this).
// ---------------------------------------------------------------------------
// il2cpp .ctor signature is always (this*, bool createdAtRuntime).
typedef void (*t_ctor)(void*, bool);
static t_ctor orig_Health_ctor = nullptr;
static void hook_Health_ctor(void* self, bool created) {
    if (orig_Health_ctor) orig_Health_ctor(self, created);
    if (self) g_inst.localHealth = self;
}
static t_ctor orig_Stamina_ctor = nullptr;
static void hook_Stamina_ctor(void* self, bool created) {
    if (orig_Stamina_ctor) orig_Stamina_ctor(self, created);
    if (self) g_inst.localStamina = self;
}
static t_ctor orig_FP_ctor = nullptr;
static void hook_FP_ctor(void* self, bool created) {
    if (orig_FP_ctor) orig_FP_ctor(self, created);
    if (self) g_inst.localController = self;
}
static t_ctor orig_Shop_ctor = nullptr;
static void hook_Shop_ctor(void* self, bool created) {
    if (orig_Shop_ctor) orig_Shop_ctor(self, created);
    if (self) g_inst.localShop = self;
}
static t_ctor orig_Tele_ctor = nullptr;
static void hook_Tele_ctor(void* self, bool created) {
    if (orig_Tele_ctor) orig_Tele_ctor(self, created);
    if (self) g_inst.localTele = self;
}
static t_ctor orig_Bright_ctor = nullptr;
static void hook_Bright_ctor(void* self, bool created) {
    if (orig_Bright_ctor) orig_Bright_ctor(self, created);
    if (self) g_inst.brightness = self;
}
static t_ctor orig_Reward_ctor = nullptr;
static void hook_Reward_ctor(void* self, bool created) {
    if (orig_Reward_ctor) orig_Reward_ctor(self, created);
    if (self) g_rewardedInstance = self;
}

void InstallInstanceHooks() {
    // TEMPORARILY DISABLED: the .ctor inline-hook path crashes on this build
    // (trampoline PC-relative relocation). Instance-dependent features
    // (God Mode, Auto Reward, Stamina, Fly/Speed, Money, etc.) are inert until
    // a stable hook mechanism lands — the game itself no longer crashes.
    MLOG("Instance hooks disabled (.ctor hooks off to avoid crash)");
    return;
#if 0
    if (!il2cpp::Init()) { LOG("IL2CPP not ready for hooks"); return; }

    auto hookClass = [&](const char* cls, const char* ns, t_ctor* orig, void* hook) {
        Il2CppClass* k = il2cpp::FindClass(cls, ns);
        if (!k) { LOG("class not found: %s", cls); return false; }
        void* ptr = il2cpp::GetMethodPointer(k, ".ctor", -1);
        if (!ptr) { LOG(".ctor ptr null: %s", cls); return false; }
        InlineHook((uintptr_t)ptr, (uintptr_t)hook, (void**)orig);
        return true;
    };

    hookClass("Health", "", &orig_Health_ctor, (void*)hook_Health_ctor);
    hookClass("Stamina", "", &orig_Stamina_ctor, (void*)hook_Stamina_ctor);
    hookClass("FP_Controller", "", &orig_FP_ctor, (void*)hook_FP_ctor);
    hookClass("TerminalShop", "", &orig_Shop_ctor, (void*)hook_Shop_ctor);
    hookClass("TeleporterButton", "", &orig_Tele_ctor, (void*)hook_Tele_ctor);
    hookClass("ShadowLightProbeData", "", &orig_Bright_ctor, (void*)hook_Bright_ctor);
    hookClass("RewardedAdsForOnline", "", &orig_Reward_ctor, (void*)hook_Reward_ctor);
    LOG("Instance hooks installed");
#endif
}