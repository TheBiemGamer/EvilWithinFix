// Loads the built winmm.dll outside the game and checks what it does at startup.
//
//   load_test.exe <folder with the built winmm.dll and the test ini>
//
// This process is not the game, so the game patches report "not found". It makes a window of its own,
// invisible but framed, for the borderless fix to find. Exit status 0 when every check passes.

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_failed, g_checks;

void Check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        printf("usage: load_test.exe <folder>\n");
        return 2;
    }
    std::string dir = argv[1];
    std::wstring before = GetCommandLineW();
    std::string beforeA = GetCommandLineA();

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ewf_load_test";
    RegisterClassW(&wc);
    // Layered with alpha 0, so the window never shows on screen while the fix resizes it.
    HWND win = CreateWindowExW(WS_EX_LAYERED | WS_EX_WINDOWEDGE, L"ewf_load_test", L"load test", WS_OVERLAPPEDWINDOW,
                               100, 100, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
    Check(win != nullptr, "window: the test window opens");
    if (!win) return 1;
    SetLayeredWindowAttributes(win, 0, 0, LWA_ALPHA);
    ShowWindow(win, SW_SHOWNA);

    HMODULE mod = LoadLibraryA((dir + "\\winmm.dll").c_str());
    Check(mod != nullptr, "load: the fix's winmm.dll loads");
    if (!mod) return 1;

    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    HMODULE real = GetModuleHandleW((std::wstring(sys) + L"\\winmm.dll").c_str());
    Check(real && real != mod, "winmm: the system winmm.dll is loaded next to the fix");
    using TimeFn = DWORD(WINAPI*)();
    auto ourTime = (TimeFn)(void*)GetProcAddress(mod, "timeGetTime");
    auto realTime = real ? (TimeFn)(void*)GetProcAddress(real, "timeGetTime") : nullptr;
    DWORD realNow = realTime ? realTime() : 0, through = ourTime ? ourTime() : 0;
    Check(ourTime && realTime && ourTime != realTime && through - realNow < 1000,
          "winmm: timeGetTime goes through the fix to the system winmm.dll");
    auto ourVersion = (UINT(WINAPI*)())(void*)GetProcAddress(mod, "mmsystemGetVersion");
    auto realVersion = real ? (UINT(WINAPI*)())(void*)GetProcAddress(real, "mmsystemGetVersion") : nullptr;
    Check(ourVersion && realVersion && ourVersion() == realVersion(), "winmm: mmsystemGetVersion returns the system value");

    // Each export is a jmp [rip+x] stub; its slot must hold the system function of the same name,
    // or, for a name the system DLL lacks, code in the fix that is not itself a stub.
    auto nt = (IMAGE_NT_HEADERS*)((uint8_t*)mod + ((IMAGE_DOS_HEADER*)mod)->e_lfanew);
    auto inFix = [&](void* p) { return p >= (void*)mod && p < (void*)((uint8_t*)mod + nt->OptionalHeader.SizeOfImage); };
    std::ifstream names("src\\winmm_exports.txt");
    int count = 0, right = 0;
    for (std::string name; names >> name; count++) {
        auto stub = (const uint8_t*)(void*)GetProcAddress(mod, name.c_str());
        if (!stub || stub[0] != 0xFF || stub[1] != 0x25) continue;
        void* target = *(void* const*)(stub + 6 + *(const int32_t*)(stub + 2));
        void* want = real ? (void*)GetProcAddress(real, name.c_str()) : nullptr;
        auto code = (const uint8_t*)target;
        if (want ? target == want : inFix(target) && !(code[0] == 0xFF && code[1] == 0x25)) right++;
    }
    Check(count > 0 && right == count, "winmm: every export jumps to the system function of the same name");

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const RECT& m = mi.rcMonitor;
    std::string size = " +r_windowWidth " + std::to_string(m.right - m.left) + " +r_windowHeight " +
                       std::to_string(m.bottom - m.top);
    // Tweaks, then the bar and window settings, then the user's extra commands, so those can override the others.
    std::string added = " +com_allowConsole 1 +r_letterBoxMode 0 +r_fullscreen 0" + size + " +test_arg 1";
    Check(GetCommandLineW() == before + std::wstring(added.begin(), added.end()),
          "command line: tweaks, bar and window settings and extra commands follow the original arguments, in order");
    Check(GetCommandLineA() == beforeA + added, "command line: the ANSI copy matches");

    // The fix checks every 500 ms and moves the window from its own thread, so keep this thread's messages moving.
    const LONG frame = WS_CAPTION | WS_THICKFRAME | WS_SYSMENU;
    RECT r{};
    for (DWORD start = GetTickCount(); GetTickCount() - start < 5000;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        GetWindowRect(win, &r);
        if (!(GetWindowLongW(win, GWL_STYLE) & frame) && EqualRect(&r, &m)) break;
        Sleep(20);
    }
    LONG style = GetWindowLongW(win, GWL_STYLE), ex = GetWindowLongW(win, GWL_EXSTYLE);
    Check(!(style & frame) && (style & WS_POPUP) && !(ex & WS_EX_WINDOWEDGE), "borderless: the window loses its frame");
    Check(EqualRect(&r, &m), "borderless: the window covers the primary monitor");

    std::ifstream f(dir + "\\EvilWithinFix.log");
    std::stringstream log;
    log << f.rdbuf();
    std::string text = log.str();
    auto has = [&](const char* line) { return text.find(line) != std::string::npos; };
    Check(text.rfind("EvilWithinFix test - https://github.com/TheBiemGamer/EvilWithinFix\n", 0) == 0,
          "log: starts with the version and the project link");
    Check(has("\nGame: load_test.exe, build ") && has("\nWARN  This game build is not tested"),
          "log: names the game exe and warns that this build is not tested");
    Check(has("\nSystem: Wine ") || has("\nSystem: Windows "), "log: names the system");
    Check(has("\nSettings: EvilWithinFix.ini, changed from default: Ultrawide.Width 3440, Ultrawide.Height 1440, "
              "Camera.CameraSway 0.25, FOV.Scale 1.1\n"),
          "log: lists the settings that differ from the defaults");
    Check(has("] ERROR Ultrawide: game code not found."), "log: a missing patch is an error, with the time");
    Check(has("] Command line: "), "log: shows the command line");
    Check(has("] Borderless: window set to "), "log: the borderless fix reports the window");
    Check(!has("ERROR winmm"), "log: the system winmm.dll loaded");
    Check(has("] WARN EvilWithinFix.asi from an older version is still in the game folder."),
          "log: warns about the asi an older version left behind");

    DestroyWindow(win);
    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    fflush(stdout);
    // The hook thread is still waiting for game code that will never appear.
    ExitProcess(g_failed ? 1 : 0);
}
