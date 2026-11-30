#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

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
    float sceneShake = 1.0f;
    float cameraSway = 0.5f;
    float fovScale = 1.0f;
    bool borderless = true;
    std::vector<std::pair<const wchar_t*, std::wstring>> tweaks;
    std::wstring extraArgs;
} cfg;

std::wstring IniStr(const wchar_t* sec, const wchar_t* key, const wchar_t* def, const std::wstring& ini) {
    wchar_t buf[1024];
    GetPrivateProfileStringW(sec, key, def, buf, 1024, ini.c_str());
    std::wstring s = buf;
    // GetPrivateProfileString keeps trailing ";" comments; strip them
    size_t c = s.find(L';');
    if (c != std::wstring::npos) s.resize(c);
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    return s;
}
float IniFloat(const wchar_t* sec, const wchar_t* key, float def, const std::wstring& ini) {
    std::wstring s = IniStr(sec, key, L"", ini);
    return s.empty() ? def : wcstof(s.c_str(), nullptr);
}
bool IniBool(const wchar_t* sec, const wchar_t* key, bool def, const std::wstring& ini) {
    std::wstring s = IniStr(sec, key, L"", ini);
    if (s.empty()) return def;
    return s == L"1" || _wcsicmp(s.c_str(), L"true") == 0;
}

