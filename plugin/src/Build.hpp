// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: What differs between the game builds the plugin supports, one table per build.
// File Version: 0.10.0
// ======================================================================================
//
// Every patched function is found by RED4ext hash on every build; what moves between builds is where
// the patched instructions sit inside each function, the bytes they hold, and a few engine offsets.
// Each build's values live in one table, and the plugin uses the table whose every byte check passes
// (`PatchRoster` in Main.cpp). The game version is logged beside the table's name and never decides.
//
// 2.51's compiler inlined the station lookups into their callers, so its roster sites are a list of
// their own (Sites251.hpp) and its table here holds only what both builds share.
//
// The two newest builds are kept. A new build is a new table, checked site by site against its exe;
// the oldest is removed at the same time.

#pragma once

#include <cstddef>
#include <cstdint>

namespace radioxl
{

struct Build
{
    const char* name;

    // --- the station roster ---
    int vanillaCount;      // the engine's roster size and every bound's vanilla value
    int32_t policeEnum;    // radio_station_police's ERadioStationList value (internal id - 8)
    bool inlinedRoster;    // the roster's sites are Sites251.hpp's, and the fields down to startEmptyAt are unused

    // The receiver's turn-on block. `enableTest` is the enable routine's `test dl, dl`, followed by a
    // rel32 jump: with `enableJne` the block is that jump's target, otherwise it falls through after it.
    size_t enableTest;
    bool enableJne;
    size_t onPickStore;    // in the block: mov [rdi+0xc], eax
    size_t onPickCmp;      // cmp dword [rdi+0xc], imm8
    size_t onPickJae;      // jae rel32

    // The modulo by the station count: the magic-number load and the multiply back.
    uint8_t divMagic[5];   // mov eax, imm32
    uint8_t imulCount[3];  // imul eax, <reg>, count

    // The vehicle receiver's next-station step, which the plugin detours from +0x68.
    size_t stepImul;
    size_t stepSub;        // 0 when the build has no `sub ecx, eax` checked here
    size_t stepFromDial;   // call dial position -> internal id
    size_t stepBias;       // lea edi, [rax-8]
    size_t stepTo;         // mov [rbx+0xc], edi: the stub returns here

    // The first name reader: the division runs from +0x03 to `nameDivTo`.
    size_t nameDivTo;
    size_t nameImul;
    size_t nameSub;
    size_t nameCmp;        // cmp r8d, imm8; the imm8 is at +3
    size_t nameLea;        // lea rdx, [rip+disp32]; the disp32 is at +3

    // The Radioport's name reader: the division runs from +0x65 to `name2DivTo`.
    size_t name2DivTo;
    size_t name2Imul;
    size_t name2Sub;
    size_t name2Cmp;       // cmp ecx, imm8; the imm8 is at +2
    size_t name2Mov;       // mov rbx, [r14+rcx*8+disp32]; the disp32 is at +4

    // --- a car's startup pick (Startup.hpp), offsets inside the turn-on block ---
    uint8_t startHook[9];  // at +0x54
    uint8_t startCap[3];   // at +0x6F
    size_t startCopyAt;
    uint8_t startCopy[5];
    size_t startEngineAt;  // mov rax, [rip+rel32]: the engine root
    size_t startManagerAt; // mov rsi, [rsi+0xe0]
    size_t startActiveCall;
    size_t startLimitCall;
    size_t startFilterCall;
    size_t startPickAt;
    uint8_t startPick[10];
    size_t startPickLen;
    size_t startResolveCall;
    size_t startEmptyAt;   // the block's own "no station" path: cmp dword [rdi+0xc], imm8

    // --- the engine root ---
    size_t rootAudioSystem;  // engine root -> audio system; +0xe0 of it is the radio manager

    // --- the broadcaster's curve loader (Broadcast.hpp) ---
    uint8_t curveLoaderLead[10];

