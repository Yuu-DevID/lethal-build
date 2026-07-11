#include "menu.hpp"
#include "config.hpp"
#include "features.hpp"
#include <cmath>

extern Config cfg;
extern Touch g_touch;

// ---------------------------------------------------------------------------
// Light theme: soft off-white background, dark slate text, calm accent.
// Easy on the eyes but high contrast / clearly readable.
// ---------------------------------------------------------------------------
void InitMenuStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImVec4* c = s.Colors;

    c[ImGuiCol_WindowBg]         = ImVec4(0.96f, 0.96f, 0.98f, 0.96f);
    c[ImGuiCol_ChildBg]          = ImVec4(0.92f, 0.93f, 0.96f, 0.00f);
    c[ImGuiCol_PopupBg]          = ImVec4(0.96f, 0.96f, 0.98f, 0.98f);
    c[ImGuiCol_Border]           = ImVec4(0.80f, 0.82f, 0.88f, 1.00f);
    c[ImGuiCol_BorderShadow]     = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    c[ImGuiCol_Text]             = ImVec4(0.12f, 0.14f, 0.20f, 1.00f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.50f, 0.53f, 0.60f, 1.00f);

    c[ImGuiCol_TitleBg]          = ImVec4(0.86f, 0.89f, 0.95f, 1.00f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.78f, 0.83f, 0.93f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.86f, 0.89f, 0.95f, 0.85f);

    // Accent (calm teal/indigo) for checkbox/header highlight.
    c[ImGuiCol_CheckMark]        = ImVec4(0.20f, 0.55f, 0.55f, 1.00f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.88f, 0.90f, 0.94f, 1.00f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.82f, 0.86f, 0.92f, 1.00f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.78f, 0.83f, 0.90f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.78f, 0.86f, 0.92f, 1.00f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.72f, 0.82f, 0.90f, 1.00f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.68f, 0.80f, 0.88f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.80f, 0.86f, 0.93f, 1.00f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.74f, 0.82f, 0.90f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.68f, 0.78f, 0.87f, 1.00f);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.30f, 0.55f, 0.58f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.25f, 0.50f, 0.53f, 1.00f);

    s.WindowRounding = 10.0f;
    s.FrameRounding  = 6.0f;
    s.GrabRounding   = 6.0f;
    s.PopupRounding  = 8.0f;
    s.WindowPadding  = ImVec2(12, 10);
    s.ItemSpacing    = ImVec2(8, 7);
    s.ScrollbarSize  = 10.0f;
    s.AntiAliasedLines = true;
    s.AntiAliasedFill  = true;
}

static void Section(const char* title) {
    ImGui::TextColored(ImVec4(0.20f, 0.45f, 0.50f, 1.0f), "%s", title);
    ImGui::Separator();
}

void BuildMenu() {
    if (!cfg.menuOpen) return;

    ImGui::SetNextWindowSize(ImVec2(330, 520), ImGuiCond_FirstUseEver);
    ImGui::Begin("Lethal Menu", &cfg.menuOpen, ImGuiWindowFlags_NoCollapse);

    Section("PLAYER");
    ImGui::Checkbox("Unlimited Stamina", &cfg.stamina);
    ImGui::Checkbox("God Mode",          &cfg.god);
    ImGui::Checkbox("Super Jump",        &cfg.superJump);
    ImGui::Checkbox("Speed Hack",        &cfg.speedHack);
    ImGui::Checkbox("No Fall Damage",    &cfg.noFall);
    ImGui::Checkbox("Full Brightness",   &cfg.brightness);

    Section("ITEMS");
    ImGui::Checkbox("Auto Reward Ads",   &cfg.autoReward);
    ImGui::Checkbox("Infinite Jetpack Fuel", &cfg.jetpackFuel);

    Section("COMBAT");
    ImGui::Checkbox("One Shot Kill Enemy", &cfg.oneShot);

    Section("ECONOMY");
    ImGui::Checkbox("Unlimited Money (9999999)", &cfg.money);

    Section("TOOLS");
    ImGui::Checkbox("No Teleport Cooldown", &cfg.noTeleCd);

    Section("ESP");
    ImGui::Checkbox("Enemy Box (red)",   &cfg.espBox);
    ImGui::Checkbox("Enemy Traceline (red)", &cfg.espLine);

    ImGui::Spacing();
    ImGui::TextDisabled("Drag the circle to move it.");
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Circular FAB: always visible. Tap toggles menu, drag repositions it.
// ---------------------------------------------------------------------------
static bool g_draggingFab = false;

void DrawFAB() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    ImVec2 c(cfg.fabX, cfg.fabY);
    float r = cfg.fabRadius;

    // Shadow ring
    dl->AddCircleFilled(ImVec2(c.x, c.y + 3.0f), r, IM_COL32(0,0,0,40));
    // Body (calm indigo)
    dl->AddCircleFilled(c, r, IM_COL32(0x5B, 0x6B, 0x9A, 255));
    dl->AddCircle(c, r, IM_COL32(0x33, 0x3D, 0x5E, 255), 0, 3.0f);
    // Glyph: a small "menu" icon (3 lines) or "X" when open
    ImU32 line = IM_COL32(0xFF,0xFF,0xFF,255);
    float w = r * 0.55f, h = 2.5f;
    if (cfg.menuOpen) {
        dl->AddLine(ImVec2(c.x - w*0.7f, c.y - w*0.7f), ImVec2(c.x + w*0.7f, c.y + w*0.7f), line, h);
        dl->AddLine(ImVec2(c.x + w*0.7f, c.y - w*0.7f), ImVec2(c.x - w*0.7f, c.y + w*0.7f), line, h);
    } else {
        dl->AddLine(ImVec2(c.x - w, c.y - w*0.5f), ImVec2(c.x + w, c.y - w*0.5f), line, h);
        dl->AddLine(ImVec2(c.x - w, c.y + w*0.0f), ImVec2(c.x + w, c.y + w*0.0f), line, h);
        dl->AddLine(ImVec2(c.x - w, c.y + w*0.5f), ImVec2(c.x + w, c.y + w*0.5f), line, h);
    }

    // Hit-test + drag handling
    if (g_touch.down) {
        float dx = g_touch.x - cfg.fabX;
        float dy = g_touch.y - cfg.fabY;
        if (dx*dx + dy*dy <= (r+8.0f)*(r+8.0f)) {
            if (!g_draggingFab) {
                // distinguish tap vs drag by movement threshold below
                g_draggingFab = true;
                g_touch.consumed = true;
            }
        }
    } else {
        if (g_draggingFab) {
            // released: if barely moved -> toggle menu
            static float lastX = 0, lastY = 0;
            if (std::fabs(cfg.fabX - lastX) < 6.0f && std::fabs(cfg.fabY - lastY) < 6.0f) {
                cfg.menuOpen = !cfg.menuOpen;
            }
            lastX = cfg.fabX; lastY = cfg.fabY;
            g_draggingFab = false;
        }
    }
    if (g_draggingFab && g_touch.down) {
        cfg.fabX = g_touch.x;
        cfg.fabY = g_touch.y;
        g_touch.consumed = true;
    }
}
