#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

namespace ewf {

extern std::wstring g_dir;  // the folder of this asi, with a trailing slash
void OpenLog();
void Log(const char* fmt, ...);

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
// Reloads the ini when its write time differs from last; the first call only records the time.
bool ReloadConfigIfChanged(FILETIME& last);

struct Section { uint8_t* base; size_t size; };
std::vector<Section> ModuleSections(HMODULE mod, const char* name);
uint8_t* FindPattern(const std::vector<Section>& secs, const char* pattern);
void WriteMem(void* dst, const void* src, size_t n);
bool FindHudCtorDtor(HMODULE mod, const std::vector<Section>& text, const char* typeName, uint8_t* sites[2]);
// Accepts a null match, so callers can pass FindPattern's result unchecked.
bool InstallMid(SafetyHookMid& hook, const char* name, uint8_t* match, size_t offset, safetyhook::MidHookFn fn);

void ApplyUltrawide(HMODULE game);
bool HookScopeBars(HMODULE game, const std::vector<Section>& text);
void ApplyCommandLine();
DWORD WINAPI BorderlessThread(LPVOID);

// Frame counters, logged to show each hook actually runs.
extern std::atomic<long> g_shakeFrames, g_bobFrames;
bool HookSceneShake(const std::vector<Section>& text);
bool HookCameraSway(const std::vector<Section>& text);
bool HookFov(const std::vector<Section>& text);

// Menu mouse events, and how many the game would have rounded to no movement on an axis.
extern std::atomic<long> g_menuMoves, g_menuMovesLost;
bool HookAimSensitivity(const std::vector<Section>& text);
bool HookMenuCursor(const std::vector<Section>& text);

}  // namespace ewf
