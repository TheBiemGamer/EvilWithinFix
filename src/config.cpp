#include "ewf.h"

#include <algorithm>
#include <cmath>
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
// Text that is not a whole, finite number gives the default, not 0.
float IniFloat(const IniSection& sec, const char* key, float def) {
    std::string v = IniStr(sec, key);
    char* end;
    float f = strtof(v.c_str(), &end);
    return end == v.c_str() || *end || !std::isfinite(f) ? def : f;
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

namespace {

ULONGLONG g_logStart;

void WriteLog(bool timed, const char* fmt, va_list ap) {
    if (!g_log) return;
    if (timed) {
        ULONGLONG ms = GetTickCount64() - g_logStart;
        fprintf(g_log, "[%02llu:%02llu.%02llu] ", ms / 60000, ms / 1000 % 60, ms / 10 % 100);
    }
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    fflush(g_log);
}

}  // namespace

void OpenLog() {
    g_logStart = GetTickCount64();
    if (cfg.log) g_log = _wfopen((g_dir + L"EvilWithinFix.log").c_str(), L"w");
}

void Log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    WriteLog(true, fmt, ap);
    va_end(ap);
}

void LogPlain(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    WriteLog(false, fmt, ap);
    va_end(ap);
}

void LoadConfig() {
    inipp::Ini<char> ini;
    std::ifstream file(std::filesystem::path(g_dir + L"EvilWithinFix.ini"));
    ini.parse(file);
    ini.strip_trailing_comments();
    auto& s = ini.sections;
    cfg.log = IniBool(s["General"], "Log", true);
    cfg.ultrawide = IniBool(s["Ultrawide"], "Enabled", true);
    cfg.width = std::max(0, (int)IniFloat(s["Ultrawide"], "Width", 0));
    cfg.height = std::max(0, (int)IniFloat(s["Ultrawide"], "Height", 0));
    cfg.removeCutsceneBars = IniBool(s["Ultrawide"], "RemoveCutsceneBars", true);
    cfg.sceneShake = std::max(0.0f, IniFloat(s["Camera"], "SceneShake", 1.0f));
    cfg.cameraSway = std::max(0.0f, IniFloat(s["Camera"], "CameraSway", 0.5f));
    float fov = IniFloat(s["FOV"], "Scale", 1.0f);
    cfg.fovScale = fov > 0.0f ? fov : 1.0f;
    cfg.aimSensitivity = std::max(0.0f, IniFloat(s["Mouse"], "AimSensitivity", 0.0f));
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

bool ReloadConfigIfChanged(FILETIME& last) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW((g_dir + L"EvilWithinFix.ini").c_str(), GetFileExInfoStandard, &fa)) return false;
    if (CompareFileTime(&fa.ftLastWriteTime, &last) == 0) return false;
    bool first = last.dwLowDateTime == 0 && last.dwHighDateTime == 0;
    last = fa.ftLastWriteTime;
    if (first) return false;
    LoadConfig();
    return true;
}

std::vector<Setting> Settings(const Config& c) {
    auto num = [](double v) {
        char b[32];
        snprintf(b, sizeof(b), "%g", v);
        return std::string(b);
    };
    return {
        {"General.Log", num(c.log), false},
        {"Display.Borderless", num(c.borderless), false},
        {"Ultrawide.Enabled", num(c.ultrawide), false},
        {"Ultrawide.Width", num(c.width), false},
        {"Ultrawide.Height", num(c.height), false},
        {"Ultrawide.RemoveCutsceneBars", num(c.removeCutsceneBars), false},
        {"Camera.CameraSway", num(c.cameraSway), true},
        {"Camera.SceneShake", num(c.sceneShake), true},
        {"FOV.Scale", num(c.fovScale), true},
        {"Mouse.AimSensitivity", num(c.aimSensitivity), true},
        {"Mouse.FixMenuCursor", num(c.fixMenuCursor), true},
    };
}

std::string SettingChanges(const std::vector<Setting>& from, const std::vector<Setting>& to, bool showOld) {
    std::string out;
    for (size_t i = 0; i < from.size() && i < to.size(); i++) {
        if (from[i].value == to[i].value) continue;
        if (!out.empty()) out += ", ";
        out += to[i].name + (" " + (showOld ? from[i].value + " -> " : "")) + to[i].value;
        if (showOld && !to[i].live) out += " (after a restart)";
    }
    return out;
}

std::vector<std::string> TewTweaksReport(const std::wstring& gameDir, const std::wstring& dinput8Path) {
    std::ifstream file(std::filesystem::path(gameDir + L"TEW_Tweaks.ini"));
    if (!file) return {};
    std::wstring dinput8Dir = dinput8Path.substr(0, dinput8Path.find_last_of(L"\\/") + 1);
    if (dinput8Path.empty() || _wcsicmp(dinput8Dir.c_str(), gameDir.c_str()) != 0)
        return {"WARN TEW_Tweaks: TEW_Tweaks.ini is in the game folder, but its dinput8.dll is not loaded. "
                "On Linux and Steam Deck, add dinput8=n,b to WINEDLLOVERRIDES."};
    std::vector<std::string> out = {"TEW_Tweaks: loaded"};
    inipp::Ini<char> ini;
    ini.parse(file);
    ini.strip_trailing_comments();
    // TEW_Tweaks turns a setting off with 0; a missing line means its default, which is on.
    std::string active;
    for (auto [key, def] : {std::pair{"fov", "78"}, std::pair{"aim_fov", "68"}}) {
        std::string v = IniStr(ini.sections["fov"], key);
        if (v == "0") continue;
        active += (active.empty() ? "" : ", ") + std::string(key) + " " + (v.empty() ? std::string(def) : v);
    }
    if (!active.empty() && cfg.fovScale != 1.0f) {
        char scale[16];
        snprintf(scale, sizeof(scale), "%g", cfg.fovScale.load());
        out.push_back("WARN TEW_Tweaks also changes the field of view (" + active + "). With FOV.Scale " + scale +
                      " the two multiply.");
    }
    return out;
}

}  // namespace ewf