    // --- Wwise (Mix.hpp, Eq.hpp) ---
    size_t mixFlagLoadAt;    // in the radio system's update: mov rax, [rip+rel32], then mixFlagCmp
    uint8_t mixFlagCmp[7];   // the compare of byte [rax+0x1e0]
    size_t mixCritCallAt;    // in the index reader: call to the lock's constructor
    size_t mixSetCallAt;     // in the curve loader: mov r8d, [rdi+0x10]; call CAkConversionTable::Set
    uint8_t setBusEffectPrologue[8];
};

// Steam 2.5. HKGN is the fifteenth station, and the police scanner moved to internal id 24.
constexpr Build kBuild25{
    .name = "2.5",
    .vanillaCount = 15,
    .policeEnum = 16,
    .inlinedRoster = false,
    .enableTest = 0x2B,
    .enableJne = false,
    .onPickStore = 0x144,
    .onPickCmp = 0x147,
    .onPickJae = 0x14B,
    .divMagic = {0xB8, 0x89, 0x88, 0x88, 0x88},  // 0x88888889, then mul/shr 3
    .imulCount = {0x6B, 0xC2, 0x0F},            // imul eax, edx, 15
    .stepImul = 0x7D,
    .stepSub = 0x80,
    .stepFromDial = 0x82,
    .stepBias = 0x87,
    .stepTo = 0x8A,
    .nameDivTo = 0x13,
    .nameImul = 0x0D,
    .nameSub = 0x10,
    .nameCmp = 0x13,
    .nameLea = 0x19,
    .name2DivTo = 0x6F,
    .name2Imul = 0x6A,
    .name2Sub = 0x6D,
    .name2Cmp = 0x6F,
    .name2Mov = 0x74,
    .startHook = {0x48, 0x8B, 0x90, 0x88, 0x00, 0x00, 0x00, 0x33, 0xC9},  // mov rdx,[rax+0x88]; xor ecx,ecx
    .startCap = {0x83, 0xF9, 0x0F},                                     // cmp ecx, 15
    .startCopyAt = 0x74,
    .startCopy = {0x48, 0x8D, 0x4D, 0xD7, 0xE8},  // lea rcx,[rbp-0x29]; call append
    .startEngineAt = 0x97,
    .startManagerAt = 0xAA,
    .startActiveCall = 0xB9,
    .startLimitCall = 0xC4,
    .startFilterCall = 0xE7,
    .startPickAt = 0x12E,
    .startPick = {0x48, 0x8D, 0x55, 0x67, 0x48, 0x8B, 0x08, 0xE8},  // lea rdx; mov rcx,[rax]; call
    .startPickLen = 8,
    .startResolveCall = 0x135,
    .startEmptyAt = 0x147,
    .rootAudioSystem = 0xc8,
    .curveLoaderLead = {0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x53},
    .mixFlagLoadAt = 0x36,
    .mixFlagCmp = {0x44, 0x38, 0xB0, 0xE0, 0x01, 0x00, 0x00},  // cmp [rax+0x1e0], r14b
    .mixCritCallAt = 0x13e,
    .mixSetCallAt = 0x1c7,
    .setBusEffectPrologue = {0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83},  // push r12; r14; r15
};

// GOG 2.51. The stations, the engine root and the Wwise functions are 2.5's.
constexpr Build MakeBuild251()
{
    Build b = kBuild25;
    b.name = "2.51";
    b.inlinedRoster = true;
    b.mixFlagLoadAt = 0x2c;
    constexpr uint8_t flagCmp[] = {0x80, 0xB8, 0xE0, 0x01, 0x00, 0x00, 0x00};  // cmp byte [rax+0x1e0], 0
    for (size_t i = 0; i < sizeof(flagCmp); ++i)
    {
        b.mixFlagCmp[i] = flagCmp[i];
    }
    return b;
}
constexpr Build kBuild251 = MakeBuild251();

// The builds whose roster functions are separate, chosen by `SelectBuild`. 2.51 is checked before them.
constexpr const Build* kBuilds[] = {&kBuild25};

// The build whose checks passed, or null: nothing that reads a table runs without one.
inline const Build* g_build = nullptr;

} // namespace radioxl
