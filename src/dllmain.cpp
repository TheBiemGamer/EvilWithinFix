#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <inipp.h>
#include <safetyhook.hpp>

namespace {

HMODULE g_self;
FILE* g_log;
std::wstring g_dir;

void Log(const char* fmt, ...) {
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

struct Config {
    bool log = true;
    bool ultrawide = true;
    int width = 0, height = 0;
    bool removeCutsceneBars = true;
    // Live settings: the ini reload thread writes them while game hooks read them.
    std::atomic<float> sceneShake = 1.0f;
    std::atomic<float> cameraSway = 0.5f;
    std::atomic<float> fovScale = 1.0f;
    std::atomic<float> aimSensitivity = 0.0f;
    std::atomic<bool> fixMenuCursor = true;
    bool borderless = true;
    std::vector<std::pair<const wchar_t*, std::wstring>> tweaks;
    std::wstring extraArgs;
} cfg;

float g_barScale = 0.0f;  // the game's cutscene bar size, saved before RemoveCutsceneBars zeroes it

using IniSection = inipp::Ini<char>::Section;

std::string IniStr(const IniSection& sec, const char* key) {
    std::string v;
    inipp::get_value(sec, key, v);
    return v;
}
float IniFloat(const IniSection& sec, const char* key, float def) {
    std::string v = IniStr(sec, key);
    return v.empty() ? def : strtof(v.c_str(), nullptr);
}
bool IniBool(const IniSection& sec, const char* key, bool def) {
    std::string v = IniStr(sec, key);
    if (v.empty()) return def;
    return v == "1" || _stricmp(v.c_str(), "true") == 0;
}
// The ANSI code page, as GetPrivateProfileString used before.
std::wstring Widen(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
}

void LoadConfig() {
    inipp::Ini<char> ini;
    std::ifstream file(std::filesystem::path(g_dir + L"EvilWithinFix.ini"));
    ini.parse(file);
    ini.strip_trailing_comments();
    auto& s = ini.sections;
    cfg.log = IniBool(s["General"], "Log", true);
    cfg.ultrawide = IniBool(s["Ultrawide"], "Enabled", true);
    cfg.width = (int)IniFloat(s["Ultrawide"], "Width", 0);
    cfg.height = (int)IniFloat(s["Ultrawide"], "Height", 0);
    cfg.removeCutsceneBars = IniBool(s["Ultrawide"], "RemoveCutsceneBars", true);
    cfg.sceneShake = IniFloat(s["Camera"], "SceneShake", 1.0f);
    cfg.cameraSway = IniFloat(s["Camera"], "CameraSway", 0.5f);
    cfg.fovScale = IniFloat(s["FOV"], "Scale", 1.0f);
    cfg.aimSensitivity = IniFloat(s["Mouse"], "AimSensitivity", 0.0f);
    cfg.fixMenuCursor = IniBool(s["Mouse"], "FixMenuCursor", true);
    cfg.borderless = IniBool(s["Display"], "Borderless", true);
    // ini key -> cvar; an empty value leaves the game's own setting alone
    static const std::pair<const char*, const wchar_t*> tweakKeys[] = {
        {"Console", L"com_allowConsole"},     {"SkipIntroVideo", L"com_skipIntroVideo"},
        {"Anisotropy", L"vt_maxAniso"},       {"VSync", L"r_swapInterval"},
        {"SkipGlare", L"r_skipGlare"},        {"MouseSmoothing", L"m_smooth"},
    };
    cfg.tweaks.clear();
    for (auto& [key, cvar] : tweakKeys) {
        std::string v = IniStr(s["Tweaks"], key);
        if (!v.empty()) cfg.tweaks.emplace_back(cvar, Widen(v));
    }
    cfg.extraArgs = Widen(IniStr(s["Console"], "ExtraArgs"));
}

struct Section { uint8_t* base; size_t size; };

std::vector<Section> ModuleSections(HMODULE mod, const char* name) {
    std::vector<Section> out;
    auto dos = (IMAGE_DOS_HEADER*)mod;
    auto nt = (IMAGE_NT_HEADERS*)((uint8_t*)mod + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
        if (!name || strncmp((const char*)sec->Name, name, 8) == 0)
            out.push_back({(uint8_t*)mod + sec->VirtualAddress, sec->Misc.VirtualSize});
    return out;
}

// Pattern: hex bytes separated by spaces, "??" for a wildcard.
uint8_t* FindPattern(const std::vector<Section>& secs, const char* pattern) {
    std::vector<int> pat;
    for (const char* p = pattern; *p;) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { pat.push_back(-1); p += (p[1] == '?') ? 2 : 1; continue; }
        pat.push_back((int)strtoul(std::string(p, 2).c_str(), nullptr, 16));
        p += 2;
    }
    for (auto& s : secs) {
        for (size_t i = 0; i + pat.size() <= s.size; i++) {
            size_t j = 0;
            while (j < pat.size() && (pat[j] < 0 || s.base[i + j] == pat[j])) j++;
            if (j == pat.size()) return s.base + i;
        }
    }
    return nullptr;
}

void WriteMem(void* dst, const void* src, size_t n) {
    DWORD old;
    VirtualProtect(dst, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(dst, src, n);
    VirtualProtect(dst, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), dst, n);
}

void ApplyUltrawide() {
    if (!cfg.ultrawide) return;
    int w = cfg.width, h = cfg.height;
    if (w <= 0 || h <= 0) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm);
        w = dm.dmPelsWidth;
        h = dm.dmPelsHeight;
    }
    if (w <= 0 || h <= 0) { Log("ultrawide: no resolution, skipped"); return; }
    float aspect = (float)w / (float)h;
    Log("ultrawide: resolution %dx%d, aspect %.4f", w, h, aspect);

