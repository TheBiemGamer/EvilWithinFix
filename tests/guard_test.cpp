// Loads a stand-in for the 1.3.x winmm.dll next to this exe, then the built asi from scripts\, and checks that
// the asi stays off.
//
//   guard_test.exe
//
// Exit status 0 when every check passes.

#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <string>

namespace {

int g_failed, g_checks;
HWND g_box;

void Check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

// A window from another process, such as one left by an earlier run, must not count.
BOOL CALLBACK FindOwnBox(HWND w, LPARAM) {
    DWORD pid = 0;
    wchar_t title[32];
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !GetWindowTextW(w, title, 32) || wcscmp(title, L"EvilWithinFix")) return TRUE;
    g_box = w;
    return FALSE;
}

}  // namespace

int main() {
    char exe[MAX_PATH];
    std::string dir(exe, GetModuleFileNameA(nullptr, exe, MAX_PATH));
    dir.resize(dir.find_last_of('\\'));
    std::wstring before = GetCommandLineW();

    Check(LoadLibraryA((dir + "\\winmm.dll").c_str()) != nullptr, "guard: the stand-in for the old winmm.dll loads");
    Check(LoadLibraryA((dir + "\\scripts\\EvilWithinFix.asi").c_str()) != nullptr,
          "guard: EvilWithinFix.asi loads from scripts\\");

    for (DWORD start = GetTickCount(); !g_box && GetTickCount() - start < 5000; Sleep(50))
        EnumWindows(FindOwnBox, 0);
    Check(g_box != nullptr, "guard: a window tells the player to delete the old winmm.dll");
    Check(GetFileAttributesA((dir + "\\scripts\\EvilWithinFix.log").c_str()) == INVALID_FILE_ATTRIBUTES,
          "guard: the asi leaves the old fix's log alone");
    Check(GetCommandLineW() == before, "guard: the asi does not patch the command line");

    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    fflush(stdout);
    // The message box thread is still open.
    ExitProcess(g_failed ? 1 : 0);
}
