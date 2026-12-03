// Imports dinput8.dll at startup, as the game does, with Ultimate ASI Loader and the built asi next to this exe.
//
//   static_test.exe
//
// The loader loads the asi the way it does in the game. Exit status 0 when every check passes.

#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>

#include <cstdio>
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

std::wstring ModulePath(HMODULE mod) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(mod, buf, MAX_PATH);
    return std::wstring(buf, n);
}

}  // namespace

int main() {
    std::wstring exe = ModulePath(nullptr);
    std::wstring dir = exe.substr(0, exe.find_last_of(L'\\') + 1);
    IDirectInput8W* input = nullptr;
    Check(SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                       reinterpret_cast<void**>(&input), nullptr)),
          "static: the ASI loader passes DirectInput8Create on to the system dinput8.dll");
    if (input) input->Release();

    HMODULE loader = GetModuleHandleW((dir + L"dinput8.dll").c_str());
    Check(loader != nullptr, "static: the exe's dinput8 import loads the ASI loader next to it");
    HMODULE fix = GetModuleHandleW((dir + L"EvilWithinFix.asi").c_str());
    Check(fix != nullptr, "static: the ASI loader loads EvilWithinFix.asi");

    std::ifstream f((dir + L"EvilWithinFix.log").c_str());
    std::stringstream log;
    log << f.rdbuf();
    std::string text = log.str();
    Check(text.rfind("EvilWithinFix test - ", 0) == 0, "static: the fix wrote its log during startup");
    Check(text.find("] Command line: ") != std::string::npos, "static: the fix ran its startup code");

    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    fflush(stdout);
    // The hook thread is still waiting for game code that will never appear.
    ExitProcess(g_failed ? 1 : 0);
}
