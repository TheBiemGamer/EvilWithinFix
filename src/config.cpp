#include "ewf.h"

#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include <inipp.h>

namespace ewf {

std::wstring g_dir;
Config cfg;

namespace {

FILE* g_log;

using IniSection = inipp::Ini<char>::Section;

std::string IniStr(const IniSection& sec, const char* key) {
    std::string v;
    inipp::get_value(sec, key, v);
    return v;
}
float IniFloat(const IniSection& sec, const char* key, float def) {
    std::string v = IniStr(sec, key);
    return v.empty() ? def : strtof(v.c_str(), nullptr);
}
bool IniBool(const IniSection& sec, const char* key, bool def) {
    std::string v = IniStr(sec, key);
    if (v.empty()) return def;
    return v == "1" || _stricmp(v.c_str(), "true") == 0;
}
// The ANSI code page, as GetPrivateProfileString used before.
std::wstring Widen(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
}

}  // namespace

void OpenLog() {
    if (cfg.log) g_log = _wfopen((g_dir + L"EvilWithinFix.log").c_str(), L"w");
}

void Log(const char* fmt, ...) {
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

void LoadConfig() {
    inipp::Ini<char> ini;
    std::ifstream file(std::filesystem::path(g_dir + L"EvilWithinFix.ini"));
    ini.parse(file);
    ini.strip_trailing_comments();
    auto& s = ini.sections;
    cfg.log = IniBool(s["General"], "Log", true);
    cfg.ultrawide = IniBool(s["Ultrawide"], "Enabled", true);
    cfg.width = (int)IniFloat(s["Ultrawide"], "Width", 0);
    cfg.height = (int)IniFloat(s["Ultrawide"], "Height", 0);
    cfg.removeCutsceneBars = IniBool(s["Ultrawide"], "RemoveCutsceneBars", true);
    cfg.sceneShake = IniFloat(s["Camera"], "SceneShake", 1.0f);
    cfg.cameraSway = IniFloat(s["Camera"], "CameraSway", 0.5f);
    cfg.fovScale = IniFloat(s["FOV"], "Scale", 1.0f);
    cfg.aimSensitivity = IniFloat(s["Mouse"], "AimSensitivity", 0.0f);
    cfg.fixMenuCursor = IniBool(s["Mouse"], "FixMenuCursor", true);
    cfg.borderless = IniBool(s["Display"], "Borderless", true);
    // ini key -> cvar; an empty value leaves the game's own setting alone
    static const std::pair<const char*, const wchar_t*> tweakKeys[] = {
        {"Console", L"com_allowConsole"},     {"SkipIntroVideo", L"com_skipIntroVideo"},
        {"Anisotropy", L"vt_maxAniso"},       {"VSync", L"r_swapInterval"},
        {"SkipGlare", L"r_skipGlare"},        {"MouseSmoothing", L"m_smooth"},
    };
    cfg.tweaks.clear();
    for (auto& [key, cvar] : tweakKeys) {
        std::string v = IniStr(s["Tweaks"], key);
        if (!v.empty()) cfg.tweaks.emplace_back(cvar, Widen(v));
    }
    cfg.extraArgs = Widen(IniStr(s["Console"], "ExtraArgs"));
}

}  // namespace ewf