    // .rdata float pool: 0.28889 (2.5:1 letterbox bar size), 9/16, 16/9
    auto rdata = ModuleSections(GetModuleHandleW(nullptr), ".rdata");
    uint8_t* p = FindPattern(rdata, "3F E9 93 3E 00 00 10 3F 39 8E E3 3F");
    if (!p) { Log("ultrawide: aspect constants not found (game version?)"); return; }
    if (aspect > 16.0f / 9.0f + 0.01f) {
        WriteMem(p + 8, &aspect, 4);
        Log("ultrawide: 16:9 constant at %p set to %.4f", p + 8, aspect);
    }
    if (cfg.removeCutsceneBars) {
        g_barScale = *(float*)p;
        float zero = 0.0f;
        WriteMem(p, &zero, 4);
        Log("ultrawide: cutscene bars removed");
    }
}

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

void ApplyCommandLine() {
    std::wstring extra;
    for (auto& [cvar, v] : cfg.tweaks) AppendArg(extra, cvar, v.c_str());
    if (cfg.ultrawide && cfg.removeCutsceneBars) AppendArg(extra, L"r_letterBoxMode", L"0");
    if (cfg.borderless) {
        // Start windowed at the primary monitor's size; BorderlessThread strips the frame.
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        AppendArg(extra, L"r_fullscreen", L"0");
        if (GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            wchar_t num[16];
            swprintf(num, 16, L"%ld", mi.rcMonitor.right - mi.rcMonitor.left);
            AppendArg(extra, L"r_windowWidth", num);
            swprintf(num, 16, L"%ld", mi.rcMonitor.bottom - mi.rcMonitor.top);
            AppendArg(extra, L"r_windowHeight", num);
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
    Log("command line: %s", g_cmdA.c_str());
}

// Never freed: unhooking at DLL detach would run after safetyhook's own statics are gone.
SafetyHookMid& g_shakeHook = *new SafetyHookMid;
SafetyHookMid& g_bobHook = *new SafetyHookMid;
SafetyHookMid& g_fovHook = *new SafetyHookMid;
SafetyHookMid& g_mouseHook = *new SafetyHookMid;
SafetyHookMid& g_menuMouseHook = *new SafetyHookMid;
SafetyHookMid& g_barSizeHook = *new SafetyHookMid;
SafetyHookMid& g_binocularHook = *new SafetyHookMid;
SafetyHookMid& g_binocularEndHook = *new SafetyHookMid;
SafetyHookMid& g_sightingHook = *new SafetyHookMid;
SafetyHookMid& g_sightingEndHook = *new SafetyHookMid;
// Frame counters, logged to show each hook actually runs.
std::atomic<long> g_shakeFrames, g_bobFrames;
// Menu mouse events, and how many the game would have rounded to no movement on an axis.
std::atomic<long> g_menuMoves, g_menuMovesLost;

// Some frames apply the shake without rewriting it, so remember the game's values
// and rescale those instead of compounding the scale on our own output.
void ScaleSceneShake(uint8_t* view) {
    static const uint32_t offs[6] = {0x2fc, 0x300, 0x304, 0x35c, 0x360, 0x364};
    static float orig[6], written[6];
    for (int i = 0; i < 6; i++) {
        float* f = (float*)(view + offs[i]);
        if (*f != written[i] || *f == 0.0f) orig[i] = *f;
        *f = written[i] = orig[i] * cfg.sceneShake;
    }
    g_shakeFrames++;
}

// idView::ApplyHandheldShake adds the shake translation (+0x2fc) and angles (+0x35c)
// to the render view (rdi).
bool HookSceneShake(const std::vector<Section>& text) {
    uint8_t* at = FindPattern(text,
        "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00 "
        "48 81 C3 98 00 00 00 48 8D 54 24 20 48 8B CB 66 0F 5A C0 66 0F 5A C9 66 0F 5A D2 "
        "F3 0F 58 87 FC 02 00 00");
    if (!at) { Log("scene shake: code not found"); return false; }
    g_shakeHook = safetyhook::create_mid(at, [](SafetyHookContext& c) { ScaleSceneShake((uint8_t*)c.rdi); });
    if (!g_shakeHook) { Log("scene shake: hook failed at %p", at); return false; }
    Log("scene shake: hooked at %p", at);
    return true;
}

// idView::ApplyBob adds viewBob/viewBobAngles by the weight in xmm6 but sets roll to (1 - weight) *
// view roll + weight * bob roll; scaling before (1 - weight) is taken tilts the look-back camera.
bool HookCameraSway(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "48 8D BE 98 00 00 00 48 8D 54 24 20 48 8B CF 0F 28 F0 E8 ?? ?? ?? ?? "
        "F3 0F 10 1D ?? ?? ?? ?? 0F 57 D2 0F 28 CB F3 0F 5C CE "
        "0F 2F D1 77 0D 0F 2F CB 76 05 0F 28 D3 EB 03 0F 28 D1 F3 0F 10 64 24 28");
    if (!m) { Log("camera sway: code not found"); return false; }
    uint8_t* at = m + 59;  // after (1 - weight) is clamped into xmm2
    g_bobHook = safetyhook::create_mid(at, [](SafetyHookContext& c) {
        c.xmm6.f32[0] *= cfg.cameraSway;
        g_bobFrames++;
    });
    if (!g_bobHook) { Log("camera sway: hook failed at %p", at); return false; }
    Log("camera sway: hooked at %p", at);
    return true;
}

// Scale the tangent rather than the angle, so zoomed-in aiming views stay proportional.
float ScaleFov(float deg) {
    float scale = cfg.fovScale;
    if (scale == 1.0f || deg <= 0.0f || deg >= 179.0f) return deg;
    const float k = 3.14159265f / 360.0f;
    float out = atanf(tanf(deg * k) * scale) / k;
    return out < 179.0f ? out : 179.0f;
}

// idRenderWorldLocal::RenderScene loads the view's fov_x and fov_y into xmm1 and xmm2 to
// build the projection; scaling the registers leaves the view itself untouched.
bool HookFov(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "F3 0F 10 87 78 02 00 00 F3 0F 10 9F 74 02 00 00 F3 0F 10 97 70 02 00 00 49 8B CC "
        "F3 0F 10 8F 6C 02 00 00 F3 44 0F 11 44 24 30 F3 0F 11 74 24 28 F3 0F 11 44 24 20");
    if (!m) { Log("fov: code not found"); return false; }
    uint8_t* at = m + 35;  // after the last of the four loads
    g_fovHook = safetyhook::create_mid(at, [](SafetyHookContext& c) {
        c.xmm1.f32[0] = ScaleFov(c.xmm1.f32[0]);
        c.xmm2.f32[0] = ScaleFov(c.xmm2.f32[0]);
    });
    if (!g_fovHook) { Log("fov: hook failed at %p", at); return false; }
    Log("fov: hooked at %p, scale %.2f", at, cfg.fovScale.load());
    return true;
}

