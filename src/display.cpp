#include "ewf.h"

#include <cstdio>

namespace ewf {
namespace {

float g_barScale = 0.0f;  // the game's cutscene bar size, saved before RemoveCutsceneBars zeroes it

}  // namespace

void ApplyUltrawide(HMODULE game) {
    if (!cfg.ultrawide) return;
    int w = cfg.width, h = cfg.height;
    if (w <= 0 || h <= 0) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm);
        w = dm.dmPelsWidth;
        h = dm.dmPelsHeight;
    }
    if (w <= 0 || h <= 0) { Log("WARN Ultrawide: no screen resolution found, skipped"); return; }
    float aspect = (float)w / (float)h;

    // .rdata float pool: 0.28889 (2.5:1 letterbox bar size), 9/16, 16/9
    auto rdata = ModuleSections(game, ".rdata");
    uint8_t* p = FindPattern(rdata, "3F E9 93 3E 00 00 10 3F 39 8E E3 3F");
    if (!p) {
        Log("ERROR Ultrawide: game code not found. This game version may not be supported.");
        return;
    }
    char where[32] = "";
    if (!g_testedBuild) snprintf(where, sizeof(where), " at game+%llX", (unsigned long long)(p + 8 - (uint8_t*)game));
    if (aspect > 16.0f / 9.0f + 0.01f) {
        WriteMem(p + 8, &aspect, 4);
        Log("Ultrawide: %dx%d, aspect %.3f, 16:9 constant patched%s", w, h, aspect, where);
    } else {
        Log("Ultrawide: %dx%d, aspect %.3f, no change needed", w, h, aspect);
    }
    if (cfg.removeCutsceneBars) {
        g_barScale = *(float*)p;
        float zero = 0.0f;
        WriteMem(p, &zero, 4);
        Log("Cutscene bars: removed");
    }
}

namespace {

// Never freed: unhooking at DLL detach would run after safetyhook's own statics are gone.
SafetyHookMid& g_barSizeHook = *new SafetyHookMid;
SafetyHookMid& g_binocularHook = *new SafetyHookMid;
SafetyHookMid& g_binocularEndHook = *new SafetyHookMid;
SafetyHookMid& g_sightingHook = *new SafetyHookMid;
SafetyHookMid& g_sightingEndHook = *new SafetyHookMid;

std::atomic<int> g_binocularHuds;
std::atomic<uint8_t*> g_sighting;

bool BarsNeeded() {
    if (g_binocularHuds > 0) return true;
    uint8_t* sight = g_sighting;
    if (!sight) return false;
    return (sight[0x40] & 2) != 0;  // bit 1 is set while the scope is shown
}

void ResizeBars(SafetyHookContext& c) {
    g_hookRuns[kBarSize]++;
    if (BarsNeeded()) c.xmm1.f32[0] = (float)(int)c.rax * g_barScale * 0.5f;
}

// A HUD made before the hooks went in was never counted, so never go below 0.
void BinocularDestroyed(SafetyHookContext&) {
    int n = g_binocularHuds;
    while (n > 0 && !g_binocularHuds.compare_exchange_weak(n, n - 1)) {}
    Log("Binoculars: bars removed");
}

void BinocularCreated(SafetyHookContext&) {
    g_binocularHuds++;
    Log("Binoculars: bars shown");
}

void ScopeDestroyed(SafetyHookContext& c) {
    uint8_t* self = (uint8_t*)c.rcx;
    g_sighting.compare_exchange_strong(self, nullptr);
}

void ScopeCreated(SafetyHookContext& c) {
    g_sighting = (uint8_t*)c.rbx;
}

}  // namespace

// The binocular and sniper scope masks rely on the cutscene bars to cover the screen above
// and below them, so the bars come back while one of these HUDs is shown.
bool HookScopeBars(HMODULE game, const std::vector<Section>& text) {
    if (!cfg.ultrawide || !cfg.removeCutsceneBars || g_barScale <= 0.0f) return false;
    uint8_t* size = FindPattern(text, "0F BF 80 AE 07 00 00 4C 8B 01 66 0F 6E C8 0F 5B C9 F3 0F 59 0D");
    uint8_t *binoculars[2] = {}, *sighting[2] = {};
    if (!size || !FindHudCtorDtor(game, text, ".?AVtngHUD_Binoculars@@", binoculars) ||
        !FindHudCtorDtor(game, text, ".?AVtngHUD_Sighting@@", sighting)) {
        Log("ERROR scope bars: game code not found. This game version may not be supported.");
        return false;
    }
    // The renderer recomputes the bar height every frame as screen height (eax) times the
    // constant that RemoveCutsceneBars zeroes; at +33 (addss) xmm1 holds that product.
    if (!InstallMid(g_barSizeHook, "scope bars", size, 33, ResizeBars)) return false;
    // Destroyed before created: a created hook alone would keep the bars on or keep a freed HUD pointer.
    bool binocular = InstallMid(g_binocularEndHook, "binocular HUD destroyed", binoculars[1], 0, BinocularDestroyed) &&
                     InstallMid(g_binocularHook, "binocular HUD created", binoculars[0], 0, BinocularCreated);
    bool scope = InstallMid(g_sightingEndHook, "scope HUD destroyed", sighting[1], 0, ScopeDestroyed) &&
                 InstallMid(g_sightingHook, "scope HUD created", sighting[0], 0, ScopeCreated);
    return binocular || scope;
}

