#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <string>

inline std::vector<int> ParsePattern(const char* pat) {
    std::vector<int> out;
    const char* p = pat;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (*p == '?') {
            out.push_back(-1);
            p++;
            if (*p == '?') p++;
        } else {
            char* end = nullptr;
            long v = strtol(p, &end, 16);
            if (end == p) break;
            out.push_back((int)(v & 0xFF));
            p = end;
        }
    }
    return out;
}

inline uintptr_t ScanPattern(HMODULE mod, const char* pattern) {
    if (!mod || !pattern || !pattern[0]) return 0;
    auto bytes = ParsePattern(pattern);
    if (bytes.empty()) return 0;

    auto* base = (uint8_t*)mod;
    auto* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    auto* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto* sec = IMAGE_FIRST_SECTION(nt);

    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (memcmp(sec->Name, ".text", 5) != 0) continue;
        uint8_t* start = base + sec->VirtualAddress;
        size_t size = sec->Misc.VirtualSize;
        if (size < bytes.size()) continue;
        for (size_t j = 0; j + bytes.size() <= size; j++) {
            bool ok = true;
            for (size_t k = 0; k < bytes.size(); k++) {
                if (bytes[k] != -1 && start[j + k] != (uint8_t)bytes[k]) {
                    ok = false;
                    break;
                }
            }
            if (ok) return (uintptr_t)(start + j);
        }
    }
    return 0;
}

template <typename T>
inline T ReadMem(uintptr_t addr) {
    T v{};
    if (!addr) return v;
    ReadProcessMemory(GetCurrentProcess(), (LPCVOID)addr, &v, sizeof(T), nullptr);
    return v;
}

inline bool ValidPtr(uintptr_t addr) {
    if (addr < 0x10000 || addr > 0x7FFFFFFFFFFFULL) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi))) return false;
    return (mbi.State == MEM_COMMIT) &&
           !(mbi.Protect & PAGE_NOACCESS) &&
           !(mbi.Protect & PAGE_GUARD);
}