// idUsercmdGenLocal::MouseMove multiplies the mouse delta by m_sensitivity and a
// per-frame scale at +0x604 that the game lowers while aiming. The controller code reads
// the same field, so the hook cancels it in the multiplier instead of changing the field.
bool HookAimSensitivity(const std::vector<Section>& text) {
    uint8_t* m = FindPattern(text,
        "F3 0F 10 05 ?? ?? ?? ?? F3 0F 59 83 04 06 00 00 F3 0F 59 F8 F3 0F 59 F0");
    if (!m) { Log("aim sensitivity: code not found"); return false; }
    uint8_t* at = m + 8;
    g_mouseHook = safetyhook::create_mid(at, [](SafetyHookContext& c) {
        float scale = *(float*)(c.rbx + 0x604);
        static float logged = 1.0f;
        if (scale != 1.0f && scale != logged) {
            logged = scale;
            Log("aim sensitivity: game uses %.3f while aiming", logged);
        }
        float aim = cfg.aimSensitivity;
        if (scale > 0.0f && scale != 1.0f && aim > 0.0f) c.xmm0.f32[0] *= aim / scale;
    });
    if (!g_mouseHook) { Log("aim sensitivity: hook failed at %p", at); return false; }
    Log("aim sensitivity: hooked at %p", at);
    return true;
}

