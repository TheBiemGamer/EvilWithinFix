// Tests for the mod's logic, and with --game for its patterns against a copy of the game.
//
//   mod_test.exe [--game EvilWithin.exe.unpacked.exe]
//
// The game exe must have its code decrypted (Steamless). Exit status 0 when every check passes.

// The sources are included so the tests can reach their file-local functions. dllmain.cpp stays out.
#include "../src/camera.cpp"
#include "../src/config.cpp"
#include "../src/display.cpp"
#include "../src/input.cpp"
#include "../src/memory.cpp"
#include "../src/startup.cpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

using namespace ewf;

namespace {

int g_failed, g_checks;

void Check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

bool Near(float a, float b, float eps = 0.001f) { return a - b < eps && b - a < eps; }

std::wstring TempDir(const wchar_t* name) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + name + L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

void WriteIni(const std::wstring& dir, const char* text) {
    std::ofstream(std::filesystem::path(dir + L"EvilWithinFix.ini"), std::ios::binary) << text;
}

void TestConfig() {
    g_dir = TempDir(L"ewf_mod_test");
    DeleteFileW((g_dir + L"EvilWithinFix.ini").c_str());
    LoadConfig();
    Check(cfg.log && cfg.ultrawide && cfg.removeCutsceneBars && cfg.borderless && cfg.fixMenuCursor,
          "config: a missing ini turns the default features on");
    Check(cfg.cameraSway == 0.5f && cfg.sceneShake == 1.0f && cfg.fovScale == 1.0f && cfg.aimSensitivity == 0.0f,
          "config: a missing ini gives the default camera and mouse values");
    Check(cfg.tweaks.empty() && cfg.extraArgs.empty(), "config: a missing ini adds no console commands");
    Check(!cfg.fastStartup, "config: a missing ini leaves fast startup off");

    WriteIni(g_dir,
             "[General]\nLog=0\n[Ultrawide]\nWidth=3440\nHeight=1440\nRemoveCutsceneBars=false\n"
             "[Camera]\nCameraSway=0\n[FOV]\nScale=1.2\n[Mouse]\nFixMenuCursor=TRUE\n"
             "[Tweaks]\nFastStartup=1\nConsole=1 ; on\nVSync=\n[Console]\nExtraArgs=+r_lensflare 0\n");
    LoadConfig();
    Check(!cfg.log && cfg.width == 3440 && cfg.height == 1440 && !cfg.removeCutsceneBars,
          "config: reads numbers and false");
    Check(Near(cfg.fovScale, 1.2f) && cfg.fixMenuCursor, "config: reads floats and TRUE in any case");
    Check(cfg.tweaks.size() == 1 && cfg.tweaks[0].second == L"1" &&
              std::wstring(cfg.tweaks[0].first) == L"com_allowConsole",
          "config: an empty tweak keeps the game's setting, and a comment after a value is ignored");
    Check(cfg.extraArgs == L"+r_lensflare 0", "config: reads the extra console commands");
    Check(cfg.fastStartup, "config: reads fast startup, which is not a console command");

    WriteIni(g_dir,
             "[Ultrawide]\nWidth=wide\nHeight=-5\n[Camera]\nCameraSway=-1\nSceneShake=abc\n"
             "[FOV]\nScale=0\n[Mouse]\nAimSensitivity=nan\n");
    LoadConfig();
    Check(cfg.width == 0 && cfg.height == 0, "config: a resolution that is not a positive number means the monitor's");
    Check(cfg.cameraSway == 0.0f, "config: a negative value counts as 0");
    Check(cfg.sceneShake == 1.0f && cfg.aimSensitivity == 0.0f, "config: text that is not a number gives the default");
    Check(cfg.fovScale == 1.0f, "config: an FOV scale of 0 gives the default");
    WriteIni(g_dir, "[FOV]\nScale=inf\n[Camera]\nCameraSway=1.5x\n");
    LoadConfig();
    Check(cfg.fovScale == 1.0f && cfg.cameraSway == 0.5f, "config: infinity and a number with text after it give the default");
    DeleteFileW((g_dir + L"EvilWithinFix.ini").c_str());
    LoadConfig();
}

// Moves the ini's write time past last, as file times can be too coarse to see two quick writes.
void TouchLater(const std::wstring& file, FILETIME last) {
    HANDLE h = CreateFileW(file.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    ULARGE_INTEGER t{{last.dwLowDateTime, last.dwHighDateTime}};
    t.QuadPart += 10'000'000;
    FILETIME later{t.LowPart, t.HighPart};
    SetFileTime(h, nullptr, nullptr, &later);
    CloseHandle(h);
}

void TestReload() {
    g_dir = TempDir(L"ewf_mod_test");
    std::wstring ini = g_dir + L"EvilWithinFix.ini";
    DeleteFileW(ini.c_str());
    FILETIME last{};
    Check(!ReloadConfigIfChanged(last), "reload: nothing happens without an ini");
    WriteIni(g_dir, "[Camera]\nCameraSway=0.25\n");
    LoadConfig();
    Check(!ReloadConfigIfChanged(last) && cfg.cameraSway == 0.25f, "reload: the first check only notes the file time");
    WriteIni(g_dir, "[Camera]\nCameraSway=0.75\n");
    TouchLater(ini, last);
    Check(ReloadConfigIfChanged(last) && cfg.cameraSway == 0.75f, "reload: a changed ini is read again");
    Check(!ReloadConfigIfChanged(last), "reload: an unchanged ini is not read again");
    DeleteFileW(ini.c_str());
    LoadConfig();
}

void TestSettingChanges() {
    Config def;
    Check(SettingChanges(Settings(def), Settings(def), false).empty(), "settings: the defaults list no changes");
    auto before = Settings(def);
    def.cameraSway = 0.25f;
    def.borderless = false;
    Check(SettingChanges(before, Settings(def), false) == "Display.Borderless 0, Camera.CameraSway 0.25",
          "settings: lists the changed settings with their values");
    Check(SettingChanges(before, Settings(def), true) ==
              "Display.Borderless 1 -> 0 (after a restart), Camera.CameraSway 0.5 -> 0.25",
          "settings: a reload shows old and new values, and which need a restart");
}

void TestTewTweaks() {
    std::wstring dir = TempDir(L"ewf_mod_test");
    std::wstring ini = dir + L"TEW_Tweaks.ini";
    DeleteFileW(ini.c_str());
    Check(TewTweaksReport(dir, true).empty(), "tew tweaks: nothing without TEW_Tweaks.ini");
    std::ofstream(std::filesystem::path(ini)) << "[fov]\nfov=0\naim_fov=0 ; off\n";
    auto r = TewTweaksReport(dir, false);
    Check(r.size() == 1 && r[0].starts_with("WARN TEW_Tweaks: TEW_Tweaks.ini is in the game folder, but"),
          "tew tweaks: warns when TEW_Tweaks.asi is not loaded");
    cfg.fovScale = 1.2f;
    r = TewTweaksReport(dir, true);
    Check(r == std::vector<std::string>{"TEW_Tweaks: loaded"}, "tew tweaks: loaded, and fov=0 is off");
    std::ofstream(std::filesystem::path(ini)) << "[fov]\naim_fov=90\n";
    r = TewTweaksReport(dir, true);
    Check(r.size() == 2 && r[1] == "WARN TEW_Tweaks also changes the field of view (fov 78, aim_fov 90). "
                                   "With FOV.Scale 1.2 the two multiply.",
          "tew tweaks: a missing fov line is its default, and a second FOV setting gets a warning");
    cfg.fovScale = 1.0f;
    Check(TewTweaksReport(dir, true).size() == 1, "tew tweaks: no FOV warning with FOV.Scale 1");
    DeleteFileW(ini.c_str());
}

void TestFindPattern() {
    uint8_t a[] = {0x10, 0x20, 0x30, 0x40}, b[] = {0x55, 0x66, 0x77, 0x88};
    std::vector<Section> secs = {{a, sizeof a}, {b, sizeof b}};
    Check(FindPattern(secs, "20 30") == a + 1, "pattern: finds bytes");
    Check(FindPattern(secs, "66 ?? 88") == b + 1, "pattern: ?? matches any byte, in a later section");
    Check(FindPattern(secs, "40 55") == nullptr, "pattern: does not match across sections");
    Check(FindPattern(secs, "99") == nullptr, "pattern: returns null when not found");
    SafetyHookMid hook;
    Check(!InstallMid(hook, "test", nullptr, 0, [](SafetyHookContext&) {}), "hook: a missing match installs nothing");
}

}  // namespace

// Hook targets with known bytes. Each doubles xmm0 twice (x4); RipResume skips both doublings.
extern "C" float DoubleTwice(float);
extern "C" float DoubleTwiceSkip(float);
extern "C" char RipResume[];
asm(R"(
    .text
    .globl DoubleTwice
DoubleTwice:
    addss %xmm0, %xmm0
    nop; nop; nop; nop; nop; nop; nop; nop
    addss %xmm0, %xmm0
    ret
    .globl DoubleTwiceSkip
DoubleTwiceSkip:
    addss %xmm0, %xmm0
    nop; nop; nop; nop; nop; nop; nop; nop
    addss %xmm0, %xmm0
    .globl RipResume
RipResume:
    ret
)");

namespace {

void TestLiveHooks() {
    // Called through volatile pointers so the compiler cannot work out the result itself.
    float (*volatile doubleTwice)(float) = DoubleTwice;
    float (*volatile doubleTwiceSkip)(float) = DoubleTwiceSkip;
    SafetyHookMid hook;
    Check(InstallMid(hook, "test", (uint8_t*)DoubleTwice, 4,
                     [](SafetyHookContext& c) { c.xmm0.f32[0] += 1.0f; }) &&
              doubleTwice(1.0f) == 6.0f,
          "hook: a real mid hook runs its callback, and register changes reach the code after it");
    hook = {};
    Check(doubleTwice(1.0f) == 4.0f, "hook: removing it restores the original code");
    g_menuResume = (uintptr_t)RipResume;
    SafetyHookMid skip;
    Check(InstallMid(skip, "test", (uint8_t*)DoubleTwiceSkip, 0,
                     [](SafetyHookContext& c) { c.rip = g_menuResume; }) &&
              doubleTwiceSkip(1.0f) == 1.0f,
          "hook: a callback that sets rip makes the code continue there, as the menu cursor fix needs");
}

void TestFov() {
    cfg.fovScale = 1.0f;
    Check(ScaleFov(65.0f) == 65.0f, "fov: scale 1 leaves the angle");
    cfg.fovScale = 1.2f;
    Check(Near(ScaleFov(90.0f), 100.389f, 0.01f), "fov: scale 1.2 widens 90 to about 100.4 degrees");
    Check(ScaleFov(20.0f) > 20.0f && ScaleFov(20.0f) < 24.0f, "fov: a narrow scope view widens in proportion");
    Check(ScaleFov(179.5f) == 179.5f && ScaleFov(0.0f) == 0.0f, "fov: angles out of range stay as they are");
    cfg.fovScale = 10.0f;
    Check(ScaleFov(175.0f) == 179.0f, "fov: a result past 179 degrees is held at 179");
    cfg.fovScale = 1.0f;
}

void TestSceneShake() {
    alignas(16) uint8_t view[0x400] = {};
    float* f = (float*)(view + 0x2fc);
    cfg.sceneShake = 0.5f;
    *f = 2.0f;
    ScaleSceneShake(view);
    Check(*f == 1.0f, "scene shake: halves the game's value");
    ScaleSceneShake(view);
    Check(*f == 1.0f, "scene shake: a value the game did not rewrite is not halved again");
    *f = 4.0f;
    ScaleSceneShake(view);
    Check(*f == 2.0f, "scene shake: a new game value is scaled");
    cfg.sceneShake = 1.0f;
}

void TestCameraCallbacks() {
    SafetyHookContext c{};
    cfg.cameraSway = 0.5f;
    c.xmm6.f32[0] = 0.8f;
    ScaleCameraSway(c);
    Check(c.xmm6.f32[0] == 0.4f, "camera sway: scales the sway weight");
    cfg.cameraSway = 0.5f;
    cfg.fovScale = 1.2f;
    c.xmm1.f32[0] = 90.0f;
    c.xmm2.f32[0] = 60.0f;
    ScaleViewFov(c);
    Check(c.xmm1.f32[0] == ScaleFov(90.0f) && c.xmm2.f32[0] == ScaleFov(60.0f), "fov: scales both the x and y angle");
    cfg.fovScale = 1.0f;
}

void TestAimMouse() {
    alignas(16) uint8_t input[0x700] = {};
    *(float*)(input + 0x604) = 0.35f;
    SafetyHookContext c{};
    c.rbx = (uintptr_t)input;
    cfg.aimSensitivity = 0.0f;
    c.xmm0.f32[0] = 2.0f;
    ScaleAimMouse(c);
    Check(c.xmm0.f32[0] == 2.0f, "aim: 0 keeps the game's aim sensitivity");
    cfg.aimSensitivity = 1.0f;
    ScaleAimMouse(c);
    Check(Near(c.xmm0.f32[0], 2.0f / 0.35f), "aim: 1 cancels the game's 0.35 while aiming");
    *(float*)(input + 0x604) = 0.07f;
    c.xmm0.f32[0] = 2.0f;
    ScaleAimMouse(c);
    Check(Near(c.xmm0.f32[0], 2.0f / 0.35f), "aim: zoomed views keep their ratio to the normal aim scale");
    *(float*)(input + 0x604) = 1.0f;
    c.xmm0.f32[0] = 2.0f;
    ScaleAimMouse(c);
    Check(c.xmm0.f32[0] == 2.0f, "aim: no change while not aiming");
    cfg.aimSensitivity = 0.0f;
}

void TestMenuMouse() {
    alignas(16) uint8_t menu[0x40] = {}, stack[0x80] = {};
    *(float*)(menu + 0x30) = 1.0f;
    SafetyHookContext c{};
    c.rax = (uintptr_t)menu;
    c.rsp = (uintptr_t)stack;
    c.xmm2.f32[0] = 0.4f;
    int* d = (int*)(stack + 0x64);
    g_menuResume = 0x1234;
    cfg.fixMenuCursor = true;
    int moved = 0;
    for (int i = 0; i < 5; i++) {
        d[0] = 1, d[1] = 0, c.rip = 0;
        CarryMenuMouse(c);
        moved += d[0];
    }
    Check(moved == 2, "menu: five moves of 0.4 pixel add up to 2 pixels");
    Check(c.rip == 0x1234, "menu: resumes after the game's own conversion");
    cfg.fixMenuCursor = false;
    d[0] = 1, d[1] = 1, c.rip = 0;
    CarryMenuMouse(c);
    Check(d[0] == 1 && d[1] == 1 && c.rip == 0, "menu: with the fix off the game converts the move");
    cfg.fixMenuCursor = true;
}

void TestScopeBars() {
    g_barScale = 0.28889f;
    SafetyHookContext c{};
    c.rax = 1440;
    c.xmm1.f32[0] = 0.0f;
    ResizeBars(c);
    Check(c.xmm1.f32[0] == 0.0f, "bars: stay removed without a scope or binoculars");

    BinocularDestroyed(c);
    Check(g_binocularHuds == 0, "bars: a binocular HUD made before the hooks does not count below 0");
    BinocularCreated(c);
    ResizeBars(c);
    Check(Near(c.xmm1.f32[0], 1440 * 0.28889f * 0.5f, 0.01f), "bars: back while the binoculars are open");
    BinocularDestroyed(c);
    c.xmm1.f32[0] = 0.0f;
    ResizeBars(c);
    Check(g_binocularHuds == 0 && c.xmm1.f32[0] == 0.0f, "bars: removed again when the binoculars close");

    alignas(16) uint8_t scope[0x80] = {}, other[0x80] = {};
    scope[0x40] = 0xe1;
    c.rbx = (uintptr_t)scope;
    ScopeCreated(c);
    Check(!BarsNeeded(), "bars: not while the scope HUD exists but is hidden");
    scope[0x40] = 0xe3;
    Check(BarsNeeded(), "bars: back while the scope is shown");
    c.rcx = (uintptr_t)other;
    ScopeDestroyed(c);
    Check(BarsNeeded(), "bars: another HUD's destructor leaves the scope alone");
    c.rcx = (uintptr_t)scope;
    ScopeDestroyed(c);
    Check(!BarsNeeded(), "bars: removed when the scope HUD is destroyed");
}

// Maps the exe's sections at their RVAs, as the loader would, without running it.
HMODULE MapGame(const char* path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (file.size() < sizeof(IMAGE_DOS_HEADER)) return nullptr;
    auto dos = (IMAGE_DOS_HEADER*)file.data();
    auto nt = (IMAGE_NT_HEADERS*)(file.data() + dos->e_lfanew);
    auto image = (uint8_t*)VirtualAlloc(nullptr, nt->OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT,
                                        PAGE_EXECUTE_READWRITE);
    if (!image) return nullptr;
    memcpy(image, file.data(), nt->OptionalHeader.SizeOfHeaders);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        DWORD n = std::min(sec->SizeOfRawData, sec->Misc.VirtualSize);
        memcpy(image + sec->VirtualAddress, file.data() + sec->PointerToRawData, n);
    }
    // Absolute pointers (such as a vtable's pointer to its RTTI) must point into this copy.
    auto& relocDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    uint64_t delta = (uint64_t)image - nt->OptionalHeader.ImageBase;
    for (DWORD at = 0; at < relocDir.Size;) {
        auto block = (IMAGE_BASE_RELOCATION*)(image + relocDir.VirtualAddress + at);
        if (block->SizeOfBlock < sizeof(*block)) break;
        auto entries = (WORD*)(block + 1);
        for (DWORD i = 0; i < (block->SizeOfBlock - sizeof(*block)) / 2; i++)
            if (entries[i] >> 12 == IMAGE_REL_BASED_DIR64)
                *(uint64_t*)(image + block->VirtualAddress + (entries[i] & 0xfff)) += delta;
        at += block->SizeOfBlock;
    }
    // Steamless leaves bytes of an older name behind (.data becomes .dataa), so restore the game's names.
    static const char* names[] = {".text", ".rdata", ".data", ".pdata", ".tls", ".mydata", ".rsrc", ".reloc"};
    auto mapped = IMAGE_FIRST_SECTION((IMAGE_NT_HEADERS*)(image + dos->e_lfanew));
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, mapped++) {
        const char* best = nullptr;
        for (const char* name : names)
            if (!strncmp((char*)mapped->Name, name, strlen(name)) && (!best || strlen(name) > strlen(best))) best = name;
        if (best) strncpy((char*)mapped->Name, best, 8);
    }
    return (HMODULE)image;
}

