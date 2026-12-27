// Wasteland Storms -- storm frequency presets for Mad Max (2015, PC).
//
// Standalone ASI plugin, split out of the Enhanced Convoys / MadMaxEzStorm
// dev build on 2026-09-23 so the two mods install and run independently.
// Depends on MinHook only; every game address is found at startup by byte
// signature (patterns taken from the GOG 2015-12-07 build, see gen_sigs.py
// in the research notes), so nothing here is tied to one executable.
//
// How it works, in short:
//  - The game's own storm command, NEvent::CSendEvent::SendMsg("storm.trigger"),
//    raises a real storm (sandstorm or thunderstorm, the game picks).
//  - The weather manager (CEnvironmentPresetTimeOfDayManager) says which
//    storm-class preset is active; that is how the mod knows a storm has
//    reached the player, when it ends, and when the player is inside a local
//    atmosphere (Gastown, sulfur pits) where storms cannot start.
//  - A small scheduler counts the gap from the real end of a storm, in game
//    time, under clear sky only.
//  - "No storms" uses the game's own switch, sandstorm.disable / .enable,
//    which also holds back the game's natural storm cycle; "Permanent" keeps
//    the storm location's own 300 s timer topped up.
//  - The storm type is raised with the graph's own sandstorm.load or
//    thunderstorm.load; the dust devils are the three CStormDebrisSpawner of
//    environment_presets.blo, tuned in memory; the wind is the landscape
//    manager's wind block, scaled right after the game updates it.
//  - The time of day goes through the weather manager's own
//    SetCurrentTimeOfDay (what the missions' SetTimeOfDay node ends in); the
//    clock speed is the factor the game passes to its SetFps, scaled.

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdarg>
#include "MinHook.h"

// 1 while developing (F11 = one storm now, extra log lines). Release: 0.
#define WS_DEV 0
#define WS_VERSION "0.9.4-beta1"

// ---------------------------------------------------------------- logging --
static char g_modDir[MAX_PATH] = "";
static char g_logPath[MAX_PATH] = "WastelandStorms.log";
static char g_iniPath[MAX_PATH] = "WastelandStorms.ini";
static DWORD g_logStart = 0;

static void InitPaths(HMODULE self) {
    if (GetModuleFileNameA(self, g_modDir, MAX_PATH)) {
        char* slash = strrchr(g_modDir, '\\');
        if (slash) slash[1] = 0;
        snprintf(g_logPath, MAX_PATH, "%sWastelandStorms.log", g_modDir);
        snprintf(g_iniPath, MAX_PATH, "%sWastelandStorms.ini", g_modDir);
    }
}

