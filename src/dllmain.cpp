#include "ewf.h"

#include <algorithm>
#include <string_view>

namespace ewf {
namespace {

HMODULE g_self;

void LogHeader() {
    LogPlain("EvilWithinFix " EWF_VERSION " - https://github.com/TheBiemGamer/EvilWithinFix");
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = wcsrchr(exe, L'\\');
    auto nt = (IMAGE_NT_HEADERS*)((uint8_t*)g_game + ((IMAGE_DOS_HEADER*)g_game)->e_lfanew);
    DWORD build = nt->FileHeader.TimeDateStamp;
    g_testedBuild = build == kTestedBuild;
    LogPlain("Game: %ls, build %08lX%s", name ? name + 1 : exe, build, g_testedBuild ? " (tested)" : "");
    if (!g_testedBuild)
        LogPlain("WARN  This game build is not tested (tested: %08lX). Some fixes may not work.\n"
                 "      If something is wrong, report it with this log.", kTestedBuild);

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto wineVersion = (const char* (*)())(void*)GetProcAddress(ntdll, "wine_get_version");
    auto rtlGetVersion = (LONG(WINAPI*)(OSVERSIONINFOW*))(void*)GetProcAddress(ntdll, "RtlGetVersion");
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof(v);
    if (wineVersion) LogPlain("System: Wine %s", wineVersion());
    else if (rtlGetVersion && rtlGetVersion(&v) == 0)
        LogPlain("System: Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);

    std::string settings;
    if (GetFileAttributesW((g_dir + L"EvilWithinFix.ini").c_str()) == INVALID_FILE_ATTRIBUTES)
        settings = "no EvilWithinFix.ini found, using the defaults";
    else if (std::string changed = SettingChanges(Settings(Config{}), Settings(cfg), false); changed.empty())
        settings = "EvilWithinFix.ini, all defaults";
    else
        settings = "EvilWithinFix.ini, changed from default: " + changed;
    LogPlain("Settings: %s", settings.c_str());
    LogPlain("");
}

// The folder of the game exe, with a trailing slash. The loader can also load this asi from a subfolder.
std::wstring GameDir() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    dir.resize(dir.find_last_of(L"\\/") + 1);
    return dir;
}

// SteamStub may not have decrypted .text yet when this asi loads, so code hooks wait for it.
DWORD WINAPI HookThread(LPVOID) {
    auto text = ModuleSections(g_game, ".text");
    if (text.empty()) return 0;
    const char* probe = "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00";
    for (int i = 0; i < 1200 && !FindPattern(text, probe); i++) Sleep(100);
    ApplyFastStartup(text);
    bool ok = HookSceneShake(text);
    ok |= HookCameraSway(text);
    ok |= HookFov(text);
    ok |= HookAimSensitivity(text);
    ok |= HookMenuCursor(text);
    ok |= HookScopeBars(g_game, text);
    std::string hooked;
    for (auto& h : g_hooked) hooked += (hooked.empty() ? "" : ", ") + h;
    if (!hooked.empty()) Log("Hooks: %s", hooked.c_str());
    // Taken before Ready, so a save after that line or during the TEW_Tweaks wait still reloads.
    FILETIME last{};
    ReloadConfigIfChanged(last);
    int expected = cfg.ultrawide && cfg.removeCutsceneBars ? 10 : 5;
    Log("Ready: %d of %d hooks", (int)g_hooked.size(), expected);

    std::wstring gameDir = GameDir();
    // The loader loads one asi after another, so TEW_Tweaks.asi can load just after this point.
    bool tewIni = GetFileAttributesW((gameDir + L"TEW_Tweaks.ini").c_str()) != INVALID_FILE_ATTRIBUTES;
    for (int i = 0; tewIni && !GetModuleHandleW(L"TEW_Tweaks.asi") && i < 50; i++) Sleep(100);
    for (auto& line : TewTweaksReport(gameDir, GetModuleHandleW(L"TEW_Tweaks.asi") != nullptr)) Log("%s", line.c_str());
    if (!ok) return 0;

    static const char* names[kHookIds] = {"scene shake", "camera sway", "fov", "aim sensitivity", "menu cursor",
                                          "scope bars"};
    bool reported[kHookIds] = {};
    for (;;) {
        Sleep(1000);
        std::string running;
        for (int i = 0; i < kHookIds; i++) {
            if (reported[i] || g_hookRuns[i] == 0) continue;
            reported[i] = true;
            running += (running.empty() ? "" : ", ") + std::string(names[i]);
        }
        if (!running.empty()) Log("Hooks running: %s", running.c_str());
        auto before = Settings(cfg);
        if (!ReloadConfigIfChanged(last)) continue;
        std::string changes = SettingChanges(before, Settings(cfg), true);
        Log("Ini reloaded: %s", changes.empty() ? "no changes" : changes.c_str());
    }
}

// Versions 1.3.x were a winmm.dll that held the whole fix. The game loads it before this asi,
// so with both in the folder every patch would go in twice.
bool OldWinmmFixLoaded() {
    HMODULE old = GetModuleHandleW((GameDir() + L"winmm.dll").c_str());
    if (!old) return false;
    const std::string_view mark = "github.com/TheBiemGamer/EvilWithinFix";
    for (auto& s : ModuleSections(old, ".rdata"))
        if (std::search(s.base, s.base + s.size, mark.begin(), mark.end()) != s.base + s.size) return true;
    return false;
}

DWORD WINAPI OldWinmmMessage(LPVOID) {
    MessageBoxW(nullptr,
                L"The winmm.dll in the game folder is an older version of EvilWithinFix. "
                L"It still runs, so this version stays off.\n\n"
                L"To use this version, close the game and delete winmm.dll from the game folder.",
                L"EvilWithinFix", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    return 0;
}

void Init() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    // The old fix owns EvilWithinFix.log, so this copy leaves it alone and says so in a window.
    if (OldWinmmFixLoaded()) {
        if (HANDLE t = CreateThread(nullptr, 0, OldWinmmMessage, nullptr, 0, nullptr)) CloseHandle(t);
        return;
    }
    g_game = GetModuleHandleW(nullptr);
    LoadConfig();
    // The game is DPI-unaware; with Windows display scaling the borderless window would be blurry.
    if (cfg.borderless) SetProcessDPIAware();
    OpenLog();
    LogHeader();
    ApplyUltrawide(g_game);
    ApplyCommandLine();
    if (HANDLE t = CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.borderless)
        if (HANDLE t = CreateThread(nullptr, 0, BorderlessThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace
}  // namespace ewf

extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        ewf::g_self = inst;
        DisableThreadLibraryCalls(inst);
        ewf::Init();
    }
    return TRUE;
}
