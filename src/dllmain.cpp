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
    float shakeNormal = 0.5f;
    float shakeSmall = 0.5f;
    bool disableHeadBob = false;
    float fov = 0.0f;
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
    cfg.shakeNormal = IniFloat(L"Camera", L"ShakeScale", 0.5f, ini);
    cfg.shakeSmall = IniFloat(L"Camera", L"SmallShakeScale", cfg.shakeNormal, ini);
    cfg.disableHeadBob = IniBool(L"Camera", L"DisableHeadBob", false, ini);
    cfg.fov = IniFloat(L"FOV", L"FOV", 0.0f, ini);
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

// pattern: hex bytes separated by spaces, "??" for wildcards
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

// The engine reads +cvar arguments from the command line at startup, so the
// camera settings go in there rather than through engine internals.
std::wstring g_cmdW;
std::string g_cmdA;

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
    wchar_t num[32];
    swprintf(num, 32, L"%.3f", cfg.shakeNormal);
    AppendArg(extra, L"cam_HandheldShakeNormalScale", num);
    swprintf(num, 32, L"%.3f", cfg.shakeSmall);
    AppendArg(extra, L"cam_HandheldShakeSmallScale", num);
    if (cfg.disableHeadBob) AppendArg(extra, L"pm_noBob", L"1");
    if (cfg.ultrawide && cfg.removeCutsceneBars) AppendArg(extra, L"r_letterBoxMode", L"0");
    if (!cfg.extraArgs.empty()) { extra += L" "; extra += cfg.extraArgs; }

    g_cmdW = std::wstring(GetCommandLineW()) + extra;
    int n = WideCharToMultiByte(CP_ACP, 0, g_cmdW.c_str(), -1, nullptr, 0, nullptr, nullptr);
    g_cmdA.resize(n);
    WideCharToMultiByte(CP_ACP, 0, g_cmdW.c_str(), -1, g_cmdA.data(), n, nullptr, nullptr);

    for (const wchar_t* dll : {L"kernelbase.dll", L"kernel32.dll"}) {
        HMODULE m = GetModuleHandleW(dll);
        if (!m) continue;
        void* fw = (void*)GetProcAddress(m, "GetCommandLineW");
        void* fa = (void*)GetProcAddress(m, "GetCommandLineA");
        if (fw) HookReturnPtr(fw, g_cmdW.c_str());
        if (fa) HookReturnPtr(fa, g_cmdA.c_str());
    }
    Log("command line: %s", g_cmdA.c_str());
}

void Init() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    LoadConfig();
    if (cfg.log) g_log = _wfopen((g_dir + L"EvilWithinFix.log").c_str(), L"w");
    Log("EvilWithinFix " EWF_VERSION);
    ApplyUltrawide();
    ApplyCommandLine();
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