// The menu scales each mouse event by m_menu_sensitivity and truncates it to whole pixels,
// so small events are lost; carry the remainder to the next event instead.
bool HookMenuCursor(const std::vector<Section>& text) {
    uint8_t* at = FindPattern(text,
        "0F 28 CA F3 0F 59 48 30 66 0F 6E 44 24 64 0F 5B C0 F3 0F 59 C8 F3 0F 2C C9 89 4C 24 64");
    if (!at) { Log("menu cursor: code not found"); return false; }
    static uintptr_t resume = (uintptr_t)at + 55;  // past the y conversion
    g_menuMouseHook = safetyhook::create_mid(at, [](SafetyHookContext& c) {
        static float restX, restY;
        float scale = c.xmm2.f32[0] * *(float*)(c.rax + 0x30);
        int* d = (int*)(c.rsp + 0x64);
        if ((d[0] && (int)(d[0] * scale) == 0) || (d[1] && (int)(d[1] * scale) == 0)) g_menuMovesLost++;
        g_menuMoves++;
        if (!cfg.fixMenuCursor) { restX = restY = 0.0f; return; }
        float x = d[0] * scale + restX, y = d[1] * scale + restY;
        d[0] = (int)x;
        d[1] = (int)y;
        restX = x - d[0];
        restY = y - d[1];
        c.rip = resume;
    });
    if (!g_menuMouseHook) { Log("menu cursor: hook failed at %p", at); return false; }
    Log("menu cursor: hooked at %p", at);
    return true;
}

