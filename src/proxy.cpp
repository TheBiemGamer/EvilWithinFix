#include "ewf.h"

namespace {

const char* const kWinmmNames[] = {
#include "winmm_names.inc"
};

// For exports the real winmm.dll lacks, and for all of them until it has loaded. Most winmm functions return
// an MMRESULT, so this reports MMSYSERR_ERROR; BOOL functions such as PlaySoundA read it as TRUE.
uintptr_t MissingWinmmFunction() { return MMSYSERR_ERROR; }

}  // namespace

// The generated export stubs jump through this table.
extern "C" void* g_winmmProcs[std::size(kWinmmNames)];
void* g_winmmProcs[std::size(kWinmmNames)];

namespace ewf {

std::string LoadRealWinmm(HMODULE self) {
    for (auto& fn : g_winmmProcs) fn = (void*)MissingWinmmFunction;
    wchar_t sys[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    HMODULE real = n && n < MAX_PATH - 11 ? LoadLibraryW((std::wstring(sys) + L"\\winmm.dll").c_str()) : nullptr;
    if (real == self) real = nullptr;
    for (size_t i = 0; i < std::size(kWinmmNames); i++) {
        void* fn = real ? (void*)GetProcAddress(real, kWinmmNames[i]) : nullptr;
        g_winmmProcs[i] = fn ? fn : (void*)MissingWinmmFunction;
    }
    return real ? "" : "ERROR winmm: the system winmm.dll did not load. The game may have no sound.";
}

}  // namespace ewf
