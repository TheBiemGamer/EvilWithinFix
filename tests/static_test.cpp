// Imports winmm.dll at startup, as the game does, with the built fix next to this exe.
//
//   static_test.exe
//
// The loader runs the fix's DllMain before main, under the loader lock. Exit status 0 when every check passes.

#include <windows.h>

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
    // Called through the import table, so this goes through the fix's stub.
    DWORD through = timeGetTime();

    // By address, because the fix and the system DLL both have the name winmm.dll.
    HMODULE ours = nullptr;
    BOOL found = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)(void*)&timeGetTime, &ours);
    Check(found && _wcsicmp(ModulePath(ours).c_str(), (dir + L"winmm.dll").c_str()) == 0,
          "static: the exe's winmm import resolves to the fix next to it");
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    HMODULE real = GetModuleHandleW((std::wstring(sys) + L"\\winmm.dll").c_str());
    Check(real && real != ours, "static: the system winmm.dll is loaded next to the fix");
    auto realTime = real ? (DWORD(WINAPI*)())(void*)GetProcAddress(real, "timeGetTime") : nullptr;
    Check(realTime && realTime() - through < 1000, "static: timeGetTime returns the system time");

    std::ifstream f((dir + L"EvilWithinFix.log").c_str());
    std::stringstream log;
    log << f.rdbuf();
    std::string text = log.str();
    Check(text.rfind("EvilWithinFix test - ", 0) == 0, "static: the fix wrote its log during startup");
    Check(text.find("ERROR winmm") == std::string::npos, "static: the log reports no winmm error");

    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    fflush(stdout);
    // The hook thread is still waiting for game code that will never appear.
    ExitProcess(g_failed ? 1 : 0);
}