void LoadConfig() {
    std::wstring ini = g_dir + L"EvilWithinFix.ini";
    cfg.log = IniBool(L"General", L"Log", true, ini);
    cfg.ultrawide = IniBool(L"Ultrawide", L"Enabled", true, ini);
    cfg.width = (int)IniFloat(L"Ultrawide", L"Width", 0, ini);
    cfg.height = (int)IniFloat(L"Ultrawide", L"Height", 0, ini);
    cfg.removeCutsceneBars = IniBool(L"Ultrawide", L"RemoveCutsceneBars", true, ini);
    cfg.sceneShake = IniFloat(L"Camera", L"SceneShake", 1.0f, ini);
    cfg.cameraSway = IniFloat(L"Camera", L"CameraSway", 0.5f, ini);
    cfg.fovScale = IniFloat(L"FOV", L"Scale", 1.0f, ini);
    cfg.borderless = IniBool(L"Display", L"Borderless", true, ini);
    // ini key -> cvar; an empty value leaves the game's own setting alone
    static const std::pair<const wchar_t*, const wchar_t*> tweakKeys[] = {
        {L"Console", L"com_allowConsole"},     {L"SkipIntroVideo", L"com_skipIntroVideo"},
        {L"Anisotropy", L"vt_maxAniso"},       {L"VSync", L"r_swapInterval"},
        {L"SkipGlare", L"r_skipGlare"},        {L"MouseSmoothing", L"m_smooth"},
    };
    cfg.tweaks.clear();
    for (auto& [key, cvar] : tweakKeys) {
        std::wstring v = IniStr(L"Tweaks", key, L"", ini);
        if (!v.empty()) cfg.tweaks.emplace_back(cvar, v);
    }
    cfg.extraArgs = IniStr(L"Console", L"ExtraArgs", L"", ini);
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

// Trampolines need to sit within rel32 range of the game code they jump from.
uint8_t* AllocNear(void* target, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity, t = (uintptr_t)target;
    for (uintptr_t a = (t & ~(gran - 1)) - gran; a > gran && t - a < 0x7ff00000; a -= gran)
        if (void* p = VirtualAlloc((void*)a, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
            return (uint8_t*)p;
    return nullptr;
}

struct Emitter {
    uint8_t* p;
    void bytes(std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }
    void raw(const void* src, size_t n) { memcpy(p, src, n); p += n; }
    void u32(uint32_t v) { memcpy(p, &v, 4); p += 4; }
    void ripRel(const void* target) { u32((uint32_t)((uint8_t*)target - (p + 4))); }
    void jmpAbs(const void* to) { bytes({0xFF, 0x25, 0, 0, 0, 0}); memcpy(p, &to, 8); p += 8; }
};

void PatchJmp(uint8_t* at, size_t len, const void* to) {
    uint8_t buf[32];
    memset(buf, 0x90, len);
    buf[0] = 0xE9;
    int32_t rel = (int32_t)((const uint8_t*)to - (at + 5));
    memcpy(buf + 1, &rel, 4);
    WriteMem(at, buf, len);
}

// Live scale values, read by the trampolines every frame.
float* g_handheldScale;
float* g_bobScale;
// Frame counters bumped by the trampolines, logged to show each hook actually runs.
volatile LONG* g_swayFrames;
volatile LONG* g_bobFrames;

// Some frames apply the shake without rewriting it, so remember the game's values
// and rescale those instead of compounding the scale on our own output.
void ScaleSceneShake(uint8_t* view) {
    static const uint32_t offs[6] = {0x2fc, 0x300, 0x304, 0x35c, 0x360, 0x364};
    static float orig[6], written[6];
    for (int i = 0; i < 6; i++) {
        float* f = (float*)(view + offs[i]);
        if (*f != written[i] || *f == 0.0f) orig[i] = *f;
        *f = written[i] = orig[i] * *g_handheldScale;
    }
    InterlockedIncrement(g_swayFrames);
}

// idView::ApplyHandheldShake adds the shake translation (+0x2fc) and angles (+0x35c)
// to the render view.
bool HookHandheldShake(const std::vector<Section>& text, uint8_t* page) {
    uint8_t* at = FindPattern(text,
        "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00 "
        "48 81 C3 98 00 00 00 48 8D 54 24 20 48 8B CB 66 0F 5A C0 66 0F 5A C9 66 0F 5A D2 "
        "F3 0F 58 87 FC 02 00 00");
    if (!at) { Log("scene shake: code not found"); return false; }
    g_handheldScale = (float*)page;
    *g_handheldScale = cfg.sceneShake;
    Emitter e{page + 16};
    uint8_t* code = e.p;
    g_swayFrames = (volatile LONG*)(page + 8);
    void* fn = (void*)&ScaleSceneShake;
    e.bytes({0x48, 0x83, 0xEC, 0x20});     // sub rsp, 20h
    e.bytes({0x48, 0x8B, 0xCF});           // mov rcx, rdi
    e.bytes({0x48, 0xB8}); e.raw(&fn, 8);  // mov rax, ScaleSceneShake
    e.bytes({0xFF, 0xD0});                 // call rax
    e.bytes({0x48, 0x83, 0xC4, 0x20});     // add rsp, 20h
    e.raw(at, 8);  // displaced movsd xmm0, [rbx+0x80]
    e.jmpAbs(at + 8);
    PatchJmp(at, 8, code);
    Log("scene shake: hooked at %p", at);
    return true;
}

// idView::ApplyBob blends viewBob/viewBobAngles into the view by the bob weight in xmm6.
bool HookHeadBob(const std::vector<Section>& text, uint8_t* page) {
    uint8_t* m = FindPattern(text,
        "48 8D BE 98 00 00 00 48 8D 54 24 20 48 8B CF 0F 28 F0 E8 ?? ?? ?? ?? "
        "F3 0F 10 1D ?? ?? ?? ?? 0F 57 D2 0F 28 CB F3 0F 5C CE");
    if (!m) { Log("camera sway: code not found"); return false; }
    uint8_t* at = m + 7;  // lea rdx,[rsp+20h]; mov rcx,rdi; movaps xmm6,xmm0
    g_bobScale = (float*)(page + 4);
    *g_bobScale = cfg.cameraSway;
    Emitter e{page + 256};
    uint8_t* code = e.p;
    g_bobFrames = (volatile LONG*)(page + 12);
    e.bytes({0xF0, 0xFF, 0x05}); e.ripRel((void*)g_bobFrames);  // lock inc dword [counter]
    e.raw(at, 11);
    e.bytes({0xF3, 0x0F, 0x59, 0x35}); e.ripRel(g_bobScale);  // mulss xmm6, [scale]
    e.jmpAbs(at + 11);
    PatchJmp(at, 11, code);
    Log("camera sway: hooked at %p", at);
    return true;
}

// Lives in the trampoline page because the FOV trampoline reads it rip-relative.
float* g_fovOut;

// Scale the tangent rather than the angle, so zoomed-in aiming views stay proportional.
float ScaleFov(float deg) {
    if (cfg.fovScale == 1.0f || deg <= 0.0f || deg >= 179.0f) return deg;
    const float k = 3.14159265f / 360.0f;
    float out = atanf(tanf(deg * k) * cfg.fovScale) / k;
    return out < 179.0f ? out : 179.0f;
}

void AdjustFov(const uint8_t* view) {
    g_fovOut[0] = ScaleFov(*(const float*)(view + 0x26c));
    g_fovOut[1] = ScaleFov(*(const float*)(view + 0x270));
}

// idRenderWorldLocal::RenderScene builds the projection from the view's fov_x (+0x26c)
// and fov_y (+0x270); swap in scaled copies there without touching the view itself.
bool HookFov(const std::vector<Section>& text, uint8_t* page) {
    uint8_t* at = FindPattern(text,
        "F3 0F 10 87 78 02 00 00 F3 0F 10 9F 74 02 00 00 F3 0F 10 97 70 02 00 00 49 8B CC "
        "F3 0F 10 8F 6C 02 00 00 F3 44 0F 11 44 24 30 F3 0F 11 74 24 28 F3 0F 11 44 24 20");
    if (!at) { Log("fov: code not found"); return false; }
    g_fovOut = (float*)(page + 512);
    Emitter e{page + 528};
    uint8_t* code = e.p;
    void* fn = (void*)&AdjustFov;
    e.bytes({0x48, 0x83, 0xEC, 0x20});                       // sub rsp, 20h
    e.bytes({0x48, 0x8B, 0xCF});                             // mov rcx, rdi
    e.bytes({0x48, 0xB8}); e.raw(&fn, 8);                    // mov rax, AdjustFov
    e.bytes({0xFF, 0xD0});                                   // call rax
    e.bytes({0x48, 0x83, 0xC4, 0x20});                       // add rsp, 20h
    e.raw(at, 16);                                           // movss xmm0/xmm3 from the view
    e.bytes({0xF3, 0x0F, 0x10, 0x15}); e.ripRel(g_fovOut + 1);  // movss xmm2, [fov_y]
    e.raw(at + 24, 3);                                       // mov rcx, r12
    e.bytes({0xF3, 0x0F, 0x10, 0x0D}); e.ripRel(g_fovOut);   // movss xmm1, [fov_x]
    e.raw(at + 35, 19);                                      // stack argument stores
    e.jmpAbs(at + 54);
    PatchJmp(at, 8, code);
    Log("fov: hooked at %p, scale %.2f", at, cfg.fovScale);
    return true;
}

// SteamStub decrypts .text only after the loader has run us, so code hooks wait for it.
DWORD WINAPI CameraThread(LPVOID) {
    auto text = ModuleSections(GetModuleHandleW(nullptr), ".text");
    if (text.empty()) return 0;
    uint8_t* page = AllocNear(text[0].base, 4096);
    if (!page) { Log("camera: no trampoline memory"); return 0; }
    const char* probe = "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00";
    for (int i = 0; i < 1200 && !FindPattern(text, probe); i++) Sleep(100);
    bool ok = HookHandheldShake(text, page);
    ok |= HookHeadBob(text, page);
    ok |= HookFov(text, page);
    if (!ok) return 0;

    std::wstring ini = g_dir + L"EvilWithinFix.ini";
    FILETIME last{};
    LONG loggedSway = 0, loggedBob = 0;
    for (int tick = 1;; tick++) {
        Sleep(1000);
        LONG sway = g_swayFrames ? *g_swayFrames : 0, bob = g_bobFrames ? *g_bobFrames : 0;
        if (tick % 10 == 0 && (sway != loggedSway || bob != loggedBob)) {
            Log("frames with camera sway: %ld, with scene shake: %ld", bob, sway);
            loggedSway = sway;
            loggedBob = bob;
        }
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW(ini.c_str(), GetFileExInfoStandard, &fa)) continue;
        if (CompareFileTime(&fa.ftLastWriteTime, &last) == 0) continue;
        bool first = last.dwLowDateTime == 0 && last.dwHighDateTime == 0;
        last = fa.ftLastWriteTime;
        if (first) continue;
        LoadConfig();
        if (g_handheldScale) *g_handheldScale = cfg.sceneShake;
        if (g_bobScale) *g_bobScale = cfg.cameraSway;
        Log("ini reloaded: camera sway %.2f, scene shake %.2f, fov scale %.2f", cfg.cameraSway, cfg.sceneShake, cfg.fovScale);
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
    Log("camera: camera sway %.2f, scene shake %.2f", cfg.cameraSway, cfg.sceneShake);
    if (HANDLE t = CreateThread(nullptr, 0, CameraThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.borderless)
        if (HANDLE t = CreateThread(nullptr, 0, BorderlessThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        Init();
    }
    return TRUE;
}
