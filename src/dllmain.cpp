#include "ewf.h"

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

// SteamStub decrypts .text only after the loader has run us, so code hooks wait for it.
DWORD WINAPI HookThread(LPVOID) {
    auto text = ModuleSections(g_game, ".text");
    if (text.empty()) return 0;
    const char* probe = "F2 0F 10 83 80 00 00 00 F2 0F 10 8B 88 00 00 00 F2 0F 10 93 90 00 00 00";
    for (int i = 0; i < 1200 && !FindPattern(text, probe); i++) Sleep(100);
    bool ok = HookSceneShake(text);
    ok |= HookCameraSway(text);
    ok |= HookFov(text);
    ok |= HookAimSensitivity(text);
    ok |= HookMenuCursor(text);
    ok |= HookScopeBars(g_game, text);
    std::string hooked;
    for (auto& h : g_hooked) hooked += (hooked.empty() ? "" : ", ") + h;
    if (!hooked.empty()) Log("Hooks: %s", hooked.c_str());
    int expected = cfg.ultrawide && cfg.removeCutsceneBars ? 10 : 5;
    Log("Ready: %d of %d hooks", (int)g_hooked.size(), expected);

    // The game imports dinput8.dll, so it is loaded by now if it is going to be.
    wchar_t exe[MAX_PATH], dinput8[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring gameDir = exe;
    gameDir.resize(gameDir.find_last_of(L"\\/") + 1);
    if (HMODULE d = GetModuleHandleW(L"dinput8.dll")) GetModuleFileNameW(d, dinput8, MAX_PATH);
    for (auto& line : TewTweaksReport(gameDir, dinput8)) Log("%s", line.c_str());
    if (!ok) return 0;

    static const char* names[kHookIds] = {"scene shake", "camera sway", "fov", "aim sensitivity", "menu cursor",
                                          "scope bars"};
    bool reported[kHookIds] = {};
    FILETIME last{};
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

void Init() {
    std::string winmm = LoadRealWinmm(g_self);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    g_game = GetModuleHandleW(nullptr);
    LoadConfig();
    // The game is DPI-unaware; with Windows display scaling the borderless window would be blurry.
    if (cfg.borderless) SetProcessDPIAware();
    OpenLog();
    LogHeader();
    if (!winmm.empty()) Log("%s", winmm.c_str());
    if (GetFileAttributesW((g_dir + L"EvilWithinFix.asi").c_str()) != INVALID_FILE_ATTRIBUTES)
        Log("WARN EvilWithinFix.asi from an older version is still in the game folder. Delete it: winmm.dll now "
            "contains the whole fix.");
    ApplyUltrawide(g_game);
    ApplyCommandLine();
    if (HANDLE t = CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.borderless)
        if (HANDLE t = CreateThread(nullptr, 0, BorderlessThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace
}  // namespace ewf

// winmm.def lists the exports, so MinGW does not export every symbol and the linker can drop unused Zydis code.
extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        ewf::g_self = inst;
        DisableThreadLibraryCalls(inst);
        ewf::Init();
    }
    return TRUE;
}