void CheckHookAt(const SafetyHookMid& hook, HMODULE game, uintptr_t rva, const char* what,
                 safetyhook::MidHookFn fn = nullptr) {
    Check(hook && hook.target_address() - (uintptr_t)game == rva && (!fn || hook.destination() == fn), what);
}

void TestGame(const char* path) {
    // The hooks log why they fail; keep that log next to the test's other files.
    g_dir = TempDir(L"ewf_mod_test");
    cfg.log = true;
    OpenLog();
    HMODULE game = MapGame(path);
    Check(game != nullptr, "game: the exe maps");
    if (!game) return;
    auto text = ModuleSections(game, ".text");
    g_game = game;
    g_hooked.clear();
    auto nt = (IMAGE_NT_HEADERS*)((uint8_t*)game + ((IMAGE_DOS_HEADER*)game)->e_lfanew);
    g_testedBuild = nt->FileHeader.TimeDateStamp == kTestedBuild;
    Check(g_testedBuild, "game: the exe is the tested build");

    cfg.width = 3440, cfg.height = 1440;
    g_barScale = 0.0f;
    ApplyUltrawide(game);
    auto consts = (uint8_t*)game + 0x14da598;
    Check(Near(*(float*)(consts + 8), 3440.0f / 1440.0f), "game: the 16:9 constant becomes 3440/1440");
    Check(*(float*)consts == 0.0f && Near(g_barScale, 0.28889f), "game: the bar size is saved, then zeroed");

    Check(HookSceneShake(text), "game: scene shake hooks");
    CheckHookAt(g_shakeHook, game, 0x826a90, "game: scene shake at its known address", ShakeView);
    Check(HookCameraSway(text), "game: camera sway hooks");
    CheckHookAt(g_bobHook, game, 0x82640a, "game: camera sway at its known address", ScaleCameraSway);
    Check(HookFov(text), "game: fov hooks");
    CheckHookAt(g_fovHook, game, 0x2871da, "game: fov at its known address", ScaleViewFov);
    Check(HookAimSensitivity(text), "game: aim sensitivity hooks");
    CheckHookAt(g_mouseHook, game, 0x8f224, "game: aim sensitivity at its known address", ScaleAimMouse);
    Check(HookMenuCursor(text), "game: menu cursor hooks");
    CheckHookAt(g_menuMouseHook, game, 0x3dbc4, "game: menu cursor at its known address", CarryMenuMouse);
    Check(g_menuResume - (uintptr_t)game == 0x3dbc4 + 55, "game: menu cursor resumes past the y conversion");
    Check(HookScopeBars(game, text), "game: scope bars hook");
    CheckHookAt(g_barSizeHook, game, 0x277ae5, "game: bar size at its known address", ResizeBars);
    CheckHookAt(g_binocularHook, game, 0x11d806c, "game: binocular HUD constructor", BinocularCreated);
    CheckHookAt(g_binocularEndHook, game, 0x11d80cd, "game: binocular HUD destructor", BinocularDestroyed);
    CheckHookAt(g_sightingHook, game, 0x982b21, "game: scope HUD constructor", ScopeCreated);
    CheckHookAt(g_sightingEndHook, game, 0x982e0b, "game: scope HUD destructor", ScopeDestroyed);
    Check(g_hooked.size() == 10, "game: all 10 hooks are listed for the log");

    auto base = (uint8_t*)game;
    static const uint32_t spots[][2] = {{0x40db4, 6}, {0x414de, 2}, {0x4154c, 6}, {0x41568, 39}, {0xaca5fc, 5}, {0xaca497, 4}};
    std::vector<std::vector<uint8_t>> original;
    for (auto& [rva, n] : spots) original.emplace_back(base + rva, base + rva + n);
    auto unchanged = [&] {
        for (size_t i = 0; i < std::size(spots); i++)
            if (memcmp(base + spots[i][0], original[i].data(), spots[i][1])) return false;
        return true;
    };
    cfg.fastStartup = false;
    Check(!ApplyFastStartup(text) && unchanged(), "game: fast startup off leaves the code alone");
    cfg.fastStartup = true;
    // The start of .text has the logo screen code but not the profile code, so nothing may be written.
    std::vector<Section> prefix = {{text[0].base, 0x50000 - (size_t)(text[0].base - base)}};
    Check(!ApplyFastStartup(prefix) && unchanged(), "game: fast startup writes nothing when some code is missing");
    Check(ApplyFastStartup(text), "game: fast startup finds all its spots");
    Check(!memcmp(base + 0x40db4, "\xB8\xE8\x03\0\0\x90", 6), "game: the logo screen stays at least 1 s");
    Check(!memcmp(base + 0x414de, "\xEB\x62", 2), "game: the logo screen skips the warning");
    Check(!memcmp(base + 0x4154c, "\xB8\0\0\0\0\x90", 6), "game: the 5 s wait after the logos becomes 0");
    Check(!memcmp(base + 0x41568,
                  "\xC7\x44\x24\x68\x01\0\0\0\xC7\x44\x24\x6C\x1C\0\0\0\xC7\x44\x24\x70\x01\0\0\0"
                  "\x48\x8D\x54\x24\x68\x48\x8B\xCF\xE8", 33) &&
              base + 0x4158d + *(int32_t*)(base + 0x41589) == base + 0x3fce0 &&
              base[0x4158d] == 0xEB && base + 0x4158f + (int8_t)base[0x4158e] == base + 0x415e1,
          "game: once loaded, a key press goes to the input handler, then the update goes on");
    Check(!memcmp(base + 0xaca5fc, "\x0F\x1F\x44\x00\x00", 5), "game: the profile dialog is not opened");
    Check(*(uint32_t*)(base + 0xaca497) == 0, "game: the 2 s profile wait becomes 0");
}

}  // namespace

int main(int argc, char** argv) {
    TestConfig();
    TestReload();
    TestSettingChanges();
    TestTewTweaks();
    TestFindPattern();
    TestLiveHooks();
    TestFov();
    TestCameraCallbacks();
    TestSceneShake();
    TestAimMouse();
    TestMenuMouse();
    TestScopeBars();
    const char* game = argc == 3 && !strcmp(argv[1], "--game") ? argv[2] : nullptr;
    if (game) TestGame(game);
    else printf("skip  game: no --game exe given\n");
    printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    return g_failed ? 1 : 0;
}