namespace {

// The engine reads +cvar arguments from the command line at startup.
// Never freed: the patched functions keep returning these after our DLL detaches.
std::wstring& g_cmdW = *new std::wstring;
std::string& g_cmdA = *new std::string;

void HookReturnPtr(void* fn, const void* value) {
    uint8_t stub[12] = {0x48, 0xB8};  // mov rax, imm64; ret
    memcpy(stub + 2, &value, 8);
    stub[10] = 0xC3;
    WriteMem(fn, stub, 11);
}

void AppendArg(std::wstring& s, const wchar_t* name, const wchar_t* value) {
    s += L" +";
    s += name;
    s += L" ";
    s += value;
}

}  // namespace

void ApplyCommandLine() {
    std::wstring extra;
    for (auto& [cvar, v] : cfg.tweaks) AppendArg(extra, cvar, v.c_str());
    if (cfg.ultrawide && cfg.removeCutsceneBars) AppendArg(extra, L"r_letterBoxMode", L"0");
    if (cfg.borderless) {
        // Start windowed on the primary monitor, at its size; BorderlessThread strips the frame.
        // The game opens its window at the saved r_windowPosX/Y, which can be on another monitor.
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        AppendArg(extra, L"r_fullscreen", L"0");
        if (GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            wchar_t num[16];
            swprintf(num, 16, L"%ld", mi.rcMonitor.right - mi.rcMonitor.left);
            AppendArg(extra, L"r_windowWidth", num);
            swprintf(num, 16, L"%ld", mi.rcMonitor.bottom - mi.rcMonitor.top);
            AppendArg(extra, L"r_windowHeight", num);
            swprintf(num, 16, L"%ld", mi.rcMonitor.left);
            AppendArg(extra, L"r_windowPosX", num);
            swprintf(num, 16, L"%ld", mi.rcMonitor.top);
            AppendArg(extra, L"r_windowPosY", num);
        }
    }
    if (!cfg.extraArgs.empty()) { extra += L" "; extra += cfg.extraArgs; }

    g_cmdW = std::wstring(GetCommandLineW()) + extra;
    int n = WideCharToMultiByte(CP_ACP, 0, g_cmdW.c_str(), -1, nullptr, 0, nullptr, nullptr);
    g_cmdA.resize(n);
    WideCharToMultiByte(CP_ACP, 0, g_cmdW.c_str(), -1, g_cmdA.data(), n, nullptr, nullptr);

    // kernel32's exports are short jmp stubs into kernelbase, too small to overwrite.
    HMODULE m = GetModuleHandleW(L"kernelbase.dll");
    if (!m) m = GetModuleHandleW(L"kernel32.dll");
    void* fw = m ? (void*)GetProcAddress(m, "GetCommandLineW") : nullptr;
    void* fa = m ? (void*)GetProcAddress(m, "GetCommandLineA") : nullptr;
    if (fw) HookReturnPtr(fw, g_cmdW.c_str());
    if (fa) HookReturnPtr(fa, g_cmdA.c_str());
    Log("Command line: %s", g_cmdA.c_str());
}

namespace {

struct WindowSearch { HWND best; long long area; };

BOOL CALLBACK FindGameWindow(HWND h, LPARAM lp) {
    auto* ws = (WindowSearch*)lp;
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    RECT r;
    GetWindowRect(h, &r);
    long long area = (long long)(r.right - r.left) * (r.bottom - r.top);
    if (area > ws->area) *ws = {h, area};
    return TRUE;
}

}  // namespace

// The game recreates or restyles its window on mode changes, so keep enforcing the
// borderless style. Render size and aspect still come from the primary monitor.
DWORD WINAPI BorderlessThread(LPVOID) {
    HWND fixed = nullptr;
    for (;;) {
        Sleep(500);
        WindowSearch ws{};
        EnumWindows(FindGameWindow, (LPARAM)&ws);
        HWND h = ws.best;
        if (!h || IsIconic(h)) continue;
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &mi)) continue;
        const LONG frame = WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
        const LONG exFrame = WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE;
        LONG style = GetWindowLongW(h, GWL_STYLE), ex = GetWindowLongW(h, GWL_EXSTYLE);
        RECT r;
        GetWindowRect(h, &r);
        if (!(style & frame) && !(ex & exFrame) && EqualRect(&r, &mi.rcMonitor)) continue;
        SetWindowLongW(h, GWL_STYLE, (style & ~frame) | WS_POPUP);
        SetWindowLongW(h, GWL_EXSTYLE, ex & ~exFrame);
        const RECT& m = mi.rcMonitor;
        SetWindowPos(h, nullptr, m.left, m.top, m.right - m.left, m.bottom - m.top,
                     SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        if (h != fixed) Log("Borderless: window set to %ldx%ld at %ld,%ld", m.right - m.left, m.bottom - m.top, m.left, m.top);
        fixed = h;
    }
}

}  // namespace ewf