// Finds a class vtable through its MSVC RTTI type name, e.g. ".?AVidFoo@@".
uint8_t* FindVtable(const char* typeName) {
    HMODULE mod = GetModuleHandleW(nullptr);
    std::string pattern;
    char hex[4];
    for (const char* c = typeName; *c; c++) { snprintf(hex, sizeof(hex), "%02X ", (uint8_t)*c); pattern += hex; }
    pattern += "00";
    uint8_t* name = FindPattern(ModuleSections(mod, ".data"), pattern.c_str());
    if (!name) return nullptr;
    uint32_t typeRva = (uint32_t)(name - 0x10 - (uint8_t*)mod);
    uint8_t* col = nullptr;
    auto rdata = ModuleSections(mod, ".rdata");
    for (auto& sec : rdata)
        for (size_t i = 0; !col && i + 24 <= sec.size; i += 4) {
            auto u = (uint32_t*)(sec.base + i);
            if (u[0] == 1 && u[3] == typeRva && u[5] == (uint32_t)(sec.base + i - (uint8_t*)mod)) col = sec.base + i;
        }
    if (!col) return nullptr;
    for (auto& sec : rdata)
        for (size_t i = 0; i + 16 <= sec.size; i += 8)
            if (*(uint8_t**)(sec.base + i) == col) return sec.base + i + 8;
    return nullptr;
}

std::atomic<int> g_binocularHuds;
std::atomic<uint8_t*> g_sighting;

// A HUD class's constructor and destructor are the only code that loads its vtable
// (lea rax, [rip+x]); the constructor comes first in the exe.
bool FindHudCtorDtor(const std::vector<Section>& text, const char* typeName, uint8_t* sites[2]) {
    uint8_t* vtable = FindVtable(typeName);
    if (!vtable) return false;
    int found = 0;
    for (auto& sec : text)
        for (size_t i = 0; found < 2 && i + 7 <= sec.size; i++) {
            uint8_t* p = sec.base + i;
            if (p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x05 && p + 7 + *(int32_t*)(p + 3) == vtable) sites[found++] = p;
        }
    return found == 2;
}

bool BarsNeeded() {
    if (g_binocularHuds > 0) return true;
    uint8_t* sight = g_sighting;
    if (!sight) return false;
    return (sight[0x40] & 2) != 0;  // bit 1 is set while the scope is shown
}

// The binocular and sniper scope masks rely on the cutscene bars to cover the screen above
// and below them, so the bars come back while one of these HUDs is shown.
bool HookScopeBars(const std::vector<Section>& text) {
    if (!cfg.ultrawide || !cfg.removeCutsceneBars || g_barScale <= 0.0f) return false;
    uint8_t* size = FindPattern(text, "0F BF 80 AE 07 00 00 4C 8B 01 66 0F 6E C8 0F 5B C9 F3 0F 59 0D");
    uint8_t *binoculars[2], *sighting[2];
    if (!size || !FindHudCtorDtor(text, ".?AVtngHUD_Binoculars@@", binoculars) ||
        !FindHudCtorDtor(text, ".?AVtngHUD_Sighting@@", sighting)) {
        Log("scope bars: code not found");
        return false;
    }
    // The renderer recomputes the bar height every frame as screen height (eax) times the
    // constant that RemoveCutsceneBars zeroes; xmm1 holds that product here.
    g_barSizeHook = safetyhook::create_mid(size + 33, [](SafetyHookContext& c) {
        if (BarsNeeded()) c.xmm1.f32[0] = (float)(int)c.rax * g_barScale * 0.5f;
    });
    g_binocularHook = safetyhook::create_mid(binoculars[0], [](SafetyHookContext&) {
        Log("binocular bars: shown (%d)", ++g_binocularHuds);
    });
    g_binocularEndHook = safetyhook::create_mid(binoculars[1], [](SafetyHookContext&) {
        Log("binocular bars: removed (%d)", --g_binocularHuds);
    });
    g_sightingHook = safetyhook::create_mid(sighting[0], [](SafetyHookContext& c) {
        g_sighting = (uint8_t*)c.rbx;
    });
    g_sightingEndHook = safetyhook::create_mid(sighting[1], [](SafetyHookContext& c) {
        uint8_t* self = (uint8_t*)c.rcx;
        g_sighting.compare_exchange_strong(self, nullptr);
    });
    if (!g_barSizeHook || !g_binocularHook || !g_binocularEndHook || !g_sightingHook || !g_sightingEndHook) {
        Log("scope bars: hook failed");
        return false;
    }
    Log("scope bars: hooked at %p, %p, %p, %p and %p", size + 33, binoculars[0], binoculars[1], sighting[0], sighting[1]);
    return true;
}

