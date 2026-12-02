// Loads the built asi outside the game and checks what it does at startup.
//
//   load_test.exe <folder with EvilWithinFix.asi and the test ini>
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

    HMODULE mod = LoadLibraryA((dir + "\\EvilWithinFix.asi").c_str());
    Check(mod != nullptr, "load: the asi loads");
    if (!mod) return 1;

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
    Check(text.rfind("EvilWithinFix test", 0) == 0, "log: starts with the version");
    Check(text.find("ultrawide: aspect constants not found") != std::string::npos,
          "log: the ultrawide patch reports the missing game code");
    Check(text.find("camera: camera sway 0.25, scene shake 1.00, fov scale 1.10") != std::string::npos,
          "log: the camera settings come from the ini");
    Check(text.find("borderless: window") != std::string::npos, "log: the borderless fix reports the window");

    DestroyWindow(win);
    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    fflush(stdout);
    // The hook thread is still waiting for game code that will never appear.
    ExitProcess(g_failed ? 1 : 0);
}
