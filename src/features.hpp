#pragma once
#include <cstdint>

// Live captured instance pointers (filled by hooks).
struct Instances {
    void* localHealth    = nullptr; // Health / PlayerHealth
    void* localController = nullptr; // FP_Controller
    void* localStamina   = nullptr; // Stamina
    void* localJetpack    = nullptr; // Jetpack (if held)
    void* localShop      = nullptr; // TerminalShop
    void* localTele      = nullptr; // TeleporterButton
    void* brightness     = nullptr; // ShadowLightProbeData
};
extern Instances g_inst;

// Called every frame from the EGL render loop (after game update).
void FeaturesTick();
// Auto-reward ads tick (throttled internally).
void AutoRewardTick();
// Sends a "reward completed" signal for auto-reward ads.
void TriggerAutoReward();

// Inline-hook installers (implemented in features.cpp).
void InstallInstanceHooks();
