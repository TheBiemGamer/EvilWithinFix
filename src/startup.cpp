#include "ewf.h"

#include <cstring>

namespace ewf {

bool ApplyFastStartup(const std::vector<Section>& text) {
    if (!cfg.fastStartup) return false;
    uint8_t* logoWait = FindPattern(text, "C7 87 80 50 00 00 05 00 00 00 8B 05 ?? ?? ?? ?? 89 87 C4 50 00 00");
    uint8_t* logoEnd = FindPattern(text, "8B 87 80 50 00 00 83 F8 05 75 7F 89 44 24 68");
    uint8_t* keyWaitTime = FindPattern(text, "C7 87 80 50 00 00 04 00 00 00 8B 05 ?? ?? ?? ?? 89 87 C4 50 00 00");
    uint8_t* keyWait = FindPattern(text, "41 83 FF 13 75 6F 83 F8 04 75 6A C7 44 24 68 05 00 00 00");
    uint8_t* endAnim = FindPattern(text, "C7 83 80 50 00 00 03 00 00 00 8B 05 ?? ?? ?? ?? 89 83 C4 50 00 00");
    uint8_t* profileDialog = FindPattern(text, "48 8B CF E8 ?? ?? ?? ?? C7 47 28 01 00 00 00 48 C7 47 20 00 00 00 00");
    uint8_t* profileWait = FindPattern(text, "48 81 7F 20 80 84 1E 00");
    uint8_t* handler = endAnim ? endAnim - 0x89 : nullptr;
    if (handler && memcmp(handler, "\x40\x57\x48\x81\xEC\x60\x01\x00\x00", 9) != 0) handler = nullptr;
    // The patches depend on each other: without the key press, the logos would wait for a key with no prompt.
    if (!logoWait || !logoEnd || !keyWaitTime || !keyWait || !handler || !profileDialog || !profileWait) {
        Log("ERROR Fast startup: game code not found, so nothing was changed. This game version may not be supported.");
        return false;
    }

    // The logos stay at least loadScreen_BootLegalMS (3 s); 1 s keeps them from flashing on a fast load.
    static const uint8_t oneSecond[6] = {0xB8, 0xE8, 0x03, 0, 0, 0x90};
    WriteMem(logoWait + 10, oneSecond, 6);
    // When the logo time ends, the game sets endLeagal to switch to the warning. Jump past that to the
    // state that waits for loading, so the logos stay up until the menu has loaded.
    static const uint8_t skipWarning[2] = {0xEB, 0x62};
    WriteMem(logoEnd + 11, skipWarning, 2);
    // That state also idles for loadScreen_BootKeyWaitMS (5 s); mov eax, [cvar] becomes mov eax, 0.
    static const uint8_t zeroEax[6] = {0xB8, 0, 0, 0, 0, 0x90};
    WriteMem(keyWaitTime + 10, zeroEax, 6);
    // Once loaded, the screen waits for a key. Send the game's own input handler a key press instead,
    // which starts the end animation into the menu.
    uint8_t press[39] = {
        0xC7, 0x44, 0x24, 0x68, 0x01, 0, 0, 0,  // event type: key
        0xC7, 0x44, 0x24, 0x6C, 0x1C, 0, 0, 0,  // a key the handler does not ignore
        0xC7, 0x44, 0x24, 0x70, 0x01, 0, 0, 0,  // pressed
        0x48, 0x8D, 0x54, 0x24, 0x68,           // lea rdx, [rsp+68h]
        0x48, 0x8B, 0xCF,                       // mov rcx, rdi
        0xE8, 0, 0, 0, 0,                       // call handler
        0xEB, 0x52,                             // jmp to the rest of the update
    };
    int32_t rel = (int32_t)(handler - (keyWait + 11 + 37));
    memcpy(press + 33, &rel, 4);
    WriteMem(keyWait + 11, press, sizeof(press));
    // The profile still loads in the next states; only the dialog that says so is left out.
    static const uint8_t nop5[5] = {0x0F, 0x1F, 0x44, 0x00, 0x00};
    WriteMem(profileDialog + 3, nop5, 5);
    // cmp [rdi+20h], 2000000: a 2 s minimum from the start of profile loading
    static const uint8_t zero[4] = {};
    WriteMem(profileWait + 4, zero, 4);

    Log("Fast startup: logos for at least 1 s, no warning screen, no profile dialog");
    return true;
}

}  // namespace ewf
