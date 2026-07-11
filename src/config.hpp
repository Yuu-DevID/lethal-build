#pragma once
#include <cstdint>

// Shared, tweakable feature flags. Offsets below were extracted from
// dump.cs (Assembly-CSharp.dll) of the target build.

struct Config {
    // --- PLAYER ---
    bool stamina       = false; // Stamina.canRun / wasteSpeed
    bool god           = false; // Health.UndamageAble
    bool superJump     = false; // FP_Controller.jumpForce
    bool speedHack     = false; // FP_Controller walk/run speed
    bool noFall        = false; // FP_Controller.velocityToTakeDamage
    bool brightness    = false; // ShadowLightProbeData.brightness (full bright)

    // --- ITEMS ---
    bool autoReward    = false; // RewardedAdsForOnline auto-complete
    bool jetpackFuel   = false; // Jetpack gravity/accel

    // --- COMBAT ---
    bool oneShot       = false; // kill enemies on hit

    // --- ECONOMY ---
    bool money         = false; // TerminalShop.Money

    // --- TOOLS ---
    bool noTeleCd      = false; // TeleporterButton cooldown

    // --- ESP ---
    bool espBox        = false; // enemy box (red)
    bool espLine       = false; // enemy traceline (red)

    // --- UI ---
    bool menuOpen      = false;
    float fabX         = 120.0f; // floating action button center
    float fabY         = 220.0f;
    float fabRadius    = 36.0f;
};

extern Config cfg;

// Touch state captured from AInputQueue_getEvent.
struct Touch {
    float x = 0, y = 0;
    bool  down = false;
    int   action = 0; // AMOTION_EVENT_ACTION_*
    bool  consumed = false;
};
extern Touch g_touch;
