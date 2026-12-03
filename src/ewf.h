#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

namespace ewf {

extern std::wstring g_dir;  // the folder of this DLL, with a trailing slash
void OpenLog();
// Log starts each line with the time since OpenLog; LogPlain is for the header.
void Log(const char* fmt, ...);
void LogPlain(const char* fmt, ...);

struct Config {
    bool log = true;
    bool ultrawide = true;
    int width = 0, height = 0;
    bool removeCutsceneBars = true;
    // Live settings: the ini reload thread writes them while game hooks read them.
    std::atomic<float> sceneShake = 1.0f;
    std::atomic<float> cameraSway = 0.5f;
    std::atomic<float> fovScale = 1.0f;
    std::atomic<float> aimSensitivity = 0.0f;
    std::atomic<bool> fixMenuCursor = true;
    bool borderless = true;
    std::vector<std::pair<const wchar_t*, std::wstring>> tweaks;
    std::wstring extraArgs;
};
extern Config cfg;
void LoadConfig();
// Each setting as ini name and value text, in ini order. Live settings apply without a restart.
struct Setting { std::string name, value; bool live; };
std::vector<Setting> Settings(const Config& c);
// "Name value" for each setting that differs, or "Name old -> new" with showOld.
std::string SettingChanges(const std::vector<Setting>& from, const std::vector<Setting>& to, bool showOld);
// Log lines about TEW_Tweaks, which works alongside this fix: whether its dinput8.dll is
// loaded, and whether its FOV settings add to ours. Empty when it is not installed.
std::vector<std::string> TewTweaksReport(const std::wstring& gameDir, const std::wstring& dinput8Path);
// Reloads the ini when its write time differs from last; the first call only records the time.
bool ReloadConfigIfChanged(FILETIME& last);

struct Section { uint8_t* base; size_t size; };
std::vector<Section> ModuleSections(HMODULE mod, const char* name);
uint8_t* FindPattern(const std::vector<Section>& secs, const char* pattern);
void WriteMem(void* dst, const void* src, size_t n);
bool FindHudCtorDtor(HMODULE mod, const std::vector<Section>& text, const char* typeName, uint8_t* sites[2]);
// Accepts a null match, so callers can pass FindPattern's result unchecked.
bool InstallMid(SafetyHookMid& hook, const char* name, uint8_t* match, size_t offset, safetyhook::MidHookFn fn);

// Points the winmm.dll exports at the system winmm.dll; returns a log line, or nothing when all is well.
std::string LoadRealWinmm(HMODULE self);

void ApplyUltrawide(HMODULE game);
bool HookScopeBars(HMODULE game, const std::vector<Section>& text);
void ApplyCommandLine();
DWORD WINAPI BorderlessThread(LPVOID);

// The game build the patterns were made for; on another build the log also shows hook addresses.
constexpr DWORD kTestedBuild = 0x5566C3D1;
extern HMODULE g_game;
extern bool g_testedBuild;
// Names of the hooks that went in, for the log's summary.
extern std::vector<std::string> g_hooked;

// Hooks that run while playing count their calls, so the log can show the game reaches them.
enum HookId { kSceneShake, kCameraSway, kFov, kAimSensitivity, kMenuCursor, kBarSize, kHookIds };
extern std::atomic<long> g_hookRuns[kHookIds];
bool HookSceneShake(const std::vector<Section>& text);
bool HookCameraSway(const std::vector<Section>& text);
bool HookFov(const std::vector<Section>& text);

bool HookAimSensitivity(const std::vector<Section>& text);
bool HookMenuCursor(const std::vector<Section>& text);

}  // namespace ewf