// SteamStub decrypts .text only after the loader has run us, so code hooks wait for it.
DWORD WINAPI CameraThread(LPVOID) {
    auto text = ModuleSections(GetModuleHandleW(nullptr), ".text");
    if (text.empty()) return 0;
    const char* probe = "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00";
    for (int i = 0; i < 1200 && !FindPattern(text, probe); i++) Sleep(100);
    bool ok = HookSceneShake(text);
    ok |= HookCameraSway(text);
    ok |= HookFov(text);
    ok |= HookAimSensitivity(text);
    ok |= HookMenuCursor(text);
    ok |= HookScopeBars(text);
    if (!ok) return 0;

    std::wstring ini = g_dir + L"EvilWithinFix.ini";
    FILETIME last{};
    long loggedShake = 0, loggedBob = 0, loggedMenu = 0;
    for (int tick = 1;; tick++) {
        Sleep(1000);
        long shake = g_shakeFrames, bob = g_bobFrames;
        if (tick % 10 == 0 && (shake != loggedShake || bob != loggedBob)) {
            Log("frames with camera sway: %ld, with scene shake: %ld", bob, shake);
            loggedShake = shake;
            loggedBob = bob;
        }
        long menu = g_menuMoves;
        if (tick % 10 == 0 && menu != loggedMenu) {
            Log("menu mouse events: %ld, %ld would have lost an axis to rounding", menu, (long)g_menuMovesLost);
            loggedMenu = menu;
        }
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW(ini.c_str(), GetFileExInfoStandard, &fa)) continue;
        if (CompareFileTime(&fa.ftLastWriteTime, &last) == 0) continue;
        bool first = last.dwLowDateTime == 0 && last.dwHighDateTime == 0;
        last = fa.ftLastWriteTime;
        if (first) continue;
        LoadConfig();
        Log("ini reloaded: camera sway %.2f, scene shake %.2f, fov scale %.2f, aim sensitivity %.2f, fix menu cursor %d", cfg.cameraSway.load(), cfg.sceneShake.load(), cfg.fovScale.load(), cfg.aimSensitivity.load(), (int)cfg.fixMenuCursor.load());
    }
}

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
        if (h != fixed) Log("borderless: window %p set to %ldx%ld at %ld,%ld", h, m.right - m.left, m.bottom - m.top, m.left, m.top);
        fixed = h;
    }
}

void Init() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    LoadConfig();
    // The game is DPI-unaware; with Windows display scaling the borderless window would be blurry.
    if (cfg.borderless) SetProcessDPIAware();
    if (cfg.log) g_log = _wfopen((g_dir + L"EvilWithinFix.log").c_str(), L"w");
    Log("EvilWithinFix " EWF_VERSION);
    ApplyUltrawide();
    ApplyCommandLine();
    Log("camera: camera sway %.2f, scene shake %.2f", cfg.cameraSway.load(), cfg.sceneShake.load());
    if (HANDLE t = CreateThread(nullptr, 0, CameraThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.borderless)
        if (HANDLE t = CreateThread(nullptr, 0, BorderlessThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace

// One explicit export stops MinGW from exporting every safetyhook and Zydis symbol,
// which also lets the linker drop the parts of Zydis we do not use.
extern "C" __declspec(dllexport) BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        Init();
    }
    return TRUE;
}
