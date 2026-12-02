#include "ewf.h"

#include <cstdio>

namespace ewf {

std::vector<Section> ModuleSections(HMODULE mod, const char* name) {
    std::vector<Section> out;
    auto dos = (IMAGE_DOS_HEADER*)mod;
    auto nt = (IMAGE_NT_HEADERS*)((uint8_t*)mod + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
        if (!name || strncmp((const char*)sec->Name, name, 8) == 0)
            out.push_back({(uint8_t*)mod + sec->VirtualAddress, sec->Misc.VirtualSize});
    return out;
}

// Pattern: hex bytes separated by spaces, "??" for a wildcard.
uint8_t* FindPattern(const std::vector<Section>& secs, const char* pattern) {
    std::vector<int> pat;
    for (const char* p = pattern; *p;) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { pat.push_back(-1); p += (p[1] == '?') ? 2 : 1; continue; }
        pat.push_back((int)strtoul(std::string(p, 2).c_str(), nullptr, 16));
        p += 2;
    }
    for (auto& s : secs) {
        for (size_t i = 0; i + pat.size() <= s.size; i++) {
            size_t j = 0;
            while (j < pat.size() && (pat[j] < 0 || s.base[i + j] == pat[j])) j++;
            if (j == pat.size()) return s.base + i;
        }
    }
    return nullptr;
}

void WriteMem(void* dst, const void* src, size_t n) {
    DWORD old;
    VirtualProtect(dst, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(dst, src, n);
    VirtualProtect(dst, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), dst, n);
}

bool InstallMid(SafetyHookMid& hook, const char* name, uint8_t* match, size_t offset, safetyhook::MidHookFn fn) {
    if (!match) { Log("%s: code not found", name); return false; }
    uint8_t* at = match + offset;
    hook = safetyhook::create_mid(at, fn);
    if (!hook) { Log("%s: hook failed at %p", name, at); return false; }
    Log("%s: hooked at %p", name, at);
    return true;
}

namespace {

// Finds a class vtable through its MSVC RTTI type name, e.g. ".?AVidFoo@@".
uint8_t* FindVtable(const char* typeName) {
    HMODULE mod = GetModuleHandleW(nullptr);
    std::string pattern;
    char hex[4];
    for (const char* c = typeName; *c; c++) { snprintf(hex, sizeof(hex), "%02X ", (uint8_t)*c); pattern += hex; }
    pattern += "00";
    uint8_t* name = FindPattern(ModuleSections(mod, ".data"), pattern.c_str());
    if (!name) return nullptr;
    uint32_t typeRva = (uint32_t)(name - 0x10 - (uint8_t*)mod);
    uint8_t* col = nullptr;
    auto rdata = ModuleSections(mod, ".rdata");
    for (auto& sec : rdata)
        for (size_t i = 0; !col && i + 24 <= sec.size; i += 4) {
            auto u = (uint32_t*)(sec.base + i);
            if (u[0] == 1 && u[3] == typeRva && u[5] == (uint32_t)(sec.base + i - (uint8_t*)mod)) col = sec.base + i;
        }
    if (!col) return nullptr;
    for (auto& sec : rdata)
        for (size_t i = 0; i + 16 <= sec.size; i += 8)
            if (*(uint8_t**)(sec.base + i) == col) return sec.base + i + 8;
    return nullptr;
}

}  // namespace

// A HUD class's constructor and destructor are the only code that loads its vtable
// (lea rax, [rip+x]); the constructor comes first in the exe.
bool FindHudCtorDtor(const std::vector<Section>& text, const char* typeName, uint8_t* sites[2]) {
    uint8_t* vtable = FindVtable(typeName);
    if (!vtable) return false;
    int found = 0;
    for (auto& sec : text)
        for (size_t i = 0; found < 2 && i + 7 <= sec.size; i++) {
            uint8_t* p = sec.base + i;
            if (p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x05 && p + 7 + *(int32_t*)(p + 3) == vtable) sites[found++] = p;
        }
    return found == 2;
}

}  // namespace ewf
