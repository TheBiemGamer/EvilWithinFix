#include "ewf.h"

#include <algorithm>

namespace ewf {

namespace {

// Never freed: unhooking at DLL detach would run after safetyhook's own statics are gone.
SafetyHookMid& g_mouseHook = *new SafetyHookMid;
SafetyHookMid& g_menuMouseHook = *new SafetyHookMid;
uintptr_t g_menuResume;  // past the game's y conversion

void ScaleAimMouse(SafetyHookContext& c) {
    float scale = *(float*)(c.rbx + 0x604);
    g_hookRuns[kAimSensitivity]++;
    // The game switches between a few scales; log each one once.
    static float seen[8];
    static int seenCount;
    if (scale != 1.0f && seenCount < 8 && std::find(seen, seen + seenCount, scale) == seen + seenCount) {
        seen[seenCount++] = scale;
        Log("Aim sensitivity: the game uses %.2f while aiming", scale);
    }
    float aim = cfg.aimSensitivity;
    if (scale > 0.0f && scale != 1.0f && aim > 0.0f) c.xmm0.f32[0] *= aim / scale;
}

void CarryMenuMouse(SafetyHookContext& c) {
    static float restX, restY;
    float scale = c.xmm2.f32[0] * *(float*)(c.rax + 0x30);
    int* d = (int*)(c.rsp + 0x64);
    g_hookRuns[kMenuCursor]++;
    if (!cfg.fixMenuCursor) { restX = restY = 0.0f; return; }
    float x = d[0] * scale + restX, y = d[1] * scale + restY;
    d[0] = (int)x;
    d[1] = (int)y;
    restX = x - d[0];
    restY = y - d[1];
    c.rip = g_menuResume;
}

}  // namespace

// The game lowers the aim scale at +0x604 while aiming, and the controller reads it too,
// so the hook cancels it in the mouse multiplier instead of changing the field.
bool HookAimSensitivity(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "F3 0F 10 05 ?? ?? ?? ?? F3 0F 59 83 04 06 00 00 F3 0F 59 F8 F3 0F 59 F0");
    return InstallMid(g_mouseHook, "aim sensitivity", m, 8, ScaleAimMouse);
}

// The menu scales each mouse event by m_menu_sensitivity and truncates it to whole pixels,
// so small events are lost; carry the remainder to the next event instead.
bool HookMenuCursor(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "0F 28 CA F3 0F 59 48 30 66 0F 6E 44 24 64 0F 5B C0 F3 0F 59 C8 F3 0F 2C C9 89 4C 24 64");
    g_menuResume = (uintptr_t)m + 55;
    return InstallMid(g_menuMouseHook, "menu cursor", m, 0, CarryMenuMouse);
}

}  // namespace ewf
