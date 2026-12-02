#include "ewf.h"

namespace ewf {
namespace {

HMODULE g_self;

// SteamStub decrypts .text only after the loader has run us, so code hooks wait for it.
DWORD WINAPI HookThread(LPVOID) {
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

void Init() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    LoadConfig();
    // The game is DPI-unaware; with Windows display scaling the borderless window would be blurry.
    if (cfg.borderless) SetProcessDPIAware();
    OpenLog();
    Log("EvilWithinFix " EWF_VERSION);
    ApplyUltrawide();
    ApplyCommandLine();
    Log("camera: camera sway %.2f, scene shake %.2f, fov scale %.2f", cfg.cameraSway.load(), cfg.sceneShake.load(), cfg.fovScale.load());
    if (HANDLE t = CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (cfg.borderless)
        if (HANDLE t = CreateThread(nullptr, 0, BorderlessThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace
}  // namespace ewf

// One explicit export stops MinGW from exporting every safetyhook and Zydis symbol,
// which also lets the linker drop the parts of Zydis we do not use.
extern "C" __declspec(dllexport) BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        ewf::g_self = inst;
        DisableThreadLibraryCalls(inst);
        ewf::Init();
    }
    return TRUE;
}
