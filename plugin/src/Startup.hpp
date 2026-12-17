// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: A car's radio, switched on with no station set, picks from its whole startup list.
// File Version: 1.0.0
// ======================================================================================
//
// The receiver's turn-on block (found by the selected build's checks in Main.cpp) copies the car's
// `matchingStartupRadioStations` into a stack array as long as the vanilla roster, filters it while
// the radio system already plays its limit of stations, and picks one at random. Entries past the
// array never reach the pick, so a custom station appended after them is never a car's first
// station. The block is
// detoured at +0x54, where the car's metadata is in rax: a stub copies the whole list into a buffer of
// its own, runs the game's own filter over it, picks, and rejoins the block at its
// TryGetRadioStationChannel call with the name in rcx. An empty pick rejoins where the block's own
// empty case goes. Every address comes from the block's own instructions, checked byte by byte;
// where they sit is the build table's `start*` fields (Build.hpp).

#pragma once

#include <Windows.h>

#include "Build.hpp"
#include "Diag.hpp"
#include "Sites251.hpp"

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace radioxl::startup
{

constexpr size_t kHookAt = 0x54;
constexpr size_t kCapAt = 0x6F;
constexpr uint8_t kEngine[] = {0x48, 0x8B, 0x05};                    // mov rax, [rip+rel32]
constexpr uint8_t kRadioManager[] = {0x48, 0x8B, 0xB6, 0xE0, 0x00, 0x00, 0x00};  // mov rsi, [rsi+0xe0]
constexpr uint8_t kEmpty[] = {0x83, 0x7F, 0x0C};                     // cmp dword [rdi+0xc], imm8

using CountFn = uint32_t (*)(void*);
using FilterFn = uint64_t** (*)(uint64_t**, uint64_t*, uint64_t*, void*);

inline std::function<void(const std::string&)> g_log;
inline uintptr_t* g_engineVar = nullptr;
inline CountFn g_activeCount = nullptr;
inline CountFn g_limit = nullptr;
inline FilterFn g_filter = nullptr;
inline uint64_t g_seed = 0;

inline void Log(const std::string& aText)
{
    if (g_log)
    {
        g_log("startup pick: " + aText);
    }
}

inline const uint8_t* CallTarget(const uint8_t* aCall)
{
    int32_t rel = 0;
    std::memcpy(&rel, aCall + 1, sizeof(rel));
    return aCall + 5 + rel;
}

// A name at random from a list; 0 from an empty one.
inline uint64_t PickFrom(const uint64_t* aNames, size_t aLeft, uint32_t aListed)
{
    if (aLeft == 0)
    {
        return 0;
    }
    g_seed = g_seed * 6364136223846793005ull + 1442695040888963407ull;
    const size_t index = static_cast<size_t>(g_seed >> 33) % aLeft;
    Log("entry " + std::to_string(index) + " of " + std::to_string(aLeft) + " (list of " + std::to_string(aListed) + ")");
    return aNames[index];
}

// The game's radio manager, or null before its audio system exists.
inline void* RadioManager()
{
    const uintptr_t engine = g_engineVar ? *g_engineVar : 0;
    const uintptr_t audio = engine && g_build ? *reinterpret_cast<uintptr_t*>(engine + g_build->rootAudioSystem) : 0;
    return audio ? *reinterpret_cast<void**>(audio + 0xe0) : nullptr;
}

// The station a car switched on with none set starts on, from its whole list; 0 when none can be.
inline uint64_t Pick(const uint8_t* aMetadata)
{
    const auto* data = *reinterpret_cast<uint64_t* const*>(aMetadata + 0x88);
    const auto size = *reinterpret_cast<const uint32_t*>(aMetadata + 0x94);
    if (!data || size == 0)
    {
        return 0;
    }
    std::vector<uint64_t> names(data, data + size);
    uint64_t* end = names.data() + names.size();
    void* radio = RadioManager();
    if (radio && g_activeCount(radio) >= g_limit(radio))
    {
        uint64_t* kept = nullptr;
        end = *g_filter(&kept, names.data(), end, radio);
    }
    return PickFrom(names.data(), static_cast<size_t>(end - names.data()), size);
}

using WriteFn = bool (*)(void*, const void*, size_t);
using AllocateFn = void* (*)(uintptr_t, size_t);

// `aBlock` is the turn-on block. Checks every site, builds the stub, then writes the jump.
inline bool Install(uint8_t* aBlock, AllocateFn aAllocate, WriteFn aWrite)
{
    constexpr const char* kLeft = "a car still picks only from the entries the game's buffer holds";
    if (!g_build)
    {
        Log(std::string("no build table selected - ") + kLeft);
        return false;
    }
    const Build& b = *g_build;
    const uint8_t radioSystem[] = {0x48, 0x8B, 0xB0, static_cast<uint8_t>(b.rootAudioSystem), 0x00, 0x00, 0x00, 0x48, 0x85, 0xF6};
    struct Site
    {
        size_t at;
        const uint8_t* bytes;
        size_t len;
        const char* what;
    };
    const Site sites[] = {
        {kHookAt, b.startHook, sizeof(b.startHook), "the hook: the list load"},
        {kCapAt, b.startCap, sizeof(b.startCap), "the buffer's cap"},
        {b.startCopyAt, b.startCopy, sizeof(b.startCopy), "the copy into the buffer"},
        {b.startEngineAt, kEngine, sizeof(kEngine), "mov rax, [rip+rel32] (the engine root)"},
        {b.startEngineAt + 7, radioSystem, sizeof(radioSystem), "the audio system load"},
        {b.startManagerAt, kRadioManager, sizeof(kRadioManager), "the radio manager load"},
        {b.startPickAt, b.startPick, b.startPickLen, "the pick's resolve setup"},
        {b.startEmptyAt, kEmpty, sizeof(kEmpty), "the empty case"},
    };
    int failed = 0;
    for (const Site& s : sites)
    {
        // The empty case is the pick's bound compare, which the roster patch has already checked and
        // detoured to a stub by the time this runs: a jump there is that detour.
        if (s.bytes == kEmpty && s.at == b.onPickCmp && aBlock[s.at] == 0xE9)
        {
            continue;
        }
        if (std::memcmp(aBlock + s.at, s.bytes, s.len) != 0)
        {
            ++failed;
            Log("byte check FAILED at " + diag::Offset(s.at) + " " + s.what + ": " + diag::Mismatch(aBlock + s.at, s.bytes, s.len));
        }
    }
    for (const size_t call : {b.startActiveCall, b.startLimitCall, b.startFilterCall, b.startResolveCall})
    {
        if (aBlock[call] != 0xE8)
        {
            ++failed;
            Log("byte check FAILED at " + diag::Offset(call) + " a call: found " + diag::Bytes(aBlock + call, 1) + ", wanted E8");
        }
    }
    if (failed > 0)
    {
        diag::Region(&Log, "turn-on block", aBlock, 0x40, 0x1C0);
        Log(std::to_string(failed) + " check(s) failed - " + kLeft);
        return false;
    }
    int32_t rel = 0;
    std::memcpy(&rel, aBlock + b.startEngineAt + 3, sizeof(rel));
    g_engineVar = reinterpret_cast<uintptr_t*>(aBlock + b.startEngineAt + 7 + rel);
    g_activeCount = reinterpret_cast<CountFn>(const_cast<uint8_t*>(CallTarget(aBlock + b.startActiveCall)));
    g_limit = reinterpret_cast<CountFn>(const_cast<uint8_t*>(CallTarget(aBlock + b.startLimitCall)));
    g_filter = reinterpret_cast<FilterFn>(const_cast<uint8_t*>(CallTarget(aBlock + b.startFilterCall)));
    g_seed = GetTickCount64() | 1;

    // sub rsp,0x20; mov rcx,rax; mov rax,Pick; call rax; add rsp,0x20; test rax,rax; jz empty;
    // mov dword [rbp+0x67],0xff; mov rcx,rax; lea rdx,[rbp+0x67]; mov rax,resolveCall; jmp rax;
    // empty: mov rax,emptyCase; jmp rax
    std::vector<uint8_t> stub = {0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xC8, 0x48, 0xB8};
    const auto push64 = [&stub](uint64_t aValue)
    {
        for (int i = 0; i < 8; ++i)
        {
            stub.push_back(static_cast<uint8_t>(aValue >> (8 * i)));
        }
    };
    push64(reinterpret_cast<uint64_t>(&Pick));
    const uint8_t mid[] = {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x48, 0x85, 0xC0, 0x74, 0x1A,
                           0xC7, 0x45, 0x67, 0xFF, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xC8, 0x48, 0x8D, 0x55, 0x67,
                           0x48, 0xB8};
    stub.insert(stub.end(), std::begin(mid), std::end(mid));
    push64(reinterpret_cast<uint64_t>(aBlock + b.startResolveCall));
    stub.push_back(0xFF);
    stub.push_back(0xE0);
    stub.push_back(0x48);
    stub.push_back(0xB8);
    push64(reinterpret_cast<uint64_t>(aBlock + b.startEmptyAt));
    stub.push_back(0xFF);
    stub.push_back(0xE0);

    auto* code = static_cast<uint8_t*>(aAllocate(reinterpret_cast<uintptr_t>(aBlock), stub.size()));
    if (!code)
    {
        Log("could not place the stub near the block - " + std::string(kLeft));
        return false;
    }
    std::memcpy(code, stub.data(), stub.size());
    DWORD old = 0;
    if (!VirtualProtect(code, stub.size(), PAGE_EXECUTE_READ, &old))
    {
        Log("could not make the stub executable - " + std::string(kLeft));
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), code, stub.size());

    const int64_t jump = reinterpret_cast<int64_t>(code) - reinterpret_cast<int64_t>(aBlock + kHookAt + 5);
    if (jump > INT32_MAX || jump < INT32_MIN)
    {
        Log("the stub is out of reach of the block - " + std::string(kLeft));
        return false;
    }
    uint8_t patch[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const int32_t rel32 = static_cast<int32_t>(jump);
    std::memcpy(patch + 1, &rel32, sizeof(rel32));
    if (!aWrite(aBlock + kHookAt, patch, sizeof(patch)))
    {
        Log("the jump could not be written - " + std::string(kLeft));
        return false;
    }
    Log("a car switched on with no station picks from its whole list");
    return true;
}

// --- game 2.51 -----------------------------------------------------------------------------------
// The station limit and the filter are written into the block itself, so both are done here.

using StationByNameFn = uint8_t* (*)(void*, uint64_t);
inline StationByNameFn g_stationByName = nullptr;

inline uint64_t Pick251(const uint64_t* aNames, uint32_t aCount)
{
    if (!aNames || aCount == 0)
    {
        return 0;
    }
    std::vector<uint64_t> names(aNames, aNames + aCount);
    if (void* radio = RadioManager())
    {
        const auto* manager = static_cast<const uint8_t*>(radio);
        const uint8_t mode = manager[sites251::kLimitMode];
        const uint32_t limit = mode == 0 ? 3 : mode != 1 ? 1 : manager[sites251::kLimitFlag] != 0 ? 3 : 4;
        if (g_activeCount(radio) >= limit)
        {
            std::erase_if(names,
                          [radio](uint64_t aName)
                          {
                              const uint8_t* station = g_stationByName(radio, aName);
                              return !station || station[sites251::kStationPlaying] == 0;
                          });
        }
    }
    return PickFrom(names.data(), names.size(), aCount);
}

inline bool Install251(uintptr_t (*aResolve)(uint32_t), AllocateFn aAllocate, WriteFn aWrite)
{
    namespace s = sites251;
    constexpr const char* kLeft = " - a car still picks only from the entries the game's buffer holds";
    auto* block = reinterpret_cast<uint8_t*>(aResolve(s::kReceiverEnable));
    g_activeCount = reinterpret_cast<CountFn>(aResolve(s::kActiveCount));
    g_stationByName = reinterpret_cast<StationByNameFn>(aResolve(s::kStationByName));
    if (!block || !g_activeCount || !g_stationByName ||
        std::memcmp(block + s::kStartHook, s::kStartHookBytes, sizeof(s::kStartHookBytes)) != 0 ||
        std::memcmp(block + s::kStartEngine, kEngine, sizeof(kEngine)) != 0 ||
        std::memcmp(block + s::kStartEngine + 7, s::kStartAudio, sizeof(s::kStartAudio)) != 0 ||
        std::memcmp(block + s::kStartPicked, s::kStartPickedBytes, sizeof(s::kStartPickedBytes)) != 0)
    {
        Log(std::string("byte check FAILED in the turn-on block") + kLeft);
        diag::Region(&Log, "turn-on block", block, 0x100, 0x180);
        return false;
    }
    int32_t rel = 0;
    std::memcpy(&rel, block + s::kStartEngine + 3, sizeof(rel));
    g_engineVar = reinterpret_cast<uintptr_t*>(block + s::kStartEngine + 7 + rel);
    g_seed = GetTickCount64() | 1;

    // sub rsp,0x20; mov edx,ecx; mov rcx,rax; mov rax,Pick251; call rax; add rsp,0x20; test rax,rax; jz empty;
    // mov r11,picked; jmp r11; empty: mov r11,pick compare; jmp r11
    std::vector<uint8_t> stub = {0x48, 0x83, 0xEC, 0x20, 0x8B, 0xD1, 0x48, 0x8B, 0xC8, 0x48, 0xB8};
    const auto push64 = [&stub](uint64_t aValue)
    {
        const auto* p = reinterpret_cast<const uint8_t*>(&aValue);
        stub.insert(stub.end(), p, p + sizeof(aValue));
    };
    push64(reinterpret_cast<uint64_t>(&Pick251));
    stub.insert(stub.end(), {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x48, 0x85, 0xC0, 0x74, 0x0D, 0x49, 0xBB});
    push64(reinterpret_cast<uint64_t>(block + s::kStartPicked));
    stub.insert(stub.end(), {0x41, 0xFF, 0xE3, 0x49, 0xBB});
    push64(reinterpret_cast<uint64_t>(block + s::kPickCmp));
    stub.insert(stub.end(), {0x41, 0xFF, 0xE3});

    auto* code = static_cast<uint8_t*>(aAllocate(reinterpret_cast<uintptr_t>(block), stub.size()));
    DWORD old = 0;
    if (!code)
    {
        Log(std::string("could not place the stub near the block") + kLeft);
        return false;
    }
    std::memcpy(code, stub.data(), stub.size());
    const int64_t jump = reinterpret_cast<int64_t>(code) - reinterpret_cast<int64_t>(block + s::kStartHook + 5);
    if (jump > INT32_MAX || jump < INT32_MIN || !VirtualProtect(code, stub.size(), PAGE_EXECUTE_READ, &old))
    {
        Log(std::string("the stub is out of reach or could not be made executable") + kLeft);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), code, stub.size());
    uint8_t patch[sizeof(s::kStartHookBytes)] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const int32_t rel32 = static_cast<int32_t>(jump);
    std::memcpy(patch + 1, &rel32, sizeof(rel32));
    if (!aWrite(block + s::kStartHook, patch, sizeof(patch)))
    {
        Log(std::string("the jump could not be written") + kLeft);
        return false;
    }
    Log("a car switched on with no station picks from its whole list");
    return true;
}

} // namespace radioxl::startup