void LogLine(const char* fmt, ...) {
    FILE* f = nullptr;
    if (fopen_s(&f, g_logPath, "a") != 0 || !f) return;
    SYSTEMTIME st; GetLocalTime(&st);
    DWORD t = GetTickCount() - g_logStart;
    fprintf(f, "[%02d:%02d:%02d +%5lu.%01lus] ", st.wHour, st.wMinute, st.wSecond, (unsigned long)(t / 1000), (unsigned long)((t % 1000) / 100));
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

// The previous session's log is kept as WastelandStorms.previous.log: a quick
// relaunch of the game used to wipe the log of the session that mattered.
static void LogStart() {
    g_logStart = GetTickCount();
    char prev[MAX_PATH];
    snprintf(prev, MAX_PATH, "%sWastelandStorms.previous.log", g_modDir);
    MoveFileExA(g_logPath, prev, MOVEFILE_REPLACE_EXISTING);
    FILE* f = nullptr;
    if (fopen_s(&f, g_logPath, "w") == 0 && f) fclose(f);
}

// ------------------------------------------------------ signature scanning --
struct GameSignature {
    const char* name;
    const char* pattern;   // "48 8B ?? ..." -- ?? is a wildcard byte
    bool required;
    uintptr_t resolved;
    int matches;
    bool alreadyHooked;     // found behind another mod's hook (E9 jmp at the start)
};
static GameSignature g_sigs[] = {
    { "CPlayer::UpdateController", "48 8B C4 41 54 48 81 EC 90 00 00 00 48 C7 44 24 20 FE FF FF FF 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 0F 29 70 E8 0F 28 F1 48 8B E9 F3 0F 10 81 00 03 00 00", true, 0, 0, false },
    { "NEvent::CSendEvent::SendMsg", "48 81 EC 68 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 50 02 00 00 48 8D 54 24 50", true, 0, 0, false },
    { "CGameObject::FindOptional", "48 8B C4 57 48 83 EC 70 48 C7 44 24 48 FE FF FF FF 48 89 58 08 48 89 70 10", true, 0, 0, false },
    { "CEnvironmentPresetTimeOfDayManager::InternalUpdateRender", "48 8B C4 48 89 58 10 48 89 68 18 48 89 70 20 57 41 54 41 55 48 81 EC 80 00 00 00", false, 0, 0, false },
    { "GameGuiMessageQueuePush", "48 89 74 24 10 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 0F B6 F2 48 8B F9 48 85 C0", false, 0, 0, false },
    { "CLocator::GetLocalizedStringRaw", "40 53 48 83 EC 30 4C 8B 41 28 8B DA 49 8B 40 08 80 78 49 00 75 ?? 39 50 18", false, 0, 0, false },
    { "CNodeActivationTagCallback::Register (environment manager pointer)", "F3 0F 11 11 4C 8B C1 48 8B 0D ?? ?? ?? ?? 44 8B CA 48 8D 15 ?? ?? ?? ??", false, 0, 0, false },
    { "CLandscapeManager::UpdateEnvironmentPresets", "40 53 48 83 EC 30 48 8B D9 48 83 C1 78 0F 29 74 24 20 0F 28 F1 E8 ?? ?? ?? ?? 48 8D 8B C8 62 01 00", false, 0, 0, false },
    { "CGameModule::GetWindVelocityPhysics (landscape manager pointer)", "48 8B 05 ?? ?? ?? ?? 4C 8D 44 24 60 48 8B D9 0F 10 88 8C 69 01 00 0F 10 80 7C 69 01 00 0F 29 44 24 20 0F 29 4C 24 30 0F 10 80 9C 69 01 00 0F 10 88 AC 69 01 00 F3 0F 10 54 24 34", false, 0, 0, false },
    { "CEnvironmentPresetTimeOfDayManager::SetFps", "48 89 5C 24 18 57 48 83 EC 50 0F 29 74 24 40 0F 57 F6 0F 29 7C 24 30 F3 0F 10 3D ?? ?? ?? ?? 48 8B D9", false, 0, 0, false },
    { "CEnvironmentPresetTimeOfDayManager::SetCurrentTimeOfDay", "40 53 48 83 EC 60 83 B9 48 05 00 00 03 0F 29 74 24 50 48 8B D9 0F 28 F1 0F 85", false, 0, 0, false },
};
enum { SIG_UPDATECONTROLLER = 0, SIG_SENDMSG, SIG_FINDOPTIONAL, SIG_TOD_RENDER, SIG_GUIPUSH, SIG_LOCRAW, SIG_TAGREGISTER, SIG_ENVUPDATE, SIG_WIND,
    SIG_SETFPS, SIG_SETTOD, SIG_COUNT };

// The Steam build (exe timestamp 0x5628A448) runs its code from the
// protector's .xpdata section, re-encoded: register-to-register instructions
// use the other ModRM direction (GOG `33 C0` xor eax,eax is `31 C0` there,
// GOG `4C 8B E1` mov r12,rcx is `49 89 CC`); the composition table accessor
// was found there byte-identical but for that. The empty REX prefix of a
// prologue push (`40 57` push rdi) is dropped there as well (steamtest4). These are the GOG patterns with
// every reg-reg instruction rewritten that way (analysis/steam/steam_forms.py,
// 2026-11-24), tried when the GOG form is not found. nullptr = the pattern has
// no reg-reg instruction, its GOG form is the Steam form.
static const char* g_steamPatterns[] = {
    "48 89 E0 41 54 48 81 EC 90 00 00 00 48 C7 44 24 20 FE FF FF FF 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 0F 29 70 E8 0F 28 F1 48 89 CD F3 0F 10 81 00 03 00 00",
    "48 81 EC 68 02 00 00 48 8B 05 ?? ?? ?? ?? 48 31 E0 48 89 84 24 50 02 00 00 48 8D 54 24 50",
    "48 89 E0 57 48 83 EC 70 48 C7 44 24 48 FE FF FF FF 48 89 58 08 48 89 70 10",
    "48 89 E0 48 89 58 10 48 89 68 18 48 89 70 20 57 41 54 41 55 48 81 EC 80 00 00 00",
    "48 89 74 24 10 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 0F B6 F2 48 89 CF 48 85 C0",
    "53 48 83 EC 30 4C 8B 41 28 89 D3 49 8B 40 08 80 78 49 00 75 ?? 39 50 18",
    "F3 0F 11 11 49 89 C8 48 8B 0D ?? ?? ?? ?? 41 89 D1 48 8D 15 ?? ?? ?? ??",
    "53 48 83 EC 30 48 89 CB 48 83 C1 78 0F 29 74 24 20 0F 28 F1 E8 ?? ?? ?? ?? 48 8D 8B C8 62 01 00",
    "48 8B 05 ?? ?? ?? ?? 4C 8D 44 24 60 48 89 CB 0F 10 88 8C 69 01 00 0F 10 80 7C 69 01 00 0F 29 44 24 20 0F 29 4C 24 30 0F 10 80 9C 69 01 00 0F 10 88 AC 69 01 00 F3 0F 10 54 24 34",
    "48 89 5C 24 18 57 48 83 EC 50 0F 29 74 24 40 0F 57 F6 0F 29 7C 24 30 F3 0F 10 3D ?? ?? ?? ?? 48 89 CB",
    "53 48 83 EC 60 83 B9 48 05 00 00 03 0F 29 74 24 50 48 89 CB 0F 28 F1 0F 85",
};
static_assert(sizeof(g_steamPatterns) / sizeof(g_steamPatterns[0]) == SIG_COUNT, "one Steam form per signature");
static bool g_sigSteamForm[SIG_COUNT];

static uintptr_t g_scanStart[4], g_scanEnd[4];      // the code section(s) the signatures are looked for in
static int g_scanRegions = 0;
static unsigned int g_exeTimeStamp = 0;
static char g_versionStatus[240] = "not checked";

static bool ScanBytes(const unsigned char* bytes, const bool* wild, int len, GameSignature& sig) {
    sig.matches = 0; sig.resolved = 0;
    for (int r = 0; r < g_scanRegions && sig.matches < 2; r++) {
        const unsigned char* p = (const unsigned char*)g_scanStart[r];
        const unsigned char* end = (const unsigned char*)g_scanEnd[r] - len;
        __try {                                          // the pages were checked readable; a protector may still change them
            for (; p <= end; p++) {
                if (!wild[0] && p[0] != bytes[0]) continue;
                int i = 1;
                for (; i < len; i++) if (!wild[i] && p[i] != bytes[i]) break;
                if (i == len) {
                    if (++sig.matches == 1) sig.resolved = (uintptr_t)p;
                    else break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { sig.matches = 0; sig.resolved = 0; break; }
    }
    return sig.matches == 1;
}

// Another ASI may already have hooked the same function (Enhanced Convoys and
// Wasteland Storms both hook CPlayer::UpdateController). MinHook replaces the
// first 5 bytes with `jmp rel32` (E9 xx xx xx xx) and leaves every byte after
// them untouched, so if the plain pattern finds nothing, look for exactly
// that: E9 + 4 wildcards + the original pattern from byte 5 on.
static bool ScanPatternText(GameSignature& sig, const char* pattern) {
    unsigned char bytes[128]; bool wild[128]; int len = 0;
    for (const char* c = pattern; *c && len < 128; ) {
        while (*c == ' ') c++;
        if (!*c) break;
        if (c[0] == '?') { wild[len] = true; bytes[len] = 0; len++; c += 2; continue; }
        unsigned int v = 0; sscanf_s(c, "%2x", &v); bytes[len] = (unsigned char)v; wild[len] = false; len++; c += 2;
    }
    sig.alreadyHooked = false;
    if (ScanBytes(bytes, wild, len, sig)) return true;
    if (sig.matches != 0 || len < 12) return false;
    bytes[0] = 0xE9; wild[0] = false;
    for (int i = 1; i < 5; i++) wild[i] = true;
    if (!ScanBytes(bytes, wild, len, sig)) return false;
    sig.alreadyHooked = true;
    return true;
}

// GOG form first, then the Steam form (see g_steamPatterns).
static bool ScanPattern(GameSignature& sig) {
    int i = (int)(&sig - g_sigs);
    g_sigSteamForm[i] = false;
    if (ScanPatternText(sig, sig.pattern) || sig.matches || !g_steamPatterns[i]) return sig.matches == 1;
    g_sigSteamForm[i] = ScanPatternText(sig, g_steamPatterns[i]);
    return g_sigSteamForm[i];
}

// Signatures found in their Steam form are used as they are on the Steam build
// they were tested on (Pablo's own copy, 2026-11-26); on any other build only
// when <game>\scripts\steam_try.txt exists (the opt-in of the Steam test).
static const unsigned STEAM_EXE_TIMESTAMP = 0x5628A448u;
static bool SteamTryEnabled() {
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char* slash = strrchr(path, '\\'); if (slash) slash[1] = 0;
    strcat_s(path, "scripts\\steam_try.txt");
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static int SteamFormsUsed() {
    int n = 0;
    for (int i = 0; i < SIG_COUNT; i++) if (g_sigs[i].matches == 1 && g_sigSteamForm[i]) n++;
    return n;
}

// ----------------------------------------------------------- code section --
// Which section holds the game's code. The GOG build names it .text. The Steam
// build a tester ran on 2026-11-23 (exe timestamp 0x5628A448) is wrapped by a
// protector that renames every section (.bss .data1 .data ... .xpdata .xtext):
// the game's code is the first one, ".bss" (BaseOfCode, the size of GOG's
// .text), decrypted a few seconds after start; the protector's ".xpdata" holds
// code too (some game functions matched there). So without a .text the code
// section is the one holding BaseOfCode, else the first executable one, and
// the scan waits until it is decrypted, then also covers every other big
// section full of code. Nothing is read before VirtualQuery says the pages
// are readable.
static char g_codeSection[96] = "none";
static bool g_codeReady = false;     // renamed sections: the code section is decrypted and was scanned
static int g_lastCodeRuns = -1, g_stableChecks = 0;
static bool g_deferred = false;      // installing from the waiting thread: no message box (it would sit behind the starting game)

static bool RangeReadable(uintptr_t p, size_t n) {
    uintptr_t end = p + n;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
        if (!(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
            || (mbi.Protect & PAGE_GUARD)) return false;
        p = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return true;
}

// Compiled code is full of int3 (CC) padding between functions; encrypted code
// has almost none. Counts CC CC CC CC runs; -1 = not readable.
static int CountPadding(const uint8_t* p, size_t n) {
    int runs = 0;
    __try {
        for (size_t k = 0; k + 4 <= n; k += 4)
            if (*(const uint32_t*)(p + k) == 0xCCCCCCCCu) runs++;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return runs;
}

static int SectionPaddingRuns(const IMAGE_SECTION_HEADER* sec, uintptr_t base) {
    size_t n = sec->Misc.VirtualSize < 0x1000000 ? sec->Misc.VirtualSize : 0x1000000;   // first 16 MB
    if (!RangeReadable(base + sec->VirtualAddress, n)) return -1;
    return CountPadding((const uint8_t*)(base + sec->VirtualAddress), n);
}

static int PickCodeSection(const IMAGE_SECTION_HEADER* sec, int i, const char* why) {
    char name[9] = { 0 }; memcpy(name, sec->Name, 8);
    snprintf(g_codeSection, sizeof(g_codeSection), "%s (%s)", name, why);
    return i;
}

static int CodeSectionIndex(const IMAGE_NT_HEADERS64* nt, uintptr_t base) {
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int n = nt->FileHeader.NumberOfSections;
    for (int i = 0; i < n; i++)
        if (memcmp(sec[i].Name, ".text", 5) == 0) return PickCodeSection(sec + i, i, "named .text");
    DWORD boc = nt->OptionalHeader.BaseOfCode;
    for (int i = 0; i < n; i++)
        if (boc >= sec[i].VirtualAddress && boc < sec[i].VirtualAddress + sec[i].Misc.VirtualSize)
            return PickCodeSection(sec + i, i, "holds BaseOfCode");
    for (int i = 0; i < n; i++)
        if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) return PickCodeSection(sec + i, i, "first executable");
    return -1;
}

static void AddScanRegion(uintptr_t base, const IMAGE_SECTION_HEADER* sec) {
    if (g_scanRegions >= 4) return;
    g_scanStart[g_scanRegions] = base + sec->VirtualAddress;
    g_scanEnd[g_scanRegions] = g_scanStart[g_scanRegions] + sec->Misc.VirtualSize;
    if (g_scanRegions++) {
        char name[9] = { 0 }; memcpy(name, sec->Name, 8);
        strcat_s(g_codeSection, " + ");
        strcat_s(g_codeSection, name);
    }
}

// Name of the section an address is in, for the signature table.
static const char* SectionNameOf(uintptr_t a) {
    static char name[9];
    auto base = (uintptr_t)GetModuleHandleA(nullptr);
    auto nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (a >= base + sec[i].VirtualAddress && a < base + sec[i].VirtualAddress + sec[i].Misc.VirtualSize) {
            memset(name, 0, sizeof(name)); memcpy(name, sec[i].Name, 8);
            return name;
        }
    return "-";
}

// Padding runs of every section of 1 MB or more, for the log ("-" = not readable).
static const char* SectionPaddingText() {
    static char text[400];
    auto base = (uintptr_t)GetModuleHandleA(nullptr);
    auto nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    text[0] = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (sec[i].Misc.VirtualSize < 0x100000) continue;
        char name[9] = { 0 }; memcpy(name, sec[i].Name, 8);
        int runs = SectionPaddingRuns(sec + i, base);
        char item[48];
        if (runs < 0) snprintf(item, sizeof(item), "%s%s -", text[0] ? ", " : "", name);
        else snprintf(item, sizeof(item), "%s%s %d", text[0] ? ", " : "", name, runs);
        strcat_s(text, item);
    }
    return text;
}

static bool ResolveGameAddresses() {
    uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) { snprintf(g_versionStatus, sizeof(g_versionStatus), "no DOS header"); return false; }
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) { snprintf(g_versionStatus, sizeof(g_versionStatus), "no PE header"); return false; }
    g_exeTimeStamp = nt->FileHeader.TimeDateStamp;
    int cs = CodeSectionIndex(nt, base);
    if (cs < 0) { snprintf(g_versionStatus, sizeof(g_versionStatus), "no code section"); return false; }
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt) + cs;
    g_scanRegions = 0;
    if (!RangeReadable(base + sec->VirtualAddress, sec->Misc.VirtualSize)) {
        snprintf(g_versionStatus, sizeof(g_versionStatus), "code section %s not readable yet", g_codeSection);
        return false;
    }
    if (memcmp(sec->Name, ".text", 5) != 0) {
        // renamed sections: scan once the code section is decrypted (thousands of
        // int3 runs, the same count for 1 s), together with every other big
        // section full of code
        int runs = SectionPaddingRuns(sec, base);
        g_stableChecks = (runs >= 1000 && runs == g_lastCodeRuns) ? g_stableChecks + 1 : 0;
        g_lastCodeRuns = runs;
        if (g_stableChecks < 4) {
            snprintf(g_versionStatus, sizeof(g_versionStatus), "code section %s not decrypted yet (%d int3 runs)", g_codeSection, runs);
            return false;
        }
        g_codeReady = true;
        AddScanRegion(base, sec);
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
            if (i != cs && s[i].Misc.VirtualSize >= 0x100000 && SectionPaddingRuns(s + i, base) >= 1000) AddScanRegion(base, s + i);
    } else AddScanRegion(base, sec);

    int failed = 0; char failList[200] = "";
    for (int i = 0; i < SIG_COUNT; i++) {
        if (!ScanPattern(g_sigs[i]) && g_sigs[i].required) {
            failed++;
            size_t l = strlen(failList);
            snprintf(failList + l, sizeof(failList) - l, "%s%s(x%d)", l ? ", " : "", g_sigs[i].name, g_sigs[i].matches);
        }
    }
    if (failed) {
        snprintf(g_versionStatus, sizeof(g_versionStatus), "signature not found: %s (exe timestamp 0x%08X, code section %s)", failList, g_exeTimeStamp, g_codeSection);
        return false;
    }
    if (SteamFormsUsed() && g_exeTimeStamp != STEAM_EXE_TIMESTAMP && !SteamTryEnabled()) {
        snprintf(g_versionStatus, sizeof(g_versionStatus), "all required signatures found, %d of them in their Steam form; not enabled on this unknown build: no scripts\\steam_try.txt (exe timestamp 0x%08X)",
            SteamFormsUsed(), g_exeTimeStamp);
        return false;
    }
    snprintf(g_versionStatus, sizeof(g_versionStatus), "OK (exe timestamp 0x%08X, code section %s, %s)", g_exeTimeStamp, g_codeSection,
        g_exeTimeStamp == 0x566520B2u ? "the GOG build this was made on" : g_exeTimeStamp == STEAM_EXE_TIMESTAMP ? "the Steam build" : "a build not seen by the author -- please report how it works");
    return true;
}

// ------------------------------------------------------------ game access --
typedef void (*SendMsgFn)(const char* msg);
typedef bool (*FindOptionalFn)(uint64_t id, void* outSharedPtr);
static SendMsgFn SendEventMsg = nullptr;
static FindOptionalFn CGameObject_FindOptional = nullptr;

// CGameObject::FindOptional hands back a boost::shared_ptr {px, pn}; release
// the reference it added (sp_counted_base: vptr, use_count_, weak_count_).
// The object stays owned by the world, so this never frees it.
static void* FindGameObjectByIdAndRelease(uint64_t id) {
    uint8_t sp[16] = { 0 };
    if (!CGameObject_FindOptional || !CGameObject_FindOptional(id, sp)) return nullptr;
    void* px = *(void**)sp;
    void* pn = *(void**)(sp + 8);
    if (pn) InterlockedDecrement((volatile long*)((uintptr_t)pn + 8));
    return px;
}

// ------------------------------------------------------- environment tags --
// Places where the game never lets a storm happen (strongholds, interiors,
// camps, tunnels, Griffa spots...) are CEnvironmentPresetLocal volumes that
// raise the tag "no_storm" -- 240 of them in the data. The environment
// manager is (*global) + 0x78, the pointer CNodeActivationTagCallback::
// Register loads with `mov rcx,[rip+disp32]` at +7.
static void** g_envManagerGlobal = nullptr;
static uint32_t g_tagNoStorm = 0;

// Jenkins lookup3 hashlittle, seed 0 -- the engine's string hash.
uint32_t WsJenkinsHash(const char* str);
static uint32_t JenkinsHash(const char* str) { return WsJenkinsHash(str); }
uint32_t WsJenkinsHash(const char* str) {
    const uint8_t* k = (const uint8_t*)str; uint32_t length = (uint32_t)strlen(str);
    uint32_t a, b, c; a = b = c = 0xDEADBEEF + length;
    #define ROT(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
    while (length > 12) {
        a += k[0] | (k[1] << 8) | (k[2] << 16) | ((uint32_t)k[3] << 24);
        b += k[4] | (k[5] << 8) | (k[6] << 16) | ((uint32_t)k[7] << 24);
        c += k[8] | (k[9] << 8) | (k[10] << 16) | ((uint32_t)k[11] << 24);
        a -= c; a ^= ROT(c, 4); c += b;  b -= a; b ^= ROT(a, 6);  a += c;
        c -= b; c ^= ROT(b, 8); b += a;  a -= c; a ^= ROT(c, 16); c += b;
        b -= a; b ^= ROT(a, 19); a += c; c -= b; c ^= ROT(b, 4);  b += a;
        length -= 12; k += 12;
    }
    switch (length) {
    case 12: c += (uint32_t)k[11] << 24; [[fallthrough]];
    case 11: c += k[10] << 16; [[fallthrough]];
    case 10: c += k[9] << 8; [[fallthrough]];
    case 9:  c += k[8]; [[fallthrough]];
    case 8:  b += (uint32_t)k[7] << 24; [[fallthrough]];
    case 7:  b += k[6] << 16; [[fallthrough]];
    case 6:  b += k[5] << 8; [[fallthrough]];
    case 5:  b += k[4]; [[fallthrough]];
    case 4:  a += (uint32_t)k[3] << 24; [[fallthrough]];
    case 3:  a += k[2] << 16; [[fallthrough]];
    case 2:  a += k[1] << 8; [[fallthrough]];
    case 1:  a += k[0]; break;
    case 0:  return c;
    }
    c ^= b; c -= ROT(b, 14); a ^= c; a -= ROT(c, 11); b ^= a; b -= ROT(a, 25);
    c ^= b; c -= ROT(b, 16); a ^= c; a -= ROT(c, 4);  b ^= a; b -= ROT(a, 14);
    c ^= b; c -= ROT(b, 24);
    #undef ROT
    return c;
}

// The tag system only tracks tags somebody subscribed to: GetTagWeight on
// "no_storm" read 0.00 even inside a stronghold (0.4/0.5 tests), and the
// table it searches turned out to hold one entry per active environment
// LAYER (+0x7C = 1 for the global layer, 0x14 for each local volume Max is
// inside; 4 local ones in a stronghold, none in the open), with no tag hash.
// So the mod subscribes the same way the game's own storm graph does:
// CNodeActivationTagCallback::Register ends in
//   jmp CEnvironmentPresetManager::RegisterActivationTagsCallback(mgr, cb, user, tag)
// and the callback receives the tag's weight whenever it changes.
typedef void (*TagCallbackFn)(float weight, uint32_t tag, void* user);
typedef void (*RegisterTagCallbackFn)(void* mgr, TagCallbackFn cb, void* user, uint32_t tag);
static RegisterTagCallbackFn RegisterTagCallback = nullptr;
static void* g_tagSubscribedMgr = nullptr;
static volatile float g_noStormWeight = -1.0f;   // -1 until the game has reported it
static int g_tagCallbacks = 0;

static void NoStormTagCallback(float weight, uint32_t tag, void*) {
    g_noStormWeight = weight;
    g_tagCallbacks++;
}

// Called each second once the world exists; (re)subscribes when the manager
// is new (first load, or a reload that rebuilt it).
static void EnsureTagSubscription() {
    if (!RegisterTagCallback || !g_envManagerGlobal) return;
    __try {
        void* base = *g_envManagerGlobal;
        if (!base) return;
        void* mgr = (uint8_t*)base + 0x78;
        if (mgr == g_tagSubscribedMgr) return;
        RegisterTagCallback(mgr, NoStormTagCallback, nullptr, g_tagNoStorm);
        g_tagSubscribedMgr = mgr;
        LogLine("environment tags: subscribed to no_storm");
    } __except (EXCEPTION_EXECUTE_HANDLER) { LogLine("environment tags: subscription faulted"); }
}

static int LocalLayerCount();

// True while Max stands where the game won't raise a storm: no_storm as the
// game reports it once subscribed; before the first report, "inside any
// local environment volume" stands in for it.
static bool InNoStormArea() {
    float w = g_noStormWeight;
    if (w >= 0.0f) return w >= 0.5f;
    return LocalLayerCount() > 0;
}

// Local environment layers Max is inside right now (strongholds, interiors,
// camps, caves...). -1 when unreadable.
static int LocalLayerCount() {
    if (!g_envManagerGlobal) return -1;
    __try {
        uint8_t* base = (uint8_t*)*g_envManagerGlobal;
        if (!base) return -1;
        uint8_t* mgr = base + 0x78;
        uint8_t* it = *(uint8_t**)(mgr + 0x15FA0);
        uint8_t* end = *(uint8_t**)(mgr + 0x15FA8);
        if (!it || end < it) return -1;
        int n = 0;
        for (; it + 0x84 <= end; it += 0x84) if (*(uint32_t*)(it + 0x7C) == 0x14) n++;
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}


// ---------------------------------------------------------- weather signal --
// CEnvironmentPresetTimeOfDayManager keeps the active storm-class preset at
//     int index = *(int*)(mgr + 0x270)          (-1 = none)
//     state     = mgr + 0x278 + index * 0x48     (SSandstormState)
// and the state's +0x3C holds the preset's weather id
// (global/environment_presets.blo):
//     -1 Sandstorm, -2 ThunderStorm    real storms
//     -3 SulfurStorm, -4 Gastown       local atmospheres holding the same
//                                      slot; no storm can start while on
// Measured live 2026-09-23: a storm reaches a waiting player 40-55 s after
// the trigger and lasts 330 s (300 s + 30 s fade); a player driving away is
// never reached.
// The manager is captured from its own per-frame InternalUpdateRender (exact
// `this`) when that signature resolves; otherwise from the world lookup of
// its objectid, which returns the manager + 0x10 (secondary base, confirmed
// live), accepted only if the index reads as a sane -1..7.
static const uint64_t TIME_OF_DAY_MANAGER_OBJECT_ID = 4080819380ull;
static const int STORM_INDEX_OFF = 0x270, STORM_STATE_BASE = 0x278, STORM_STATE_STRIDE = 0x48, STORM_SLOTS = 8;

static void* volatile g_timeOfDayMgr = nullptr;
static void TimeOfDayTick(void* mgr, float dt);
static void (*TodInternalUpdateRender_orig)(void* self, float dt) = nullptr;
static void TodInternalUpdateRender_hook(void* self, float dt) {
    g_timeOfDayMgr = self;
    TimeOfDayTick(self, dt);
    TodInternalUpdateRender_orig(self, dt);
}

enum WeatherKind { WEATHER_UNKNOWN = 0, WEATHER_CLEAR, WEATHER_STORM, WEATHER_LOCAL };
struct WeatherReading { bool ok; int index; int weatherId; float timer; };
static WeatherReading g_weather = { false, -1, 0, 0.0f };
static WeatherKind g_weatherKind = WEATHER_UNKNOWN;
static float g_weatherClock = 0.0f, g_gameTime = 0.0f, g_stormStartedAt = -1.0f;
static float g_enterRefresh = 0.0f;    // Permanent: game seconds since the storm arrived or was last refreshed
static float g_worldReadyAt = -1.0f;   // game time when the weather manager first answered
static float g_weatherAcquiredAt = -1.0f;   // ...and when it last started answering again
static int g_worldLoads = 0;           // worlds seen: weather signal acquired, or a new storm graph (see WatchEncounterGraph)

static const char* WeatherName(int id) {
    switch (id) {
    case -1: return "Sandstorm";
    case -2: return "ThunderStorm";
    case -3: return "SulfurStorm (local)";
    case -4: return "Gastown (local)";
    }
    return "unknown";
}

static bool ReadWeather(void* mgr, WeatherReading* out) {
    __try {
        int idx = *(int*)((uintptr_t)mgr + STORM_INDEX_OFF);
        if (idx < -1 || idx >= STORM_SLOTS) return false;
        out->index = idx; out->weatherId = 0; out->timer = 0.0f;
        if (idx >= 0) {
            uintptr_t st = (uintptr_t)mgr + STORM_STATE_BASE + idx * STORM_STATE_STRIDE;
            out->timer = *(float*)(st + 0x38);
            out->weatherId = *(int*)(st + 0x3C);
        }
        out->ok = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

#if WS_DEV
static void LogStormState(void* mgr, int index) {
    char text[900]; text[0] = 0;
    __try {
        const uint8_t* st = (const uint8_t*)mgr + STORM_STATE_BASE + index * STORM_STATE_STRIDE;
        for (int k = 0; k < STORM_STATE_STRIDE; k += 4) {
            size_t l = strlen(text);
            snprintf(text + l, sizeof(text) - l, "%s%02X:%08X(%g)", k ? " " : "", k, *(const uint32_t*)(st + k), *(const float*)(st + k));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { strcat_s(text, " (unreadable)"); }
    LogLine("storm state slot %d at %.0f s: %s", index, g_stormStartedAt >= 0.0f ? g_gameTime - g_stormStartedAt : -1.0f, text);
}
#endif

static void* FindWeatherManager() {
    if (g_timeOfDayMgr) return g_timeOfDayMgr;
    void* byId = FindGameObjectByIdAndRelease(TIME_OF_DAY_MANAGER_OBJECT_ID);
    return byId ? (void*)((uintptr_t)byId - 0x10) : nullptr;
}

#if WS_DEV
// Research: the storm locations' "sandstorm active time" CTimeTrigger (300 s),
// objectid 753151415 in a00_sandstorm.blo, 2485738685 in a00_thunderstorm.blo.
// Can the world lookup find it, and where does its 300.0 sit?
static void ProbeStormTimers() {
    static const uint64_t ids[2] = { 753151415ull, 2485738685ull };
    for (int i = 0; i < 2; i++) {
        void* obj = FindGameObjectByIdAndRelease(ids[i]);
        char where[160] = "";
        __try {
            for (int k = 0; obj && k < 0x200; k += 4)
                if (*(const float*)((const uint8_t*)obj + k) == 300.0f) {
                    size_t l = strlen(where);
                    snprintf(where + l, sizeof(where) - l, " +0x%X", k);
                }
        } __except (EXCEPTION_EXECUTE_HANDLER) { strcat_s(where, " (unreadable)"); }
        LogLine("storm timer object %llu (%s): %p, 300.0 at%s", ids[i], i ? "thunderstorm" : "sandstorm", obj, where[0] ? where : " none");
    }
}
#endif

static void OnWeatherChanged(const WeatherReading& prev, WeatherKind prevKind, const WeatherReading& now, WeatherKind kind) {
    if (kind == WEATHER_STORM && prevKind != WEATHER_STORM) {
        g_stormStartedAt = g_gameTime;
        g_enterRefresh = 0.0f;
        LogLine("storm arrived: %s", WeatherName(now.weatherId));
#if WS_DEV
        ProbeStormTimers();
#endif
    } else if (prevKind == WEATHER_STORM && kind != WEATHER_STORM) {
        LogLine("storm ended: %s after %.0f s (no_storm %.2f, local layers %d, weather now %s)", WeatherName(prev.weatherId),
            g_stormStartedAt >= 0.0f ? g_gameTime - g_stormStartedAt : -1.0f, g_noStormWeight, LocalLayerCount(),
            kind == WEATHER_CLEAR ? "clear" : WeatherName(now.weatherId));
        g_stormStartedAt = -1.0f;
    }
    if (kind == WEATHER_LOCAL && prevKind != WEATHER_LOCAL)
        LogLine("entered local atmosphere %s (storms wait until you leave)", WeatherName(now.weatherId));
    else if (prevKind == WEATHER_LOCAL && kind != WEATHER_LOCAL)
        LogLine("left local atmosphere %s", WeatherName(prev.weatherId));
}

static void WeatherTick(float dt) {
    g_gameTime += dt;
    g_weatherClock += dt;
    if (g_weatherClock < 1.0f) return;
    g_weatherClock = 0.0f;
    void* mgr = FindWeatherManager();
    WeatherReading r = { false, -1, 0, 0.0f };
    if (!mgr || !ReadWeather(mgr, &r)) {
        if (g_weather.ok) LogLine("weather signal lost");
        g_weather.ok = false; g_weatherKind = WEATHER_UNKNOWN;
        return;
    }
    EnsureTagSubscription();
    WeatherKind kind = r.index < 0 ? WEATHER_CLEAR : (r.weatherId == -1 || r.weatherId == -2) ? WEATHER_STORM : WEATHER_LOCAL;
    if (!g_weather.ok) {
        LogLine("weather signal acquired (%s): %s", g_timeOfDayMgr ? "render hook" : "object lookup",
            kind == WEATHER_CLEAR ? "clear sky" : WeatherName(r.weatherId));
        if (kind == WEATHER_STORM) g_stormStartedAt = g_gameTime;
        if (g_worldReadyAt < 0.0f) g_worldReadyAt = g_gameTime;
        g_weatherAcquiredAt = g_gameTime;
        g_worldLoads++;
    } else if (kind != g_weatherKind || r.index != g_weather.index) {
        OnWeatherChanged(g_weather, g_weatherKind, r, kind);
    }
    g_weather = r; g_weatherKind = kind;
#if WS_DEV
    // research for a storm that never ends: how the active storm's state
    // (SSandstormState, 0x48 bytes) moves over its lifetime
    static float lastStateLog = -100.0f;
    if (kind == WEATHER_STORM && g_gameTime - lastStateLog >= 15.0f) {
        lastStateLog = g_gameTime;
        LogStormState(mgr, r.index);
    } else if (kind != WEATHER_STORM) lastStateLog = -100.0f;
#endif
}

// --------------------------------------------------------------- scheduler --
enum StormPreset { STORM_VANILLA = 0, STORM_NONE, STORM_FREQUENT, STORM_UNCOMMON, STORM_RANDOM, STORM_PERMANENT, STORM_PRESET_COUNT };
struct StormPresetInfo { const char* name; bool modStorms; float minSeconds; float maxSeconds; const char* key; const char* label; const char* detail; };
static const StormPresetInfo g_presets[STORM_PRESET_COUNT] = {
    { "Vanilla (the game's own storms only)",             false,   0.0f,    0.0f, "Vanilla",   "Vanilla",   "The game's own storms only, every 2-2.5 hours" },
    { "No storms (the game's own switched off too)",      false,   0.0f,    0.0f, "NoStorms",  "No storms", "No storms at all, the game's own included" },
    { "Frequent (4-9 min of clear sky between storms)",   true,  240.0f,  540.0f, "Frequent",  "Frequent",  "4-9 minutes of clear sky between storms" },
    { "Uncommon (10-30 min of clear sky between storms)", true,  600.0f, 1800.0f, "Uncommon",  "Uncommon",  "10-30 minutes of clear sky between storms" },
    { "Random (0-60 min, can be back to back)",           true,    0.0f, 3600.0f, "Random",    "Random",    "0-60 minutes, storms can come back to back" },
    { "Permanent (a storm that does not end)",            true,    0.0f,    0.0f, "Permanent", "Permanent", "A storm that does not end" },
};
// Used only without a weather signal: a storm's full measured length.
static const float STORM_MEASURED_TOTAL_S = 370.0f;
// A storm that has not reached the player after this long counts as missed
// (outrun, or a place where storms cannot happen). The next one is scheduled
// normally -- never re-fired at once, so storm fronts don't pile up.
static const float STORM_ARRIVAL_TIMEOUT_S = 120.0f;

enum SchedState { SCHED_GAP = 0, SCHED_AWAITING_ARRIVAL, SCHED_IN_STORM };
static int g_preset = STORM_VANILLA;
static SchedState g_sched = SCHED_GAP;
static float g_nextDelay = 0.0f, g_awaitingFor = 0.0f;
static int g_triggers = 0, g_arrived = 0, g_missed = 0;
// Permanent: sandstorm.enter again this long after the last one (the storm's
// own timer runs 300 s from sandstorm.enter, a little before it reaches Max).
static const float STORM_ENTER_REFRESH_S = 200.0f;

static float RollDelay() {
    const StormPresetInfo& p = g_presets[g_preset];
    float t = (float)rand() / (float)RAND_MAX;
    return p.minSeconds + t * (p.maxSeconds - p.minSeconds);
}

// Storm type. storm.trigger runs encounter_system.gsrc: sandstorm.unload,
// one frame, then a Selection node fed on its "random" pin sends either
// sandstorm.load or thunderstorm.load. For a chosen type the mod sends that
// pair itself (the load half a second after the unload) and skips the graph.
enum StormType { TYPE_ANY = 0, TYPE_SAND, TYPE_THUNDER, TYPE_COUNT };
struct StormTypeInfo { const char* key; const char* label; const char* detail; const char* loadEvent; };
static const StormTypeInfo g_types[TYPE_COUNT] = {
    { "Any",     "Any storm",     "The game picks sandstorm or thunderstorm", nullptr },
    { "Sand",    "Sandstorms",    "The mod's storms are sandstorms",          "sandstorm.load" },
    { "Thunder", "Thunderstorms", "The mod's storms are thunderstorms",       "thunderstorm.load" },
};
static int g_stormType = TYPE_ANY;
static int g_wantedType = TYPE_ANY;       // type of the last storm the mod raised
static float g_typedLoadAt = -1.0f;       // game time to send the load half of a typed storm

static void TriggerStorm(const char* why) {
    if (!SendEventMsg) return;
    g_triggers++;
    g_wantedType = g_stormType;
    if (g_stormType == TYPE_ANY) {
        SendEventMsg("storm.trigger");
        LogLine("storm triggered (%s, #%d)", why, g_triggers);
        return;
    }
    SendEventMsg("sandstorm.unload");
    g_typedLoadAt = g_gameTime + 0.5f;
    LogLine("storm triggered (%s, #%d): sandstorm.unload, %s next", why, g_triggers, g_types[g_stormType].loadEvent);
}

// Every frame: the second half of a typed storm.
static void TypedStormTick() {
    if (g_typedLoadAt < 0.0f || g_gameTime < g_typedLoadAt) return;
    g_typedLoadAt = -1.0f;
    if (!SendEventMsg || g_wantedType == TYPE_ANY) return;
    SendEventMsg(g_types[g_wantedType].loadEvent);
    LogLine("sent %s", g_types[g_wantedType].loadEvent);
}

static void StartGap(const char* why) {
    g_sched = SCHED_GAP;
    g_nextDelay = RollDelay();
    LogLine("%s; next storm after %.0f s of clear sky", why, g_nextDelay);
}

static void SchedulerTick(float dt) {
    if (!g_presets[g_preset].modStorms) return;
    bool haveSignal = g_weather.ok;
    bool storm = haveSignal && g_weatherKind == WEATHER_STORM;
    bool local = haveSignal && g_weatherKind == WEATHER_LOCAL;

    if (!haveSignal) {
        // Timed mode is for a build whose weather manager is never found; the
        // main menu and the first load also have no signal, so wait 10 minutes
        // of it before falling back (0.9.3-test2 raised a storm in the menu).
        if (g_worldReadyAt < 0.0f && g_gameTime < 600.0f) return;
        g_nextDelay -= dt;
        if (g_nextDelay > 0.0f) return;
        TriggerStorm("timed mode, no weather signal");
        g_nextDelay = RollDelay() + STORM_MEASURED_TOTAL_S;
        return;
    }

    switch (g_sched) {
    case SCHED_GAP:
        if (storm) {
            g_sched = SCHED_IN_STORM;
            LogLine("a storm is on while waiting; the gap restarts when it ends");
            return;
        }
        // Hold while Max is somewhere a storm can't reach him -- Gastown and
        // the sulfur pits (their own atmosphere holds the storm slot), or a
        // stronghold, interior or camp (no_storm). The storm comes after he
        // walks out instead of being wasted.
        {
            static int lastHold = 0;
            int hold = local ? 1 : (InNoStormArea() ? 2 : 0);
            if (hold != lastHold) {
                if (hold == 1) LogLine("next storm on hold: inside Gastown / the sulfur pits");
                else if (hold == 2) LogLine("next storm on hold: inside a stronghold, interior or camp");
                else LogLine("next storm countdown resumed (%.0f s left)", g_nextDelay);
                lastHold = hold;
            }
            if (hold) return;
        }
        g_nextDelay -= dt;
        if (g_nextDelay > 0.0f) return;
        TriggerStorm(g_presets[g_preset].name);
        g_sched = SCHED_AWAITING_ARRIVAL;
        g_awaitingFor = 0.0f;
        return;

    case SCHED_AWAITING_ARRIVAL:
        if (storm) {
            g_arrived++;
            g_sched = SCHED_IN_STORM;
            LogLine("storm #%d reached the player after %.0f s (type wanted: %s, came: %s)", g_triggers, g_awaitingFor,
                g_types[g_wantedType].key, WeatherName(g_weather.weatherId));
            return;
        }
        g_awaitingFor += dt;
        if (g_awaitingFor >= STORM_ARRIVAL_TIMEOUT_S) {
            g_missed++;
            char why[160];
            snprintf(why, sizeof(why), "storm #%d never reached the player in %.0f s (%s)", g_triggers, STORM_ARRIVAL_TIMEOUT_S,
                local ? "inside a local atmosphere" : "outrun, or a no-storm area");
            StartGap(why);
        }
        return;

    case SCHED_IN_STORM:
        if (!storm) StartGap("storm over");
        return;
    }
}

// ------------------------------------------------------------ game switch --
// The game's own storm switch, in graphs/open_world/encounter_system.gsrc
// (gsr.encounter_system in global/global.blo): the event sandstorm.disable
// adds 1 to a counter, clears the global "storms enabled" flag (which keeps
// the natural storm timer paused) and stops and unloads any storm that is on;
// sandstorm.enable takes 1 off and sets the flag again once the counter is
// back to 0 (at 0 it just sets the flag). Missions use the same pair, so the
// mod keeps exactly one disable of its own outstanding while No storms is
// chosen. A new world (save loaded) may come with the graph started over and
// the counter at 0, or with the old graph and the mod's disable still
// counted; enable, then disable a second later, is net +1 either way.
static const uint64_t ENCOUNTER_SYSTEM_OBJECT_ID = 4252045013ull;
static bool g_modDisabled = false;        // a sandstorm.disable of ours is outstanding
static int g_switchWorld = 0;            // the world the switch was last applied in
static float g_disableAt = -1.0f;         // game time of the second half of the re-apply pair
static void* g_encounterGraph = nullptr;

static void SendGameEvent(const char* msg, const char* why) {
    if (!SendEventMsg) return;
    SendEventMsg(msg);
    LogLine("sent %s (%s)", msg, why);
}

// A different graph object (or the same one back after it was gone) also
// counts as a new world: the weather signal may never drop on a reload.
static void WatchEncounterGraph() {
    static bool seen = false;
    void* graph = FindGameObjectByIdAndRelease(ENCOUNTER_SYSTEM_OBJECT_ID);
    if (graph == g_encounterGraph) return;
    void* processor = nullptr;
    __try { if (graph) processor = *(void**)((uintptr_t)graph + 0xF0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    LogLine("encounter system graph object %p (processor %p, was %p)", graph, processor, g_encounterGraph);
    if (graph && seen) g_worldLoads++;
    if (graph) seen = true;
    g_encounterGraph = graph;
}

// Once a second, with the world loaded.
static void GameSwitchTick() {
    if (!g_weather.ok || g_gameTime - g_weatherAcquiredAt < 5.0f) return;
    WatchEncounterGraph();
    bool want = g_preset == STORM_NONE;
    if (g_disableAt >= 0.0f) {
        if (g_gameTime < g_disableAt) return;
        g_disableAt = -1.0f;
        if (want) { SendGameEvent("sandstorm.disable", "No storms, re-applied in this world"); g_modDisabled = true; }
        return;
    }
    if (want && !g_modDisabled) {
        SendGameEvent("sandstorm.disable", "No storms chosen");
        g_modDisabled = true;
        g_switchWorld = g_worldLoads;
    } else if (want && g_switchWorld != g_worldLoads) {
        SendGameEvent("sandstorm.enable", "new world: first half of the No storms re-apply");
        g_modDisabled = false;
        g_switchWorld = g_worldLoads;
        g_disableAt = g_gameTime + 1.0f;
    } else if (!want && g_modDisabled) {
        SendGameEvent("sandstorm.enable", "No storms left");
        g_modDisabled = false;
    }
}

// ---------------------------------------------------------- endless storm --
// Each storm location ends itself with the CTimeTrigger "sandstorm active
// time" (objectid 753151415 in a00_sandstorm.blo, 2485738685 in
// a00_thunderstorm.blo): one 300 s timer started by sandstorm.enter that
// sends sandstorm.stop when it runs out. CTimeTrigger::UpdatePostSim counts
// down the first float of each 0x20-byte STimer in the vector at +0x120/+0x128
// (bit 0 of +0x140 = running). With Permanent on, the mod tops that countdown
// back up, so the storm never gets its stop. When the timer can't be read
// that way, sandstorm.enter every 200 s restarts it instead (0.9.3-test2,
// confirmed on Steam; it also brings a gust of debris each time).
static const uint64_t STORM_TIMER_IDS[2] = { 753151415ull, 2485738685ull };
static const float STORM_ACTIVE_TIME_S = 300.0f;
static int g_timerHolds = 0;

// The running storm timer's countdown, or null.
static float* RunningStormCountdown(uint64_t id) {
    void* obj = FindGameObjectByIdAndRelease(id);
    if (!obj) return nullptr;
    __try {
        uint8_t* p = (uint8_t*)obj;
        uint8_t* begin = *(uint8_t**)(p + 0x120);
        uint8_t* end = *(uint8_t**)(p + 0x128);
        if (!begin || end - begin != 0x20 || !(p[0x140] & 1)) return nullptr;
        float left = *(float*)begin;
        return left > 0.0f && left <= STORM_ACTIVE_TIME_S ? (float*)begin : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

// Once a second.
static void EndlessStormTick() {
    if (g_preset != STORM_PERMANENT || !g_weather.ok || g_weatherKind != WEATHER_STORM) return;
    for (int i = 0; i < 2; i++) {
        float* left = RunningStormCountdown(STORM_TIMER_IDS[i]);
        if (!left) continue;
        g_enterRefresh = 0.0f;
        float was = *left;
        if (was >= STORM_ACTIVE_TIME_S - 30.0f) return;
        __try { *left = STORM_ACTIVE_TIME_S; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        if (++g_timerHolds <= 3 || g_timerHolds % 20 == 0)
            LogLine("Permanent: storm timer %llu topped up from %.0f s to %.0f s left (%d times so far)", STORM_TIMER_IDS[i], was, STORM_ACTIVE_TIME_S, g_timerHolds);
        return;
    }
    g_enterRefresh += 1.0f;
    if (g_enterRefresh < STORM_ENTER_REFRESH_S) return;
    g_enterRefresh = 0.0f;
    SendGameEvent("sandstorm.enter", "Permanent, storm timer not readable");
}

// ------------------------------------------------------------------- wind --
// The game's wind is a block of the CLandscapeManager singleton at +0x1697C
// that animations, vegetation, effects, flames, lights, scripts and the dust
// devil spawners all read: [0..2] direction, [3] strength, [4] factor for
// effects, [5] factor for physics (CGameModule::GetWindVelocityEffects /
// ...Physics: direction * [3] * [4] or [5]; CStormDebrisSpawner uses the
// physics one). The mod scales [3]. Who writes it is not known yet, so the
// mod keeps the last value the game wrote as the base, re-applies its factor
// every frame and logs how often the game writes it back.
static void** g_landscapeGlobal = nullptr;
static const int WIND_BLOCK = 0x1697C;
static const float g_windLevels[5] = { 0.0f, 0.5f, 1.0f, 2.0f, 4.0f };
static const char* g_windLevelText[5] = { "Calm (no wind)", "Half the wind", "Game default", "Twice the wind", "Four times the wind" };
static int g_windLevel = 2;
static float g_windBase = 0.0f, g_windWritten = -1.0f;
static bool g_windHasBase = false;
static int g_windGameWrites = 0, g_windModWrites = 0;

static int g_envUpdates = 0, g_envWindChanges = 0;
static void ApplyWind(float* w);

// CLandscapeManager::UpdateEnvironmentPresets runs the environment preset
// manager (+0x162C8; the wind block is its +0x6B4) every frame. The mod
// scales the wind right after it, so everything that reads the wind later in
// the frame sees the mod's value. 0.9.3-test5 wrote it from the player's
// update instead: it held on Steam but not on GOG (the readers there ran
// between the game's write and the mod's).
static void (*EnvUpdate_orig)(void* self, float dt) = nullptr;
static void EnvUpdate_hook(void* self, float dt) {
    float before = -1.0f;
    float* w = nullptr;
    __try { w = (float*)((uint8_t*)self + WIND_BLOCK + 12); before = *w; } __except (EXCEPTION_EXECUTE_HANDLER) { w = nullptr; }
    EnvUpdate_orig(self, dt);
    g_envUpdates++;
    if (!w) return;
    __try { if (*w != before) g_envWindChanges++; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    ApplyWind(w);
}

static float* WindStrength() {
    if (!g_landscapeGlobal) return nullptr;
    __try {
        uint8_t* lm = (uint8_t*)*g_landscapeGlobal;
        return lm ? (float*)(lm + WIND_BLOCK + 12) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

// Every frame, from the player's update: only when the environment update
// could not be hooked.
static void WindTick() {
    if (EnvUpdate_orig) return;
    float* w = WindStrength();
    if (w) ApplyWind(w);
}

static void ApplyWind(float* w) {
    __try {
        float now = *w;
        if (!g_windHasBase || now != g_windWritten) {      // the game set it (or first look)
            if (g_windHasBase && g_windWritten >= 0.0f) g_windGameWrites++;
            g_windBase = now; g_windHasBase = true; g_windWritten = -1.0f;
        }
        if (g_windLevel == 2) return;
        float want = g_windBase * g_windLevels[g_windLevel];
        if (now != want) { *w = want; g_windModWrites++; }
        g_windWritten = want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// Once a second: every 10 s, the block and how often the game wrote it back.
static void WindLogTick() {
    static int clock = 0;
    if (++clock < 10 || !g_landscapeGlobal) return;
    clock = 0;
    float* w = WindStrength();
    if (!w) return;
    __try {
        const float* b = w - 3;
        LogLine("wind: direction %.2f %.2f %.2f, strength %.3f (game %.3f, level %d), effects x%.2f, physics x%.2f, next %.2f %.2f | game rewrote it %d times, mod %d times in 10 s; environment updates %d, wind changed inside %d",
            b[0], b[1], b[2], b[3], g_windBase, g_windLevel + 1, b[4], b[5], b[6], b[7], g_windGameWrites, g_windModWrites, g_envUpdates, g_envWindChanges);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_windGameWrites = g_windModWrites = g_envUpdates = g_envWindChanges = 0;
}

// ------------------------------------------------------------ time of day --
// CEnvironmentPresetTimeOfDayManager (the weather manager above) plays the day
// as sequences; the hour (+0x564, 0..24) is read back from the day cycle's
// playhead. SetCurrentTimeOfDay(hour) moves every sequence there: it is where
// the missions' SetTimeOfDay graph node ends (CWorldTime::SetTimeOfDay ->
// SetTOD callback). SetFps(factor) sets the sequences' speed to frames /
// (day length +0x540 in real minutes * 60) * factor; the game calls it with 1
// after every weather change and with its fade speed in one event. The day
// length goes into the save, so the mod leaves it alone and scales the factor
// instead. A factor of 0 does not hold it: the sequence's fps setter
// (0x140560E50) turns fps <= 0 into 30 fps, which runs the day at about 2.5
// hours a second. A held hour uses a tiny factor instead (one game hour every
// ~35 real days). Timelapses move the hour themselves (+0x578 on) and are
// left alone. Offsets the same in the Steam dump.
static const int TOD_HOUR = 0x564, TOD_DAY_MINUTES = 0x540, TOD_TIMELAPSE = 0x578;
static const int TIME_HOURS = 7;
static const float g_timeHours[TIME_HOURS] = { 6.0f, 9.0f, 12.0f, 15.0f, 18.0f, 21.0f, 0.0f };
static const char* g_timeHourText[TIME_HOURS] = { "06:00, dawn", "09:00, morning", "12:00, noon", "15:00, afternoon",
    "18:00, sunset", "21:00, evening", "00:00, midnight" };
static const int CLOCK_LEVELS = 6, CLOCK_GAME_LEVEL = 2;
static const float g_clockSpeeds[CLOCK_LEVELS] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 10.0f };
static const char* g_clockText[CLOCK_LEVELS] = { "A quarter of the game's speed", "Half the game's speed", "Game default",
    "Twice as fast", "Four times as fast", "Ten times as fast" };
static int g_timeChoice = 0;              // 0 = the game's clock, 1..TIME_HOURS = that hour, held
static int g_clockLevel = CLOCK_GAME_LEVEL;

typedef void (*SetFpsFn)(void* mgr, float factor);
typedef void (*SetTimeOfDayFn)(void* mgr, float hour);
static SetFpsFn SetFps_orig = nullptr;
static SetTimeOfDayFn SetCurrentTimeOfDay = nullptr;
static float g_gameFpsFactor = 1.0f;      // the last factor the game asked for
static volatile bool g_timeFpsDirty = false, g_timeHourDirty = false;
static void* g_timeMgrSeen = nullptr;
static int g_timeWorldSeen = -1;
static float g_timeWorldWait = -1.0f;     // seconds left before a new world gets the held hour
static int g_gameFpsCalls = 0;

static const float CLOCK_HOLD_FACTOR = 1e-4f;   // must stay > 0, see above
static float g_timeVerify = -1.0f;        // seconds left before the hour is logged again after a change
static float ClockFactor() { return g_timeChoice ? CLOCK_HOLD_FACTOR : g_clockSpeeds[g_clockLevel]; }
static bool TimeAvailable() { return SetFps_orig != nullptr; }

static void SetFps_hook(void* mgr, float factor) {
    g_gameFpsFactor = factor;
    if (WS_DEV && g_gameFpsCalls < 40) LogLine("time: the game set the clock factor %.3f (mod x%.2f)", factor, ClockFactor());
    g_gameFpsCalls++;
    SetFps_orig(mgr, factor * ClockFactor());
}

static float ReadHour(void* mgr) {
    __try { return *(float*)((uint8_t*)mgr + TOD_HOUR); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1.0f; }
}

// From the manager's own per-frame update, before it runs.
static void TimeOfDayTick(void* mgr, float dt) {
    if (!TimeAvailable()) return;
    if (mgr != g_timeMgrSeen || g_worldLoads != g_timeWorldSeen) {
        g_timeMgrSeen = mgr; g_timeWorldSeen = g_worldLoads;
        g_timeWorldWait = 3.0f;
        __try {
            LogLine("time: weather manager %p, hour %.2f, day length %.1f real minutes, timelapse %s", mgr, ReadHour(mgr),
                *(float*)((uint8_t*)mgr + TOD_DAY_MINUTES), *((uint8_t*)mgr + TOD_TIMELAPSE) ? "on" : "off");
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (g_timeWorldWait > 0.0f) {
        g_timeWorldWait -= dt;
        if (g_timeWorldWait > 0.0f) return;
        g_timeFpsDirty = true;
        if (g_timeChoice) g_timeHourDirty = true;
    }
    if (g_timeFpsDirty) {
        g_timeFpsDirty = false;
        SetFps_orig(mgr, g_gameFpsFactor * ClockFactor());
        LogLine("time: clock factor %.3f x %g, hour %.2f", g_gameFpsFactor, ClockFactor(), ReadHour(mgr));
    }
    if (g_timeHourDirty && g_timeChoice && SetCurrentTimeOfDay) {
        bool timelapse = true;
        __try { timelapse = *((uint8_t*)mgr + TOD_TIMELAPSE) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (timelapse) return;                      // the game is moving the hour itself; try again next frame
        g_timeHourDirty = false;
        float before = ReadHour(mgr), want = g_timeHours[g_timeChoice - 1];
        SetCurrentTimeOfDay(mgr, want);
        LogLine("time: hour %.2f -> %.2f (asked %.2f), clock held", before, ReadHour(mgr), want);
        g_timeVerify = 2.0f;
    }
    if (g_timeVerify > 0.0f) {
        g_timeVerify -= dt;
        if (g_timeVerify <= 0.0f) LogLine("time: hour %.3f two seconds later (choice %d)", ReadHour(mgr), g_timeChoice);
    }
#if WS_DEV
    static float logClock = 0.0f;
    logClock += dt;
    if (logClock >= 30.0f) {
        logClock = 0.0f;
        LogLine("time: hour %.3f, choice %d, clock level %d, game factor %.3f (%d game calls)", ReadHour(mgr), g_timeChoice, g_clockLevel + 1,
            g_gameFpsFactor, g_gameFpsCalls);
    }
#endif
}

// ------------------------------------------------------------ dust devils --
// The three CStormDebrisSpawner of global/environment_presets.blo. Offsets
// from CStormDebrisSpawner::SetProperties / UpdatePostSim / HandleEvent
// (GOG; the same in the Steam dump), relative to the object the world lookup
// returns. A new object is checked against plausible values before anything
// is written; its own values are kept as the "game default" of every factor.
//   +0x178 enabled (Enable(bool), vtable +0x130; enable/disable events)
//   +0x179 started (start/stop events; nothing spawns while 0)
//   +0x1D0 seconds of wind above the minimum, towards the next attempt
// How they come (UpdatePostSim): while the wind speed is at least
// min_wind_velocity the +0x1D0 clock runs (it drains otherwise); once it
// passes a delay rolled in [spawn_delay_min, spawn_delay_max] (plus a cooldown
// rolled in [spawn_cooldown_min, max] after a spawn) the spawner rolls
// spawn_probability, and spawns if fewer than max_objects are alive. Each one
// lives despawn_time seconds or until it is despawn_distance away.
// sandstorm.disable (No storms) also disables the Large and Huge spawners and
// sandstorm.stop stops all three; with dust devils on, the mod switches them
// back on while its own disable is out.
enum DustField { DF_DELAY_MIN, DF_DELAY_MAX, DF_DESPAWN_DIST, DF_WIND, DF_DESPAWN_TIME, DF_SPAWN_DIST, DF_RADIUS_X, DF_RADIUS_Z,
    DF_COOLDOWN_MIN, DF_COOLDOWN_MAX, DF_PROB, DF_FLOAT_COUNT };
static const int g_dustFieldOffset[DF_FLOAT_COUNT] = { 0x1D4, 0x1D8, 0x1E0, 0x1E4, 0x1F0, 0x1F8, 0x1FC, 0x200, 0x240, 0x244, 0x248 };
struct DustParams { float f[DF_FLOAT_COUNT]; int maxObjects; };
static const int DD_ENABLED = 0x178, DD_STARTED = 0x179, DD_WIND_CLOCK = 0x1D0, DD_MAX = 0x1E8, DD_ENABLE_VSLOT = 0x130;
// SpawnRandomObject (on the full object, 0x10 before this one): the spawned
// objects are a vector at +0x180/+0x188 (0x18 each), and nothing spawns while
// the list of objects it can spawn (+0x1B0/+0x1B8, 4 bytes each) is empty.
static const int DD_SPAWNED = 0x180, DD_TEMPLATES = 0x1B0;
static const float DD_OFF_WIND = 1.0e9f;

struct DustDevilSpawner { const char* name; uint64_t id; void* obj; bool valid; DustParams game; };
enum { DD_SMALL = 0, DD_LARGE, DD_HUGE };
static DustDevilSpawner g_devils[3] = {
    { "DustDevilsSpawner",      1688681538ull, nullptr, false, {} },
    { "DustDevilsSpawnerLarge", 1045054667ull, nullptr, false, {} },
    { "DustDevilsSpawnerHuge",  3236420454ull, nullptr, false, {} },
};
static bool g_dustDevils = true;

// The tuning factors, Ctrl+Numpad 1..7: each press goes one level up and
// wraps from the highest back to the lowest. Ctrl+Numpad 0: all back to the
// game's own values.
enum DustFactor { FAC_WIND = 0, FAC_RHYTHM, FAC_COUNT, FAC_LIFETIME, FAC_DISTANCE, FAC_COOLDOWN, FAC_SIZE, FAC_TOTAL };
struct DustFactorInfo { const char* key; const char* label; int levels; int gameLevel; const char* levelText[5]; };
static const DustFactorInfo g_factors[FAC_TOTAL] = {
    { "Wind",     "Wind they need", 5, 2, { "Only in very strong wind", "Strong wind", "Game default", "Light wind too", "Even with no wind" } },
    { "Rhythm",   "Rhythm",         5, 2, { "Very rare (x4 slower)", "Rare (x2 slower)", "Game default", "Often (x2 faster)", "Very often (x4 faster)" } },
    { "Count",    "How many",       5, 2, { "A third", "Two thirds", "Game default", "Twice as many", "Four times as many" } },
    { "Lifetime", "How long they last", 5, 2, { "A quarter", "Half", "Game default", "Twice as long", "Four times as long" } },
    { "Distance", "How far away",   5, 2, { "Very close (x0.25)", "Close (x0.5)", "Game default", "Far (x2)", "Very far (x4)" } },
    { "Cooldown", "Pause after one", 5, 1, { "None", "Game default (0-1 s)", "1-5 s", "5-15 s", "15-30 s" } },
    { "Size",     "Size",           4, 1, { "Small only", "Game default (all sizes)", "Large and huge", "Huge only" } },
};
static int g_factorLevel[FAC_TOTAL] = { 2, 2, 2, 2, 2, 1, 1 };
static const float g_windMul[5] = { 2.0f, 1.5f, 1.0f, 0.5f, 0.0f };
static const float g_delayMul[5] = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f };
static const float g_probMul[5] = { 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
static const float g_countMul[5] = { 0.34f, 0.67f, 1.0f, 2.0f, 4.0f };
static const float g_lifeMul[5] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
static const float g_distMul[5] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
static const float g_cooldown[5][2] = { { 0.0f, 0.0f }, { -1.0f, -1.0f }, { 1.0f, 5.0f }, { 5.0f, 15.0f }, { 15.0f, 30.0f } };   // -1 = game's

static bool SpawnerInSize(int which) {
    switch (g_factorLevel[FAC_SIZE]) {
    case 0: return which == DD_SMALL;
    case 2: return which != DD_SMALL;
    case 3: return which == DD_HUGE;
    }
    return true;
}

static DustParams DustTarget(const DustDevilSpawner& d, int which) {
    DustParams t = d.game;
    if (!g_dustDevils || !SpawnerInSize(which)) { t.f[DF_PROB] = 0.0f; t.f[DF_WIND] = DD_OFF_WIND; return t; }
    t.f[DF_WIND] *= g_windMul[g_factorLevel[FAC_WIND]];
    t.f[DF_DELAY_MIN] *= g_delayMul[g_factorLevel[FAC_RHYTHM]];
    t.f[DF_DELAY_MAX] *= g_delayMul[g_factorLevel[FAC_RHYTHM]];
    t.f[DF_PROB] *= g_probMul[g_factorLevel[FAC_RHYTHM]];
    if (t.f[DF_PROB] > 1.0f) t.f[DF_PROB] = 1.0f;
    t.maxObjects = (int)(d.game.maxObjects * g_countMul[g_factorLevel[FAC_COUNT]] + 0.5f);
    if (t.maxObjects < 1) t.maxObjects = 1;
    t.f[DF_DESPAWN_TIME] *= g_lifeMul[g_factorLevel[FAC_LIFETIME]];
    float dist = g_distMul[g_factorLevel[FAC_DISTANCE]];
    t.f[DF_SPAWN_DIST] *= dist; t.f[DF_RADIUS_X] *= dist; t.f[DF_RADIUS_Z] *= dist; t.f[DF_DESPAWN_DIST] *= dist;
    const float* cd = g_cooldown[g_factorLevel[FAC_COOLDOWN]];
    if (cd[0] >= 0.0f) { t.f[DF_COOLDOWN_MIN] = cd[0]; t.f[DF_COOLDOWN_MAX] = cd[1]; }
    return t;
}

static void DustDevilCounts(uint8_t* p, int* alive, int* templates) {
    *alive = *templates = -1;
    __try {
        uint8_t* b = *(uint8_t**)(p + DD_SPAWNED); uint8_t* e = *(uint8_t**)(p + DD_SPAWNED + 8);
        if (e >= b && e - b < 0x10000) *alive = (int)((e - b) / 0x18);
        b = *(uint8_t**)(p + DD_TEMPLATES); e = *(uint8_t**)(p + DD_TEMPLATES + 8);
        if (e >= b && e - b < 0x10000) *templates = (int)((e - b) / 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool DustTuned() {
    for (int i = 0; i < FAC_TOTAL; i++) if (g_factorLevel[i] != g_factors[i].gameLevel) return true;
    return false;
}

static bool ReadDustDevil(uint8_t* p, DustParams* out, uint8_t* enabled, uint8_t* started, float* windClock) {
    __try {
        for (int i = 0; i < DF_FLOAT_COUNT; i++) out->f[i] = *(float*)(p + g_dustFieldOffset[i]);
        out->maxObjects = *(int*)(p + DD_MAX);
        *enabled = p[DD_ENABLED]; *started = p[DD_STARTED]; *windClock = *(float*)(p + DD_WIND_CLOCK);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static void WriteDustDevil(uint8_t* p, const DustParams& v) {
    __try {
        for (int i = 0; i < DF_FLOAT_COUNT; i++) *(float*)(p + g_dustFieldOffset[i]) = v.f[i];
        *(int*)(p + DD_MAX) = v.maxObjects;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool SameParams(const DustParams& a, const DustParams& b) {
    return memcmp(a.f, b.f, sizeof(a.f)) == 0 && a.maxObjects == b.maxObjects;
}

static bool PlausibleSpawner(const DustParams& v, uint8_t enabled, uint8_t started) {
    return v.f[DF_PROB] > 0.0f && v.f[DF_PROB] <= 1.0f && v.f[DF_WIND] > 0.0f && v.f[DF_WIND] < 50.0f && v.maxObjects >= 1 && v.maxObjects <= 64
        && v.f[DF_DELAY_MIN] >= 0.0f && v.f[DF_DELAY_MAX] >= v.f[DF_DELAY_MIN] && v.f[DF_DELAY_MAX] < 1000.0f
        && v.f[DF_DESPAWN_TIME] > 0.0f && v.f[DF_DESPAWN_TIME] < 10000.0f && v.f[DF_SPAWN_DIST] >= 0.0f && v.f[DF_SPAWN_DIST] < 10000.0f
        && v.f[DF_DESPAWN_DIST] > 0.0f && v.f[DF_DESPAWN_DIST] < 100000.0f && v.f[DF_COOLDOWN_MIN] >= 0.0f && v.f[DF_COOLDOWN_MAX] < 1000.0f
        && enabled <= 1 && started <= 1;
}

// CStormDebrisSpawner::Enable(true) through the vtable, only if the function
// there is the one expected: test dl,dl / je / cmp byte [rcx+0x178],0.
static bool EnableSpawner(uint8_t* p) {
    typedef void (*EnableFn)(void* self, bool on);
    __try {
        const uint8_t* fn = *(const uint8_t**)(*(uint8_t**)p + DD_ENABLE_VSLOT);
        if (!(fn[0] == 0x84 && fn[1] == 0xD2 && fn[4] == 0x80 && fn[5] == 0xB9 && *(const uint32_t*)(fn + 6) == (uint32_t)DD_ENABLED)) return false;
        ((EnableFn)fn)(p, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Once a second, with the world loaded.
static void DustDevilTick() {
    if (!g_weather.ok) return;
    static float windLogClock = 0.0f;
    bool logWind = (windLogClock += 1.0f) >= 30.0f;
    if (logWind) windLogClock = 0.0f;
    char windText[400] = "";
    for (int which = 0; which < 3; which++) {
        DustDevilSpawner& d = g_devils[which];
        uint8_t* p = (uint8_t*)FindGameObjectByIdAndRelease(d.id);
        if (!p) continue;
        DustParams now; uint8_t enabled, started; float windClock;
        if (!ReadDustDevil(p, &now, &enabled, &started, &windClock)) continue;
        if (p != d.obj) {
            d.obj = p;
            d.valid = PlausibleSpawner(now, enabled, started);
            if (d.valid) d.game = now;
            LogLine("dust devils: %s at %p: probability %g, min wind %g, delay %g-%g s, cooldown %g-%g s, max %d, lifetime %g s, distance %g (radius %g x %g, gone at %g), enabled %d, started %d -> %s",
                d.name, p, now.f[DF_PROB], now.f[DF_WIND], now.f[DF_DELAY_MIN], now.f[DF_DELAY_MAX], now.f[DF_COOLDOWN_MIN], now.f[DF_COOLDOWN_MAX],
                now.maxObjects, now.f[DF_DESPAWN_TIME], now.f[DF_SPAWN_DIST], now.f[DF_RADIUS_X], now.f[DF_RADIUS_Z], now.f[DF_DESPAWN_DIST],
                enabled, started, d.valid ? "OK" : "unexpected values, left alone");
        }
        if (!d.valid) continue;
        DustParams want = DustTarget(d, which);
        if (!SameParams(now, want)) {
            WriteDustDevil(p, want);
            LogLine("dust devils: %s set: probability %g, min wind %g, delay %g-%g s, cooldown %g-%g s, max %d, lifetime %g s, distance %g, gone at %g",
                d.name, want.f[DF_PROB], want.f[DF_WIND], want.f[DF_DELAY_MIN], want.f[DF_DELAY_MAX], want.f[DF_COOLDOWN_MIN], want.f[DF_COOLDOWN_MAX],
                want.maxObjects, want.f[DF_DESPAWN_TIME], want.f[DF_SPAWN_DIST], want.f[DF_DESPAWN_DIST]);
        }
        if (logWind) {
            int alive, templates;
            DustDevilCounts(p, &alive, &templates);
            size_t l = strlen(windText);
            snprintf(windText + l, sizeof(windText) - l, "%s%s %.1f s (%s, %s, %d alive, %d kinds)", l ? ", " : "", which == DD_SMALL ? "small" : which == DD_LARGE ? "large" : "huge",
                windClock, enabled ? "enabled" : "disabled", started ? "started" : "stopped", alive, templates);
        }
        // The game keeps the spawners off at times (No storms, and e.g. on a
        // save where storms are still locked: Large/Huge disabled, small one
        // stopped). Tuned by the player, or under the mod's No storms, they
        // are switched on whenever the chosen size includes them.
        if (!g_dustDevils || !SpawnerInSize(which) || !(g_modDisabled || DustTuned())) continue;
        if (!enabled) LogLine("dust devils: %s enabled by the mod: %s", d.name, EnableSpawner(p) ? "done" : "Enable() not as expected, skipped");
        if (!started) {
            __try { p[DD_STARTED] = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
            LogLine("dust devils: %s started by the mod", d.name);
        }
    }
    // the clock grows only while the wind is strong enough for that spawner
    if (WS_DEV && logWind && windText[0] && g_dustDevils) LogLine("dust devils: wind clock %s", windText);
}

// ------------------------------------------------------------- settings --
// WastelandStorms.ini, next to the .asi. Written whenever the preset changes.
void Notice_Init();
void Notice_Show(const char* title, const char* detail, int milliseconds);

static int g_hotkey = VK_F5;
static int g_typeHotkey = VK_F6;
static int g_devilHotkey = VK_F7;
static int g_timeHotkey = VK_F8;
static bool g_startupNotice = true;

static const char* TimeChoiceKey(int choice) {
    static const char* keys[TIME_HOURS + 1] = { "Game", "6", "9", "12", "15", "18", "21", "0" };
    return keys[choice];
}

static void SaveSettings() {
    WritePrivateProfileStringA("WastelandStorms", "Preset", g_presets[g_preset].key, g_iniPath);
    WritePrivateProfileStringA("WastelandStorms", "StormType", g_types[g_stormType].key, g_iniPath);
    WritePrivateProfileStringA("WastelandStorms", "DustDevils", g_dustDevils ? "On" : "Off", g_iniPath);
    char windValue[8];
    snprintf(windValue, sizeof(windValue), "%d", g_windLevel + 1);
    WritePrivateProfileStringA("WastelandStorms", "Wind", windValue, g_iniPath);
    WritePrivateProfileStringA("WastelandStorms", "TimeOfDay", TimeChoiceKey(g_timeChoice), g_iniPath);
    snprintf(windValue, sizeof(windValue), "%d", g_clockLevel + 1);
    WritePrivateProfileStringA("WastelandStorms", "ClockSpeed", windValue, g_iniPath);
    for (int i = 0; i < FAC_TOTAL; i++) {
        char key[48], value[8];
        snprintf(key, sizeof(key), "DustDevil%s", g_factors[i].key);
        snprintf(value, sizeof(value), "%d", g_factorLevel[i] + 1);
        WritePrivateProfileStringA("WastelandStorms", key, value, g_iniPath);
    }
}

static int ReadKey(const char* name, const char* def) {
    char buf[32];
    GetPrivateProfileStringA("WastelandStorms", name, def, buf, sizeof(buf), g_iniPath);
    int key = (int)strtol(buf, nullptr, 0);
    return key > 0 && key < 256 ? key : (int)strtol(def, nullptr, 0);
}

static void LoadSettings() {
    char buf[64];
    GetPrivateProfileStringA("WastelandStorms", "Preset", "Vanilla", buf, sizeof(buf), g_iniPath);
    for (int i = 0; i < STORM_PRESET_COUNT; i++)
        if (_stricmp(buf, g_presets[i].key) == 0) g_preset = i;
    if (_stricmp(buf, "Off") == 0) g_preset = STORM_VANILLA;      // the name up to 0.9.2
    GetPrivateProfileStringA("WastelandStorms", "StormType", "Any", buf, sizeof(buf), g_iniPath);
    for (int i = 0; i < TYPE_COUNT; i++)
        if (_stricmp(buf, g_types[i].key) == 0) g_stormType = i;
    g_hotkey = ReadKey("Hotkey", "0x74");
    g_typeHotkey = ReadKey("StormTypeHotkey", "0x75");
    g_devilHotkey = ReadKey("DustDevilsHotkey", "0x76");
    GetPrivateProfileStringA("WastelandStorms", "DustDevils", "On", buf, sizeof(buf), g_iniPath);
    g_dustDevils = _stricmp(buf, "Off") != 0;
    g_windLevel = GetPrivateProfileIntA("WastelandStorms", "Wind", 3, g_iniPath) - 1;
    if (g_windLevel < 0 || g_windLevel > 4) g_windLevel = 2;
    g_timeHotkey = ReadKey("TimeHotkey", "0x77");
    GetPrivateProfileStringA("WastelandStorms", "TimeOfDay", "Game", buf, sizeof(buf), g_iniPath);
    for (int i = 0; i <= TIME_HOURS; i++)
        if (_stricmp(buf, TimeChoiceKey(i)) == 0) g_timeChoice = i;
    g_clockLevel = GetPrivateProfileIntA("WastelandStorms", "ClockSpeed", CLOCK_GAME_LEVEL + 1, g_iniPath) - 1;
    if (g_clockLevel < 0 || g_clockLevel >= CLOCK_LEVELS) g_clockLevel = CLOCK_GAME_LEVEL;
    for (int i = 0; i < FAC_TOTAL; i++) {
        char key[48];
        snprintf(key, sizeof(key), "DustDevil%s", g_factors[i].key);
        int level = GetPrivateProfileIntA("WastelandStorms", key, g_factors[i].gameLevel + 1, g_iniPath) - 1;
        g_factorLevel[i] = level >= 0 && level < g_factors[i].levels ? level : g_factors[i].gameLevel;
    }
    g_startupNotice = GetPrivateProfileIntA("WastelandStorms", "StartupNotice", 1, g_iniPath) != 0;
    // write a complete, commented file the first time
    if (GetFileAttributesA(g_iniPath) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = nullptr;
        if (fopen_s(&f, g_iniPath, "w") == 0 && f) {
            fprintf(f,
                "; Wasteland Storms settings. The preset is also changed in game with the hotkey.\n"
                "[WastelandStorms]\n"
                "; Vanilla, NoStorms, Frequent, Uncommon, Random or Permanent\n"
                "Preset=%s\n"
                "; Any (the game picks), Sand or Thunder: the type of the storms the mod raises\n"
                "StormType=%s\n"
                "; On or Off: the small whirlwinds that roam the desert in strong wind\n"
                "DustDevils=%s\n"
                "; Key that cycles the presets, as a Windows virtual-key code (0x74 = F5, 0x75 = F6, ...)\n"
                "Hotkey=0x%02X\n"
                "; Key that cycles the storm type\n"
                "StormTypeHotkey=0x%02X\n"
                "; Key that switches the dust devils on and off\n"
                "DustDevilsHotkey=0x%02X\n"
                "; Show the current preset on screen when the game starts (1 = yes, 0 = no)\n"
                "StartupNotice=%d\n"
                "; Dust devil tuning, also changed in game with Ctrl+Numpad 1-7 (Ctrl+Numpad 0 = all back to the game's own).\n"
                "; Levels 1-5, the game's own in brackets. Wind they need (Ctrl+Num1): 1 very strong .. [3] .. 5 even none\n"
                "DustDevilWind=%d\n"
                "; Rhythm (Ctrl+Num2): 1 very rare .. [3] .. 5 very often\n"
                "DustDevilRhythm=%d\n"
                "; How many at once (Ctrl+Num3): 1 a third .. [3] .. 5 four times as many\n"
                "DustDevilCount=%d\n"
                "; How long they last (Ctrl+Num4): 1 a quarter .. [3] .. 5 four times as long\n"
                "DustDevilLifetime=%d\n"
                "; How far away (Ctrl+Num5): 1 very close .. [3] .. 5 very far\n"
                "DustDevilDistance=%d\n"
                "; Pause after one (Ctrl+Num6): 1 none, [2] 0-1 s, 3 1-5 s, 4 5-15 s, 5 15-30 s\n"
                "DustDevilCooldown=%d\n"
                "; Size (Ctrl+Num7): 1 small only, [2] all sizes, 3 large and huge, 4 huge only\n"
                "DustDevilSize=%d\n"
                "; The game's wind (Ctrl+Num8): 1 calm, 2 half, [3] the game's own, 4 twice, 5 four times\n"
                "Wind=%d\n"
                "; Time of day (F8): Game (the game's own clock) or an hour the clock is held at: 6, 9, 12, 15, 18, 21 or 0\n"
                "TimeOfDay=%s\n"
                "; Clock speed (Ctrl+Num9, which also lets a held hour run on): 1 a quarter, 2 half, [3] the game's own, 4 twice, 5 four times, 6 ten times\n"
                "ClockSpeed=%d\n"
                "; Key that cycles the time of day\n"
                "TimeHotkey=0x%02X\n", g_presets[g_preset].key, g_types[g_stormType].key, g_dustDevils ? "On" : "Off",
                g_hotkey, g_typeHotkey, g_devilHotkey, g_startupNotice ? 1 : 0,
                g_factorLevel[FAC_WIND] + 1, g_factorLevel[FAC_RHYTHM] + 1, g_factorLevel[FAC_COUNT] + 1, g_factorLevel[FAC_LIFETIME] + 1,
                g_factorLevel[FAC_DISTANCE] + 1, g_factorLevel[FAC_COOLDOWN] + 1, g_factorLevel[FAC_SIZE] + 1, g_windLevel + 1,
                TimeChoiceKey(g_timeChoice), g_clockLevel + 1, g_timeHotkey);
            fclose(f);
        }
    }
    LogLine("settings: game wind level %d", g_windLevel + 1);
    LogLine("settings: time of day %s, clock speed level %d, time hotkey 0x%02X", TimeChoiceKey(g_timeChoice), g_clockLevel + 1, g_timeHotkey);
    LogLine("settings: dust devil levels wind %d, rhythm %d, count %d, lifetime %d, distance %d, cooldown %d, size %d",
        g_factorLevel[0] + 1, g_factorLevel[1] + 1, g_factorLevel[2] + 1, g_factorLevel[3] + 1, g_factorLevel[4] + 1, g_factorLevel[5] + 1, g_factorLevel[6] + 1);
    LogLine("settings: preset %s, storm type %s, dust devils %s, hotkeys 0x%02X / 0x%02X / 0x%02X, startup notice %s", g_presets[g_preset].key,
        g_types[g_stormType].key, g_dustDevils ? "on" : "off", g_hotkey, g_typeHotkey, g_devilHotkey, g_startupNotice ? "on" : "off");
}

// The game's own storm-alert banner when the HUD hooks are in; the overlay
// box otherwise (e.g. a build where those two signatures are not found).
// Notices are drawn by the mod itself (notice.cpp) with the game's own UI
// font. Pushing them into the game's HUD queue was tried (0.3/0.4): the only
// banner that fits is the storm alert, which plays its own sound and effect,
// and a banner of ours of that type also kept later real storm alerts off
// the screen. So the game's HUD is left completely alone.
static void ShowNotice(const char* title, const char* detail, float seconds) {
    Notice_Show(title, detail, (int)(seconds * 1000.0f));
}

static void ShowPresetNotice(int ms) {
    char title[96];
    snprintf(title, sizeof(title), "Wasteland Storms: %s", g_presets[g_preset].label);
    ShowNotice(title, g_presets[g_preset].detail, ms / 1000.0f);
}

static void CycleStormType() {
    g_stormType = (g_stormType + 1) % TYPE_COUNT;
    SaveSettings();
    char title[96];
    snprintf(title, sizeof(title), "Wasteland Storms: %s", g_types[g_stormType].label);
    ShowNotice(title, g_types[g_stormType].detail, 4.0f);
    LogLine("storm type: %s", g_types[g_stormType].key);
}

static void ToggleDustDevils() {
    g_dustDevils = !g_dustDevils;
    SaveSettings();
    ShowNotice(g_dustDevils ? "Wasteland Storms: Dust devils on" : "Wasteland Storms: Dust devils off",
        g_dustDevils ? "Ctrl+Numpad 1-7 tune them, Ctrl+Numpad 0 resets" : "No whirlwinds in the desert", 4.0f);
    LogLine("dust devils: %s", g_dustDevils ? "on" : "off");
}

static void StepDustFactor(int f) {
    g_factorLevel[f] = (g_factorLevel[f] + 1) % g_factors[f].levels;
    SaveSettings();
    char title[96];
    snprintf(title, sizeof(title), "Dust devils: %s %d/%d", g_factors[f].label, g_factorLevel[f] + 1, g_factors[f].levels);
    ShowNotice(title, g_factors[f].levelText[g_factorLevel[f]], 3.0f);
    LogLine("dust devils: %s level %d (%s)", g_factors[f].key, g_factorLevel[f] + 1, g_factors[f].levelText[g_factorLevel[f]]);
}

static void ResetDustFactors() {
    for (int i = 0; i < FAC_TOTAL; i++) g_factorLevel[i] = g_factors[i].gameLevel;
    g_windLevel = 2;
    if (g_clockLevel != CLOCK_GAME_LEVEL) { g_clockLevel = CLOCK_GAME_LEVEL; g_timeFpsDirty = true; }
    SaveSettings();
    ShowNotice("Dust devils, wind and clock: game default", "Every setting back to the game's own", 3.0f);
    LogLine("dust devils, wind and clock speed: all back to the game's own");
}

static void CycleTimeOfDay() {
    if (!TimeAvailable()) { ShowNotice("Wasteland Storms: time of day", "Not available on this game version", 3.0f); return; }
    g_timeChoice = (g_timeChoice + 1) % (TIME_HOURS + 1);
    if (g_timeChoice && !SetCurrentTimeOfDay) g_timeChoice = 0;     // only holding the clock is possible
    g_timeFpsDirty = true;
    g_timeHourDirty = g_timeChoice != 0;
    SaveSettings();
    if (g_timeChoice) {
        char title[64];
        snprintf(title, sizeof(title), "Time of day: %s", g_timeHourText[g_timeChoice - 1]);
        ShowNotice(title, "The clock is held at this hour (Ctrl+Numpad 9 lets it run)", 3.0f);
    } else {
        char detail[96];
        snprintf(detail, sizeof(detail), "The clock runs again: %s (Ctrl+Numpad 9)", g_clockText[g_clockLevel]);
        ShowNotice("Time of day: the game's clock", detail, 3.0f);
    }
    LogLine("time: choice %s", TimeChoiceKey(g_timeChoice));
}

static void StepClockSpeed() {
    if (!TimeAvailable()) { ShowNotice("Wasteland Storms: clock speed", "Not available on this game version", 3.0f); return; }
    g_clockLevel = (g_clockLevel + 1) % CLOCK_LEVELS;
    bool released = g_timeChoice != 0;   // a held hour: the clock runs on from it at the new speed
    g_timeChoice = 0;
    g_timeHourDirty = false;
    g_timeFpsDirty = true;
    SaveSettings();
    char title[64], detail[96];
    snprintf(title, sizeof(title), "Clock speed %d/%d", g_clockLevel + 1, CLOCK_LEVELS);
    snprintf(detail, sizeof(detail), released ? "%s, from the hour you held" : "%s", g_clockText[g_clockLevel]);
    ShowNotice(title, detail, 3.0f);
    LogLine("time: clock speed level %d (%s)%s", g_clockLevel + 1, g_clockText[g_clockLevel], released ? ", held hour released" : "");
}

static void StepWind() {
    if (!g_landscapeGlobal) { ShowNotice("Wasteland Storms: wind", "Not available on this game version", 3.0f); return; }
    g_windLevel = (g_windLevel + 1) % 5;
    SaveSettings();
    char title[64];
    snprintf(title, sizeof(title), "Wind %d/5", g_windLevel + 1);
    ShowNotice(title, g_windLevelText[g_windLevel], 3.0f);
    LogLine("wind: level %d (%s)", g_windLevel + 1, g_windLevelText[g_windLevel]);
}

static void KeyName(int vk, char* out, int size) {
    snprintf(out, size, "0x%02X", vk);
    UINT scan = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    if (scan) GetKeyNameTextA((LONG)(scan << 16), out, size);
}

static void CyclePreset() {
    g_preset = (g_preset + 1) % STORM_PRESET_COUNT;
    SaveSettings();
    ShowPresetNotice(4000);
    if (!g_presets[g_preset].modStorms) { LogLine("preset: %s", g_presets[g_preset].name); return; }
    char why[160];
    snprintf(why, sizeof(why), "preset: %s", g_presets[g_preset].name);
    if (g_weather.ok && g_weatherKind == WEATHER_STORM) {
        g_sched = SCHED_IN_STORM;
        LogLine("%s (a storm is on; the gap starts when it ends)", why);
    } else {
        StartGap(why);
    }
}

// -------------------------------------------------------------- frame hook --
static bool g_f5Down = false, g_f6Down = false, g_f7Down = false, g_f8Down = false;
#if WS_DEV
static bool g_f11Down = false, g_f12Down = false;
#endif

static void (*UpdateController_orig)(void* thiz, float dt) = nullptr;
static bool g_firstTickDone = false;

static bool GameHasFocus() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static void UpdateController_hook(void* thiz, float dt) {
    if (!g_firstTickDone) {
        g_firstTickDone = true;
        Notice_Init();
        if (g_presets[g_preset].modStorms) StartGap("loaded with the saved preset");
    }

    WeatherTick(dt);
    SchedulerTick(dt);
    TypedStormTick();
    WindTick();
    static float switchClock = 0.0f;
    switchClock += dt;
    if (switchClock >= 1.0f) { switchClock = 0.0f; GameSwitchTick(); EndlessStormTick(); DustDevilTick(); if (WS_DEV) WindLogTick(); }

    // Startup notice. CPlayer::UpdateController already ticks in the menus
    // (seen live: 7 s after launch) but the weather manager only answers once
    // the open world has loaded (~2 min later). On top of that the notice
    // waits until Max stands somewhere a storm can actually happen: not in a
    // local atmosphere (Gastown, sulfur pits) and not in a "no_storm" area
    // (strongholds, interiors, camps). Loading a save inside a stronghold
    // therefore shows it when he walks out.
    static bool startupShown = false, startupWaitLogged = false;
    if (!startupShown && g_startupNotice && g_worldReadyAt >= 0.0f && g_gameTime - g_worldReadyAt >= 5.0f) {
        bool stormable = g_weatherKind != WEATHER_LOCAL && !InNoStormArea();
        if (stormable) {
            startupShown = true;
            char keyName[32], typeKeyName[32], devilKeyName[32];
            KeyName(g_hotkey, keyName, sizeof(keyName));
            KeyName(g_typeHotkey, typeKeyName, sizeof(typeKeyName));
            KeyName(g_devilHotkey, devilKeyName, sizeof(devilKeyName));
            char title[96], detail[128];
            snprintf(title, sizeof(title), "Wasteland Storms: %s, %s", g_presets[g_preset].label, g_types[g_stormType].label);
            snprintf(detail, sizeof(detail), "%s: how often storms come. %s: storm type. %s: dust devils", keyName, typeKeyName, devilKeyName);
            ShowNotice(title, detail, 5.0f);
            LogLine("startup notice shown");
        } else if (!startupWaitLogged) {
            startupWaitLogged = true;
            LogLine("startup notice waiting: %s", g_weatherKind == WEATHER_LOCAL ? "inside Gastown / the sulfur pits" : "inside a stronghold, interior or camp");
        }
    }

    bool focus = GameHasFocus();
    bool f5 = focus && (GetAsyncKeyState(g_hotkey) & 0x8000) != 0;
    if (f5 && !g_f5Down) CyclePreset();
    g_f5Down = f5;
    bool f6 = focus && (GetAsyncKeyState(g_typeHotkey) & 0x8000) != 0;
    if (f6 && !g_f6Down) CycleStormType();
    g_f6Down = f6;
    bool f7 = focus && (GetAsyncKeyState(g_devilHotkey) & 0x8000) != 0;
    if (f7 && !g_f7Down) ToggleDustDevils();
    g_f7Down = f7;
    bool f8 = focus && (GetAsyncKeyState(g_timeHotkey) & 0x8000) != 0;
    if (f8 && !g_f8Down) CycleTimeOfDay();
    g_f8Down = f8;
    // Ctrl+Numpad 0..9 (with NumLock on; Shift+Numpad would arrive as Home,
    // arrows... so Ctrl is the modifier)
    static bool numDown[10] = {};
    bool ctrl = focus && (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    for (int k = 0; k < 10; k++) {
        bool down = ctrl && (GetAsyncKeyState(VK_NUMPAD0 + k) & 0x8000) != 0;
        if (down && !numDown[k]) {
            if (k == 0) ResetDustFactors(); else if (k == 8) StepWind(); else if (k == 9) StepClockSpeed(); else StepDustFactor(k - 1);
        }
        numDown[k] = down;
    }
#if WS_DEV
    bool f11 = focus && (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
    if (f11 && !g_f11Down) TriggerStorm("manual F11");
    g_f11Down = f11;
    // F12: log where Max stands (tag + weather), for testing the startup rule
    bool f12 = focus && (GetAsyncKeyState(VK_F12) & 0x8000) != 0;
    if (f12 && !g_f12Down) {
        LogLine("F12 probe: weather %s | no_storm (subscribed) %.2f after %d callbacks | local layers %d | world %d, game switch %s",
            g_weatherKind == WEATHER_CLEAR ? "clear" : g_weatherKind == WEATHER_STORM ? "storm" : g_weatherKind == WEATHER_LOCAL ? "local atmosphere" : "unknown",
            g_noStormWeight, g_tagCallbacks, LocalLayerCount(), g_worldLoads, g_modDisabled ? "disabled by the mod" : "not touched");
    }
    g_f12Down = f12;
#endif

    UpdateController_orig(thiz, dt);
}

static const char* InstallHook(uintptr_t target, LPVOID hook, LPVOID* orig) {
    if (!target) return "not found";
    MH_STATUS c = MH_CreateHook((LPVOID)target, hook, orig);
    if (c != MH_OK) return MH_StatusToString(c);
    return MH_StatusToString(MH_EnableHook((LPVOID)target));
}

// ------------------------------------------------------------- startup --
// Test switch: MADMAX_MODS_DEFER=1 in the environment, or a file
// scripts\force_steam_path.txt, forces the deferred (Steam) startup path on a
// build whose code is readable at load time.
static bool g_forcePollOnly = false;
static bool ForceDefer() {
    char v[8];
    if (GetEnvironmentVariableA("MADMAX_MODS_DEFER", v, sizeof(v)) > 0 && v[0] == '1') return true;
    char path[MAX_PATH];                             // or a marker file: <game>\scripts\force_steam_path.txt
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char* slash = strrchr(path, '\\'); if (slash) slash[1] = 0;
    strcat_s(path, "scripts\\force_steam_path.txt");
    FILE* f = nullptr;
    if (fopen_s(&f, path, "r") != 0 || !f) return false;
    char text[8] = { 0 };
    fread(text, 1, 4, f); fclose(f);
    g_forcePollOnly = strncmp(text, "poll", 4) == 0;   // "poll": skip the GetStartupInfoW trigger
    return true;
}

// Padding runs of the code section (see CodeSectionIndex); -1 = not readable.
static int TextPaddingRuns() {
    auto base = (uintptr_t)GetModuleHandleA(nullptr);
    auto nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    int i = CodeSectionIndex(nt, base);
    return i < 0 ? -1 : SectionPaddingRuns(IMAGE_FIRST_SECTION(nt) + i, base);
}

// What kind of executable this is: Steam's DRM wraps the game in a ".bind"
// section, the protector of the Steam build seen on 2026-11-23 renames them
// all; a different build shows a different timestamp and size.
static void LogExeInfo() {
    auto base = (const uint8_t*)GetModuleHandleA(nullptr);
    auto nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    char sections[768] = { 0 };
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        char name[9] = { 0 }; memcpy(name, sec[i].Name, 8);
        DWORD c = sec[i].Characteristics;
        char item[64]; snprintf(item, sizeof(item), "%s%s(%X at +%X %c%c%c)", i ? " " : "", name, (unsigned)sec[i].Misc.VirtualSize,
            (unsigned)sec[i].VirtualAddress, c & IMAGE_SCN_MEM_READ ? 'R' : '-', c & IMAGE_SCN_MEM_WRITE ? 'W' : '-', c & IMAGE_SCN_MEM_EXECUTE ? 'X' : '-');
        strcat_s(sections, item);
    }
    LogLine("executable: timestamp 0x%08X, image size 0x%X, entry +0x%X, code base +0x%X size 0x%X, sections: %s", (unsigned)nt->FileHeader.TimeDateStamp,
        (unsigned)nt->OptionalHeader.SizeOfImage, (unsigned)nt->OptionalHeader.AddressOfEntryPoint,
        (unsigned)nt->OptionalHeader.BaseOfCode, (unsigned)nt->OptionalHeader.SizeOfCode, sections);
    LogLine("code padding runs: %d (thousands = readable code; near 0 = still encrypted)", TextPaddingRuns());
    LogLine("code section: %s; int3 padding runs per section: %s", g_codeSection, SectionPaddingText());
}

static void InstallMod(bool ok);
static volatile LONG g_installed = 0;
typedef void (WINAPI* GetStartupInfoWFn)(LPSTARTUPINFOW info, uintptr_t chain);
static GetStartupInfoWFn GetStartupInfoW_orig = nullptr;

// Not one signature matched: the code is not readable yet (Steam's DRM keeps
// it encrypted until the game starts), as opposed to a build that differs.
static bool NoSignatureMatched() {
    for (int i = 0; i < SIG_COUNT; i++) if (g_sigs[i].matches) return false;
    return true;
}

// The second argument is not part of GetStartupInfoW; mm_sdk-based plugins
// pass a marker through it to each other, so it is forwarded untouched.
// Both triggers below resolve and install at most once.
static CRITICAL_SECTION g_installLock;
// ------------------------------------------------------------ steam probe --
// Diagnostics for a protected build whose signatures did not all match (Steam
// tester, 2026-11-23: only 2 of 11 found, both in .xpdata, 2 s after start).
// The mod stays off; a background thread scans again right away, at 30 s and
// at 120 s (the code section may still be being decrypted) and logs, for each
// signature not found, how many times its first 16 bytes and the rest of it
// occur, where, and 32 bytes from there -- enough to tell a late decryption,
// a moved function and changed code apart, and to write signatures for it.
static void HexAt(uintptr_t a, char* out, size_t size) {
    out[0] = 0;
    __try {
        for (int k = 0; k < 32 && (size_t)(k * 3 + 3) < size; k++)
            snprintf(out + k * 3, size - k * 3, "%02X ", ((const unsigned char*)a)[k]);
    } __except (EXCEPTION_EXECUTE_HANDLER) { strcpy_s(out, size, "(unreadable)"); }
}

static int CountWindow(const unsigned char* bytes, const bool* wild, int len, uintptr_t* first) {
    int matches = 0; *first = 0;
    for (int r = 0; r < g_scanRegions && matches < 99; r++) {
        const unsigned char* p = (const unsigned char*)g_scanStart[r];
        const unsigned char* end = (const unsigned char*)g_scanEnd[r] - len;
        __try {
            for (; p <= end; p++) {
                if (!wild[0] && p[0] != bytes[0]) continue;
                int i = 1;
                for (; i < len; i++) if (!wild[i] && p[i] != bytes[i]) break;
                if (i == len) {
                    if (!matches++) *first = (uintptr_t)p;
                    if (matches >= 99) break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
    }
    return matches;
}

static void ProbeSignature(const GameSignature& sig, const char* pattern, const char* form, uintptr_t base) {
    unsigned char bytes[128]; bool wild[128]; int len = 0;
    for (const char* c = pattern; *c && len < 128; ) {
        while (*c == ' ') c++;
        if (!*c) break;
        if (c[0] == '?') { wild[len] = true; bytes[len] = 0; len++; c += 2; continue; }
        unsigned int v = 0; sscanf_s(c, "%2x", &v); bytes[len] = (unsigned char)v; wild[len] = false; len++; c += 2;
    }
    uintptr_t headAt = 0, tailAt = 0;
    int head = CountWindow(bytes, wild, len < 16 ? len : 16, &headAt);
    int tail = len >= 24 ? CountWindow(bytes + 16, wild + 16, len - 16, &tailAt) : -1;
    char headHex[100], tailHex[100];
    HexAt(headAt, headHex, sizeof(headHex));
    if (tailAt) HexAt(tailAt - 16, tailHex, sizeof(tailHex));
    LogLine("    %s, %s form: first 16 bytes %d time(s)%s%s +%X: %s; the rest (%d bytes) %d time(s)%s%s +%X: %s",
        sig.name, form, head, headAt ? ", first in " : "", headAt ? SectionNameOf(headAt) : "", headAt ? (unsigned)(headAt - base) : 0,
        headAt ? headHex : "-", len - 16, tail, tailAt ? ", it would start in " : "", tailAt ? SectionNameOf(tailAt - 16) : "",
        tailAt ? (unsigned)(tailAt - 16 - base) : 0, tailAt ? tailHex : "-");
}

static void SteamProbeRound(const char* when) {
    auto base = (uintptr_t)GetModuleHandleA(nullptr);
    auto nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    int cs = CodeSectionIndex(nt, base);
    g_scanRegions = 0;
    if (cs < 0 || !RangeReadable(base + s[cs].VirtualAddress, s[cs].Misc.VirtualSize)) { LogLine("steam probe (%s): code section not readable", when); return; }
    AddScanRegion(base, s + cs);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (i != cs && s[i].Misc.VirtualSize >= 0x100000 && SectionPaddingRuns(s + i, base) >= 1000) AddScanRegion(base, s + i);
    LogLine("steam probe (%s): scanning %s; int3 padding runs per section: %s", when, g_codeSection, SectionPaddingText());
    for (int i = 0; i < SIG_COUNT; i++) {
        GameSignature& sig = g_sigs[i];
        if (ScanPattern(sig)) LogLine("    %s: OK in %s +%X (%s form)", sig.name, SectionNameOf(sig.resolved), (unsigned)(sig.resolved - base),
            g_sigSteamForm[i] ? "Steam" : "GOG");
        else {
            LogLine("    %s: not found (matches %d)", sig.name, sig.matches);
            ProbeSignature(sig, sig.pattern, "GOG", base);
            if (g_steamPatterns[i]) ProbeSignature(sig, g_steamPatterns[i], "Steam", base);
        }
    }
}

static DWORD WINAPI SteamProbe(LPVOID) {
    SteamProbeRound("at install");
    Sleep(30000);
    SteamProbeRound("30 s later");
    Sleep(90000);
    SteamProbeRound("120 s later");
    LogLine("steam probe done");
    return 0;
}

static void StartSteamProbe() {
    HANDLE th = CreateThread(nullptr, 0, SteamProbe, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

static bool TryInstall(const char* how, bool wait) {
    // The game's main thread (GetStartupInfoW) never waits here: while the
    // other trigger scans or installs, the game goes on starting.
    if (!wait) { if (!TryEnterCriticalSection(&g_installLock)) return false; }
    else EnterCriticalSection(&g_installLock);
    bool done = g_installed != 0;
    if (!done) {
        bool ok = ResolveGameAddresses();
        if (ok || g_codeReady || !NoSignatureMatched()) {                 // readable now (a build that differs still ends here)
            g_installed = 1;
            LogLine("game code ready (%s), installing", how);
            InstallMod(ok);
            done = true;
        }
    }
    LeaveCriticalSection(&g_installLock);
    return done;
}

static void WINAPI GetStartupInfoW_hook(LPSTARTUPINFOW info, uintptr_t chain) {
    GetStartupInfoW_orig(info, chain);
    if (!g_installed) TryInstall("C runtime startup", false);
}

// Fallback for when GetStartupInfoW is never called after this plugin loads
// (the plugin loader may come in after the game's C runtime startup): look
// again every 250 ms for up to 5 minutes, logging what the sections look like
// every 10 s.
static DWORD WINAPI WaitForGameCode(LPVOID) {
    for (int i = 0; i < 1200 && !g_installed; i++) {
        Sleep(250);
        if (TryInstall("found while waiting", true)) return 0;
        if (i % 40 == 39)
            LogLine("waiting for game code (%d s): %s; code section %s; int3 padding runs per section: %s",
                (i + 1) / 4, g_versionStatus, g_codeSection, SectionPaddingText());
    }
    if (!g_installed)
        LogLine("code padding runs now: %d (thousands = the code is readable, so the functions really are not there)", TextPaddingRuns());
    if (!g_installed)
        LogLine("gave up after 5 minutes: none of the game functions were found -- please send this log to the mod author.");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_DETACH) {
        LogLine("session end: %d storm(s) triggered, %d reached the player, %d missed", g_triggers, g_arrived, g_missed);
        return TRUE;
    }
    if (reason != DLL_PROCESS_ATTACH) return TRUE;

    DisableThreadLibraryCalls(hModule);
    InitPaths(hModule);
    LogStart();
    srand(GetTickCount());
    // Another ASI (e.g. Enhanced Convoys) may already have initialised
    // MinHook in its own copy; each DLL has its own MinHook state, so this is
    // independent of it.
    MH_STATUS init = MH_Initialize();
    InitializeCriticalSection(&g_installLock);
    bool defer = ForceDefer();
    bool ok = ResolveGameAddresses();
    LogLine("Wasteland Storms %s", WS_VERSION);
    LogLine("MinHook: %s", MH_StatusToString(init));
    LogExeInfo();
    if ((!ok && NoSignatureMatched() && !g_codeReady) || defer) {
        g_deferred = true;
        // Steam: the executable is wrapped by Steam's DRM and its code is still
        // encrypted while plugins load, so nothing can match yet. The game's C
        // runtime startup calls GetStartupInfoW once the real code runs;
        // resolve and install from there (the way gigaHours' mm_sdk does).
        MH_STATUS e = MH_ERROR_DISABLED;
        if (!g_forcePollOnly) {
            LPVOID gsi = (LPVOID)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetStartupInfoW");
            MH_STATUS c = gsi ? MH_CreateHook(gsi, (LPVOID)GetStartupInfoW_hook, (LPVOID*)&GetStartupInfoW_orig) : MH_ERROR_FUNCTION_NOT_FOUND;
            e = (c == MH_OK) ? MH_EnableHook(gsi) : c;
        }
        LogLine("game code not readable yet (Steam DRM?), installing at game startup: %s; also checking again every 250 ms", MH_StatusToString(e));
        HANDLE th = CreateThread(nullptr, 0, WaitForGameCode, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
        return TRUE;
    }
    InstallMod(ok);
    return TRUE;
}

static void InstallMod(bool ok) {
    LogLine("game check: %s", g_versionStatus);
    for (int i = 0; i < SIG_COUNT; i++)
        LogLine("  %-60s %s in %s (matches %d)%s%s", g_sigs[i].name, g_sigs[i].matches == 1 ? "OK" : "--",
            g_sigs[i].resolved ? SectionNameOf(g_sigs[i].resolved) : "-", g_sigs[i].matches,
            g_sigs[i].alreadyHooked ? " -- already hooked by another mod, chaining behind it" : "",
                g_sigSteamForm[i] ? " (Steam form)" : "");
    if (!ok) {
        char msg[600];
        snprintf(msg, sizeof(msg),
            "Wasteland Storms is DISABLED: it could not find the game functions it needs in this executable.\n\n"
            "Reason: %s\n\n"
            "The mod stays loaded but does nothing, so the game is safe to play. "
            "Please report your game version (store + patch) to the mod author.", g_versionStatus);
        if (!g_deferred) MessageBoxA(NULL, msg, "Mad Max - Wasteland Storms", MB_OK | MB_ICONWARNING);
        else if (g_codeReady) StartSteamProbe();
        return;
    }

    LoadSettings();
    SendEventMsg = (SendMsgFn)g_sigs[SIG_SENDMSG].resolved;
    CGameObject_FindOptional = (FindOptionalFn)g_sigs[SIG_FINDOPTIONAL].resolved;

    LogLine("frame hook: %s", InstallHook(g_sigs[SIG_UPDATECONTROLLER].resolved, (LPVOID)UpdateController_hook, (LPVOID*)&UpdateController_orig));
    LogLine("weather manager hook: %s", g_sigs[SIG_TOD_RENDER].matches == 1
        ? InstallHook(g_sigs[SIG_TOD_RENDER].resolved, (LPVOID)TodInternalUpdateRender_hook, (LPVOID*)&TodInternalUpdateRender_orig)
        : "signature not found, using the object lookup");
    g_tagNoStorm = JenkinsHash("no_storm");
    if (g_sigs[SIG_TAGREGISTER].matches == 1) {
        uintptr_t insn = g_sigs[SIG_TAGREGISTER].resolved + 7;          // mov rcx,[rip+disp32]
        g_envManagerGlobal = (void**)(insn + 7 + *(int32_t*)(insn + 3));
        uintptr_t jmp = g_sigs[SIG_TAGREGISTER].resolved + 0x1C;          // E9 rel32 -> RegisterActivationTagsCallback
        if (*(uint8_t*)jmp == 0xE9) RegisterTagCallback = (RegisterTagCallbackFn)(jmp + 5 + *(int32_t*)(jmp + 1));
        LogLine("environment tags: register function %s", RegisterTagCallback ? "found" : "NOT found (no jmp at +0x1C)");
        LogLine("environment tags: ready (no_storm = 0x%08X)", g_tagNoStorm);
    } else {
        LogLine("environment tags: signatures not found, the startup notice only checks the weather");
    }
    if (g_sigs[SIG_WIND].matches == 1) {
        uintptr_t insn = g_sigs[SIG_WIND].resolved;                    // mov rax,[rip+disp32]
        g_landscapeGlobal = (void**)(insn + 7 + *(int32_t*)(insn + 3));
        LogLine("wind: landscape manager pointer at %p", (void*)g_landscapeGlobal);
        LogLine("wind: environment update hook: %s", g_sigs[SIG_ENVUPDATE].matches == 1
            ? InstallHook(g_sigs[SIG_ENVUPDATE].resolved, (LPVOID)EnvUpdate_hook, (LPVOID*)&EnvUpdate_orig)
            : "signature not found, the wind is set from the player's update");
    } else {
        LogLine("wind: signature not found, the wind setting is off");
    }
    if (g_sigs[SIG_SETFPS].matches == 1 && g_sigs[SIG_TOD_RENDER].matches == 1) {
        if (g_sigs[SIG_SETTOD].matches == 1) SetCurrentTimeOfDay = (SetTimeOfDayFn)g_sigs[SIG_SETTOD].resolved;
        LogLine("time: clock hook: %s; set hour %s", InstallHook(g_sigs[SIG_SETFPS].resolved, (LPVOID)SetFps_hook, (LPVOID*)&SetFps_orig),
            SetCurrentTimeOfDay ? "found" : "NOT found (the hour can only be held, not chosen)");
    } else {
        LogLine("time: signatures not found, the time of day setting is off");
    }
    LogLine("ready: press the hotkey in game to choose how often storms come");
}
